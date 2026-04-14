#include "iita/ita.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <unordered_map>
#include <vector>

#if defined(IITA_HAS_OPENMP)
#include <omp.h>
#endif

#include "iita/logit.hpp"
#include "iita/rng.hpp"

namespace iita {
namespace {

struct OdChoiceData {
    PathSet path_set;
    std::vector<double> probs;
};

struct TurnKey {
    int in_link_index = -1;
    int out_link_index = -1;

    bool operator==(const TurnKey& other) const {
        return in_link_index == other.in_link_index && out_link_index == other.out_link_index;
    }
};

struct TurnKeyHash {
    std::size_t operator()(const TurnKey& key) const {
        return (static_cast<std::size_t>(static_cast<unsigned int>(key.in_link_index)) << 32U) ^
               static_cast<unsigned int>(key.out_link_index);
    }
};

int decide_target_path_count(std::int64_t demand) {
    if (demand <= 1) {
        return 1;
    }
    if (demand <= 5) {
        return 2;
    }
    if (demand <= 20) {
        return 3;
    }
    if (demand <= 100) {
        return 5;
    }
    if (demand <= 300) {
        return 8;
    }
    if (demand <= 1000) {
        return 12;
    }
    return 19;
}

// Build K perturbed link-cost vectors once per iteration, shared across
// ALL origins.  This matches the link-based Logit interpretation used in
// the Python scipy reference path and avoids re-sampling Gumbel for every
// origin (which was the single largest overhead in the previous code).
std::vector<std::vector<double>> build_shared_link_costs(
    const Network& network,
    int k_total,
    double theta,
    std::uint64_t base_seed,
    int iter_idx) {
    std::vector<std::vector<double>> costs_k;
    costs_k.reserve(static_cast<std::size_t>(k_total));

    std::vector<double> base;
    base.reserve(network.links.size());
    for (const Link& link : network.links) {
        base.push_back(link.travel_time);
    }
    costs_k.push_back(base);  // tree 0: unperturbed

    const double sigma = 1.0 / std::max(theta, 1e-6);
    // Deterministic per-iteration RNG so results are reproducible given
    // `options.seed` irrespective of thread count.
    std::mt19937_64 iter_rng(base_seed ^
                             (static_cast<std::uint64_t>(iter_idx + 1) * 0xD1B54A32D192ED03ULL));
    for (int k = 1; k < k_total; ++k) {
        std::vector<double> perturbed = base;
        for (std::size_t j = 0; j < perturbed.size(); ++j) {
            const double tt = base[j];
            if (tt <= 0.0) {
                continue;
            }
            perturbed[j] = std::max(tt + sample_gumbel(iter_rng, sigma * tt), 0.01 * tt);
        }
        costs_k.push_back(std::move(perturbed));
    }
    return costs_k;
}

OdChoiceData build_od_choice_data(
    const Network& network,
    int origin,
    int destination,
    std::int64_t demand,
    const std::vector<ShortestPathTree>& trees,
    const std::vector<double>& link_costs,
    const AssignmentOptions& options) {
    OdChoiceData data;
    const int target_path_count = std::min(decide_target_path_count(demand), options.max_k_paths);
    data.path_set = build_path_set(
        network,
        origin,
        destination,
        trees,
        link_costs,
        options.use_psl,
        options.overlap_threshold,
        target_path_count);
    if (data.path_set.empty()) {
        return data;
    }

    // Reuse small scratch vectors across OD pairs (per-thread via
    // thread_local) to avoid repeated allocation for the K<=19 costs.
    thread_local std::vector<double> costs_scratch;
    thread_local std::vector<std::vector<int>> path_links_scratch;
    costs_scratch.clear();
    path_links_scratch.clear();
    costs_scratch.reserve(data.path_set.size());
    path_links_scratch.reserve(data.path_set.size());
    for (const auto& path : data.path_set) {
        costs_scratch.push_back(path.cost);
        path_links_scratch.push_back(path.link_indices);
    }

    const double theta_od = options.adaptive_theta
                                ? adaptive_theta(costs_scratch.front(), options.theta)
                                : options.theta;
    if (options.use_psl && data.path_set.size() > 1) {
        const auto ps = compute_path_size_factors(path_links_scratch, costs_scratch, link_costs);
        data.probs = psl_logit_probability(costs_scratch, ps, theta_od);
    } else {
        data.probs = logit_probability(costs_scratch, theta_od);
    }

    for (std::size_t p = 0; p < data.path_set.size(); ++p) {
        data.path_set[p].probability = data.probs[p];
    }
    return data;
}

std::vector<double> run_expected_loading_iteration(
    const Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const AssignmentOptions& options,
    int iter_idx) {
    const std::size_t n_links = network.links.size();
    std::vector<double> next_flows(n_links, 0.0);

    // --- Shared per-iteration data (built once, read by all threads) ------
    const int k_total = std::max(1, std::min(options.max_k_paths, 19));
    const std::vector<std::vector<double>> shared_costs_k =
        build_shared_link_costs(network, k_total, options.theta, options.seed, iter_idx);
    const std::vector<double>& link_costs = shared_costs_k[0];

    #if defined(IITA_HAS_OPENMP)
    #pragma omp parallel
    #endif
    {
        std::vector<double> local_flows(n_links, 0.0);

        // Thread-local SPT buffers: K reusable trees (out-param Dijkstra
        // writes into these in place — zero allocation after first origin).
        std::vector<ShortestPathTree> trees(static_cast<std::size_t>(k_total));

        #if defined(IITA_HAS_OPENMP)
        #pragma omp for schedule(dynamic)
        #endif
        for (int origin = 1; origin <= network.num_zones; ++origin) {
            if (origin >= static_cast<int>(int_od.size())) {
                continue;
            }

            bool has_demand = false;
            for (std::size_t dest = 1; dest < int_od[origin].size(); ++dest) {
                if (int_od[origin][dest] > 0) {
                    has_demand = true;
                    break;
                }
            }
            if (!has_demand) {
                continue;
            }

            // Build K SPTs from this origin using the shared perturbed
            // cost vectors (no Gumbel re-sampling per origin).
            for (int k = 0; k < k_total; ++k) {
                build_shortest_path_tree(network, origin, shared_costs_k[k], trees[k]);
            }

            for (int destination = 1; destination <= network.num_zones; ++destination) {
                const std::int64_t demand =
                    destination < static_cast<int>(int_od[origin].size()) ? int_od[origin][destination] : 0;
                if (demand <= 0 || destination == origin) {
                    continue;
                }

                const auto choice = build_od_choice_data(
                    network, origin, destination, demand, trees, link_costs, options);
                if (choice.path_set.empty()) {
                    continue;
                }

                for (std::size_t p = 0; p < choice.path_set.size(); ++p) {
                    const double expected_count =
                        static_cast<double>(demand) * choice.probs[p];
                    for (int link_index : choice.path_set[p].link_indices) {
                        local_flows[static_cast<std::size_t>(link_index)] += expected_count;
                    }
                }
            }
        }

        #if defined(IITA_HAS_OPENMP)
        #pragma omp critical
        #endif
        {
            for (std::size_t i = 0; i < n_links; ++i) {
                next_flows[i] += local_flows[i];
            }
        }
    }

    return next_flows;
}

AssignmentResult run_final_integer_loading(
    Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const AssignmentOptions& options) {
    AssignmentResult result;
    const std::size_t n_links = network.links.size();
    std::vector<double> final_flows(n_links, 0.0);

    // Shared per-pass data: one set of (perturbed) link-cost vectors
    // consumed by every origin, matching the Python scipy reference.
    const int k_total = std::max(1, std::min(options.max_k_paths, 19));
    const std::vector<std::vector<double>> shared_costs_k =
        build_shared_link_costs(network, k_total, options.theta,
                                options.seed ^ 0x9E3779B97F4A7C15ULL, 0);
    const std::vector<double>& link_costs = shared_costs_k[0];

    #if defined(IITA_HAS_OPENMP)
    #pragma omp parallel
    #endif
    {
        std::vector<double> local_flows(n_links, 0.0);
        std::vector<std::string> local_records;
        std::unordered_map<TurnKey, std::int64_t, TurnKeyHash> local_turns;
        const int tid =
            #if defined(IITA_HAS_OPENMP)
            omp_get_thread_num();
            #else
            0;
            #endif
        std::mt19937_64 rng(options.seed ^ 0x9E3779B97F4A7C15ULL ^
                            static_cast<std::uint64_t>(tid + 1));

        // Thread-local reusable SPT buffers and multinomial output.
        std::vector<ShortestPathTree> trees(static_cast<std::size_t>(k_total));
        std::vector<std::int64_t> counts_buf;

        #if defined(IITA_HAS_OPENMP)
        #pragma omp for schedule(dynamic)
        #endif
        for (int origin = 1; origin <= network.num_zones; ++origin) {
            if (origin >= static_cast<int>(int_od.size())) {
                continue;
            }

            bool has_demand = false;
            for (std::size_t dest = 1; dest < int_od[origin].size(); ++dest) {
                if (int_od[origin][dest] > 0) {
                    has_demand = true;
                    break;
                }
            }
            if (!has_demand) {
                continue;
            }

            for (int k = 0; k < k_total; ++k) {
                build_shortest_path_tree(network, origin, shared_costs_k[k], trees[k]);
            }

            for (int destination = 1; destination <= network.num_zones; ++destination) {
                const std::int64_t demand =
                    destination < static_cast<int>(int_od[origin].size()) ? int_od[origin][destination] : 0;
                if (demand <= 0 || destination == origin) {
                    continue;
                }

                auto choice = build_od_choice_data(
                    network, origin, destination, demand, trees, link_costs, options);
                if (choice.path_set.empty()) {
                    continue;
                }

                // Multinomial sampling: one call per OD pair instead of
                // `demand` per-vehicle categorical draws.  O(K) vs O(demand*K).
                sample_multinomial(rng, demand, choice.probs, counts_buf);
                for (std::size_t p = 0; p < choice.path_set.size(); ++p) {
                    const std::int64_t c = counts_buf[p];
                    if (c <= 0) {
                        continue;
                    }
                    choice.path_set[p].assigned_flow = c;
                    const double c_d = static_cast<double>(c);
                    for (int link_index : choice.path_set[p].link_indices) {
                        local_flows[static_cast<std::size_t>(link_index)] += c_d;
                    }
                    const auto& path_links = choice.path_set[p].link_indices;
                    for (std::size_t idx = 1; idx < path_links.size(); ++idx) {
                        local_turns[{path_links[idx - 1], path_links[idx]}] += c;
                    }
                }

                if (options.capture_paths) {
                    for (std::size_t p = 0; p < choice.path_set.size(); ++p) {
                        if (choice.path_set[p].assigned_flow <= 0) {
                            continue;
                        }
                        std::ostringstream oss;
                        oss << origin << ',' << destination << ',' << p << ','
                            << choice.path_set[p].assigned_flow << ',' << choice.path_set[p].probability << ','
                            << choice.path_set[p].cost << ',' << choice.path_set[p].link_indices.size();
                        for (int link_index : choice.path_set[p].link_indices) {
                            const Link& link = network.links[static_cast<std::size_t>(link_index)];
                            oss << ',' << link.tail << "->" << link.head;
                        }
                        local_records.push_back(oss.str());
                    }
                }
            }
        }

        #if defined(IITA_HAS_OPENMP)
        #pragma omp critical
        #endif
        {
            for (std::size_t i = 0; i < n_links; ++i) {
                final_flows[i] += local_flows[i];
            }
            result.path_records.insert(result.path_records.end(), local_records.begin(), local_records.end());
            for (const auto& [key, flow] : local_turns) {
                const Link& in_link = network.links[static_cast<std::size_t>(key.in_link_index)];
                const Link& out_link = network.links[static_cast<std::size_t>(key.out_link_index)];
                bool merged = false;
                for (auto& record : result.turn_movements) {
                    if (record.in_link_id == in_link.id && record.out_link_id == out_link.id) {
                        record.flow += flow;
                        merged = true;
                        break;
                    }
                }
                if (!merged) {
                    result.turn_movements.push_back({
                        in_link.tail,
                        in_link.head,
                        out_link.head,
                        in_link.id,
                        out_link.id,
                        flow
                    });
                }
            }
        }
    }

    std::sort(
        result.turn_movements.begin(),
        result.turn_movements.end(),
        [](const AssignmentResult::TurnMovementRecord& a, const AssignmentResult::TurnMovementRecord& b) {
            if (a.via_node != b.via_node) {
                return a.via_node < b.via_node;
            }
            if (a.from_node != b.from_node) {
                return a.from_node < b.from_node;
            }
            return a.to_node < b.to_node;
        });

    result.link_flows = final_flows;
    for (std::size_t i = 0; i < n_links; ++i) {
        network.links[i].flow = final_flows[i];
    }
    network.update_travel_times();
    return result;
}

}  // namespace

AssignmentResult run_integer_assignment(
    Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const AssignmentOptions& options) {
    using Clock = std::chrono::steady_clock;
    AssignmentResult result;
    const std::size_t n_links = network.links.size();
    std::vector<double> smoothed_flows(n_links, 0.0);
    network.reset_flows();
    network.update_travel_times();

    std::int64_t total_demand = 0;
    for (const auto& row : int_od) {
        total_demand += std::accumulate(row.begin(), row.end(), std::int64_t{0});
    }

    double prev_tstt = 0.0;
    const auto expected_start = Clock::now();
    for (int iter = 0; iter < options.max_iters; ++iter) {
        const std::vector<double> expected_flows =
            run_expected_loading_iteration(network, int_od, options, iter);

        const double alpha = 1.0 / static_cast<double>(iter + 1);
        double flow_l1 = 0.0;
        double flow_linf = 0.0;
        for (std::size_t i = 0; i < n_links; ++i) {
            const double updated = smoothed_flows[i] + alpha * (expected_flows[i] - smoothed_flows[i]);
            const double diff = std::abs(updated - smoothed_flows[i]);
            flow_l1 += diff;
            flow_linf = std::max(flow_linf, diff);
            smoothed_flows[i] = updated;
            network.links[i].flow = updated;
        }
        network.update_travel_times();
        const double tstt = network.total_system_travel_time();
        result.iterations.push_back({iter + 1, flow_l1, flow_linf, tstt});

        const double vht_gap =
            iter == 0 ? std::numeric_limits<double>::infinity()
                      : std::abs(tstt - prev_tstt) / std::max(1.0, std::abs(prev_tstt));
        prev_tstt = tstt;

        if (iter > 0 && vht_gap < options.vht_gap) {
            break;
        }
    }
    result.expected_loading_seconds =
        std::chrono::duration<double>(Clock::now() - expected_start).count();

    result.relaxed_link_flows = smoothed_flows;

    const auto final_start = Clock::now();
    AssignmentResult final_result = run_final_integer_loading(network, int_od, options);
    result.final_integer_loading_seconds =
        std::chrono::duration<double>(Clock::now() - final_start).count();
    result.link_flows = std::move(final_result.link_flows);
    result.path_records = std::move(final_result.path_records);
    result.turn_movements = std::move(final_result.turn_movements);
    result.total_assigned_vehicles = total_demand;
    result.assignment_total_seconds =
        result.expected_loading_seconds + result.final_integer_loading_seconds;
    return result;
}

}  // namespace iita
