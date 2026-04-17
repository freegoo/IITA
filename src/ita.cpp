#include "iita/ita.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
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

struct CachedOdPaths {
    PathSet path_set;
    double shortest_cost = std::numeric_limits<double>::infinity();
    int last_refresh_iter = -1;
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

constexpr std::size_t kMaxCachedNonzeroOds = 100000;
constexpr std::size_t kMaxCachedLinks = 10000;
constexpr int kPathCacheWarmupIters = 8;
constexpr int kPathCacheRefreshPeriod = 3;
constexpr double kPathCacheShortestCostRelTol = 0.03;
constexpr int kPlateauWindow = 6;
constexpr int kPlateauMinIters = 15;
constexpr double kPlateauTsttSpanRel = 1e-4;
constexpr double kPlateauFlowLinfRel = 1e-3;

double shortest_path_cost(const ShortestPathTree& tree, int destination) {
    if (destination <= 0 || static_cast<std::size_t>(destination) >= tree.dist.size()) {
        return std::numeric_limits<double>::infinity();
    }
    return tree.dist[static_cast<std::size_t>(destination)];
}

bool should_enable_path_cache(const Network& network, std::size_t nonzero_od_count) {
    return nonzero_od_count > 0 &&
           nonzero_od_count <= kMaxCachedNonzeroOds &&
           network.links.size() <= kMaxCachedLinks;
}

bool should_refresh_cached_paths(
    const CachedOdPaths& cache,
    double current_shortest_cost,
    int iter_idx) {
    if (cache.path_set.empty() ||
        !std::isfinite(cache.shortest_cost) ||
        cache.last_refresh_iter < 0) {
        return true;
    }
    if (!std::isfinite(current_shortest_cost) || current_shortest_cost <= 0.0) {
        return true;
    }
    if (iter_idx < kPathCacheWarmupIters) {
        return true;
    }
    if (iter_idx - cache.last_refresh_iter >= kPathCacheRefreshPeriod) {
        return true;
    }
    const double rel_gap =
        std::abs(current_shortest_cost - cache.shortest_cost) /
        std::max(1.0, std::abs(cache.shortest_cost));
    return rel_gap > kPathCacheShortestCostRelTol;
}

void refresh_path_costs(PathSet& path_set, const std::vector<double>& link_costs) {
    for (auto& path : path_set) {
        double cost = 0.0;
        for (int link_index : path.link_indices) {
            cost += link_costs[static_cast<std::size_t>(link_index)];
        }
        path.cost = cost;
        path.assigned_flow = 0;
    }
    std::sort(path_set.begin(), path_set.end(), [](const PathAlternative& a, const PathAlternative& b) {
        return a.cost < b.cost;
    });
}

// Build K perturbed link-cost vectors once per iteration, shared across all
// origins.  `costs_k` is an out-parameter to reuse storage across iterations.
// K-1 perturbation passes are parallel; per-k RNG seeds keep results
// reproducible regardless of thread scheduling.
void build_shared_link_costs(
    const Network& network,
    int k_total,
    double theta,
    std::uint64_t base_seed,
    int iter_idx,
    std::vector<std::vector<double>>& costs_k) {
    const std::size_t n_links = network.links.size();
    if (costs_k.size() != static_cast<std::size_t>(k_total)) {
        costs_k.assign(static_cast<std::size_t>(k_total), std::vector<double>());
    }

    // Tree 0: unperturbed (copy of current link travel times).
    std::vector<double>& base = costs_k[0];
    if (base.size() != n_links) {
        base.resize(n_links);
    }
    for (std::size_t j = 0; j < n_links; ++j) {
        base[j] = network.links[j].travel_time;
    }

    if (k_total <= 1) {
        return;
    }

    const double sigma = 1.0 / std::max(theta, 1e-6);
    const std::uint64_t iter_mix =
        base_seed ^ (static_cast<std::uint64_t>(iter_idx + 1) * 0xD1B54A32D192ED03ULL);

    #if defined(IITA_HAS_OPENMP)
    #pragma omp parallel for schedule(static)
    #endif
    for (int k = 1; k < k_total; ++k) {
        std::vector<double>& perturbed = costs_k[static_cast<std::size_t>(k)];
        if (perturbed.size() != n_links) {
            perturbed.resize(n_links);
        }
        std::mt19937_64 k_rng(iter_mix ^
                              (static_cast<std::uint64_t>(k) * 0x9E3779B97F4A7C15ULL));
        for (std::size_t j = 0; j < n_links; ++j) {
            const double tt = base[j];
            if (tt <= 0.0) {
                perturbed[j] = tt;
                continue;
            }
            perturbed[j] = std::max(tt + sample_gumbel(k_rng, sigma * tt), 0.01 * tt);
        }
    }
}

void compute_od_choice_probabilities(
    const Network& network,
    PathSet& path_set,
    const std::vector<double>& link_costs,
    const AssignmentOptions& options,
    std::vector<double>& probs_out) {
    if (path_set.empty()) {
        probs_out.clear();
        return;
    }

    refresh_path_costs(path_set, link_costs);

    // Thread-local scratch: path_links_scratch holds pointers into
    // `path_set` — no vector<int> copy per path.
    thread_local std::vector<double> costs_scratch;
    thread_local std::vector<const std::vector<int>*> path_links_scratch;
    costs_scratch.clear();
    path_links_scratch.clear();
    costs_scratch.reserve(path_set.size());
    path_links_scratch.reserve(path_set.size());
    for (const auto& path : path_set) {
        costs_scratch.push_back(path.cost);
        path_links_scratch.push_back(&path.link_indices);
    }

    double theta_od = options.adaptive_theta
                          ? adaptive_theta(costs_scratch.front(), options.theta)
                          : options.theta;

    // Scale theta by mean v/c on the shortest path: low saturation concentrates
    // flow on the fastest route; high saturation spreads it across alternatives.
    double vc_sum = 0.0;
    int vc_count = 0;
    for (int link_index : path_set.front().link_indices) {
        const Link& link = network.links[static_cast<std::size_t>(link_index)];
        if (link.capacity > 0.0) {
            vc_sum += link.flow / link.capacity;
            ++vc_count;
        }
    }
    const double avg_vc = vc_count > 0 ? vc_sum / static_cast<double>(vc_count) : 0.0;
    const double sat_scale = std::max(0.7, std::min(1.4, 1.4 - 0.5 * avg_vc));
    theta_od *= sat_scale;
    if (options.use_psl && path_set.size() > 1) {
        const auto ps = compute_path_size_factors(path_links_scratch, costs_scratch, link_costs);
        probs_out = psl_logit_probability(costs_scratch, ps, theta_od);
        for (std::size_t p = 0; p < path_set.size(); ++p) {
            path_set[p].utility =
                -theta_od * path_set[p].cost + std::log(std::max(ps[p], 1e-10));
        }
    } else {
        probs_out = logit_probability(costs_scratch, theta_od);
        for (auto& path : path_set) {
            path.utility = -theta_od * path.cost;
        }
    }

    for (std::size_t p = 0; p < path_set.size(); ++p) {
        path_set[p].probability = probs_out[p];
    }
}

std::vector<double> run_expected_loading_iteration(
    const Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const std::vector<std::vector<int>>& od_nonzero,
    std::vector<std::vector<CachedOdPaths>>* choice_cache,
    const AssignmentOptions& options,
    int iter_idx,
    std::vector<std::vector<double>>& shared_costs_k_buf) {
    const std::size_t n_links = network.links.size();
    std::vector<double> next_flows(n_links, 0.0);

    const int k_total = std::max(1, std::min(options.max_k_paths, 19));
    build_shared_link_costs(
        network, k_total, options.theta, options.seed, iter_idx, shared_costs_k_buf);
    const std::vector<std::vector<double>>& shared_costs_k = shared_costs_k_buf;
    const std::vector<double>& link_costs = shared_costs_k[0];

    #if defined(IITA_HAS_OPENMP)
    #pragma omp parallel
    #endif
    {
        std::vector<double> local_flows(n_links, 0.0);
        std::vector<double> probs_scratch;

        std::vector<ShortestPathTree> trees(static_cast<std::size_t>(k_total));

        #if defined(IITA_HAS_OPENMP)
        #pragma omp for schedule(dynamic)
        #endif
        for (int origin = 1; origin <= network.num_zones; ++origin) {
            if (origin >= static_cast<int>(od_nonzero.size())) {
                continue;
            }
            const std::vector<int>& dests = od_nonzero[origin];
            if (dests.empty()) {
                continue;
            }

            for (int k = 0; k < k_total; ++k) {
                build_shortest_path_tree(network, origin, shared_costs_k[k], trees[k]);
            }

            auto* origin_cache = choice_cache != nullptr ? &(*choice_cache)[origin] : nullptr;
            for (std::size_t dest_idx = 0; dest_idx < dests.size(); ++dest_idx) {
                const int destination = dests[dest_idx];
                const std::int64_t demand = int_od[origin][destination];
                PathSet uncached_paths;
                PathSet* paths = &uncached_paths;

                if (origin_cache != nullptr) {
                    CachedOdPaths& cache = (*origin_cache)[dest_idx];
                    const double current_shortest_cost =
                        shortest_path_cost(trees.front(), destination);
                    if (should_refresh_cached_paths(cache, current_shortest_cost, iter_idx)) {
                        const int target_path_count =
                            std::min(decide_target_path_count(demand), options.max_k_paths);
                        cache.path_set = build_path_set(
                            network,
                            origin,
                            destination,
                            trees,
                            link_costs,
                            options.use_psl,
                            options.overlap_threshold,
                            target_path_count);
                        cache.shortest_cost = current_shortest_cost;
                        cache.last_refresh_iter = iter_idx;
                    }
                    paths = &cache.path_set;
                } else {
                    const int target_path_count =
                        std::min(decide_target_path_count(demand), options.max_k_paths);
                    uncached_paths = build_path_set(
                        network,
                        origin,
                        destination,
                        trees,
                        link_costs,
                        options.use_psl,
                        options.overlap_threshold,
                        target_path_count);
                }

                compute_od_choice_probabilities(network, *paths, link_costs, options, probs_scratch);
                if (paths->empty()) {
                    continue;
                }

                for (std::size_t p = 0; p < paths->size(); ++p) {
                    const double expected_count =
                        static_cast<double>(demand) * probs_scratch[p];
                    for (int link_index : (*paths)[p].link_indices) {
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

// One integer multinomial-sampling pass over all ODs.  Used both as the
// MSA body of run_final_integer_loading and (on the last iteration) to
// produce turn movements + path records for the reported solution.
struct IntegerSamplingPass {
    std::vector<double> aux_flows;        // integer counts materialised as doubles
    std::int64_t total_assigned = 0;
    std::vector<std::string> path_records;
    std::vector<AssignmentResult::TurnMovementRecord> turn_movements;
};

IntegerSamplingPass run_integer_sampling_pass(
    Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const std::vector<std::vector<int>>& od_nonzero,
    const AssignmentOptions& options,
    std::vector<std::vector<double>>& shared_costs_k_buf,
    std::uint64_t pass_seed,
    int pass_idx,
    bool collect_records) {
    IntegerSamplingPass out;
    const std::size_t n_links = network.links.size();
    out.aux_flows.assign(n_links, 0.0);

    const int k_total = std::max(1, std::min(options.max_k_paths, 19));
    build_shared_link_costs(network, k_total, options.theta, pass_seed, pass_idx, shared_costs_k_buf);
    const std::vector<std::vector<double>>& shared_costs_k = shared_costs_k_buf;
    const std::vector<double>& link_costs = shared_costs_k[0];

    std::unordered_map<TurnKey, std::size_t, TurnKeyHash> turn_index;

    #if defined(IITA_HAS_OPENMP)
    #pragma omp parallel
    #endif
    {
        std::vector<double> local_flows(n_links, 0.0);
        std::vector<double> probs_scratch;
        std::int64_t local_assigned = 0;
        std::vector<std::string> local_records;
        std::unordered_map<TurnKey, std::int64_t, TurnKeyHash> local_turns;
        const int tid =
            #if defined(IITA_HAS_OPENMP)
            omp_get_thread_num();
            #else
            0;
            #endif
        std::mt19937_64 rng(pass_seed ^
                            (static_cast<std::uint64_t>(pass_idx + 1) * 0xBF58476D1CE4E5B9ULL) ^
                            static_cast<std::uint64_t>(tid + 1));

        std::vector<ShortestPathTree> trees(static_cast<std::size_t>(k_total));
        std::vector<std::int64_t> counts_buf;

        #if defined(IITA_HAS_OPENMP)
        #pragma omp for schedule(dynamic)
        #endif
        for (int origin = 1; origin <= network.num_zones; ++origin) {
            if (origin >= static_cast<int>(od_nonzero.size())) {
                continue;
            }
            const std::vector<int>& dests = od_nonzero[origin];
            if (dests.empty()) {
                continue;
            }

            for (int k = 0; k < k_total; ++k) {
                build_shortest_path_tree(network, origin, shared_costs_k[k], trees[k]);
            }

            for (int destination : dests) {
                const std::int64_t demand = int_od[origin][destination];

                const int target_path_count =
                    std::min(decide_target_path_count(demand), options.max_k_paths);
                PathSet path_set = build_path_set(
                    network,
                    origin,
                    destination,
                    trees,
                    link_costs,
                    options.use_psl,
                    options.overlap_threshold,
                    target_path_count);
                compute_od_choice_probabilities(network, path_set, link_costs, options, probs_scratch);
                if (path_set.empty()) {
                    continue;
                }

                sample_multinomial(rng, demand, probs_scratch, counts_buf);
                for (std::size_t p = 0; p < path_set.size(); ++p) {
                    const std::int64_t c = counts_buf[p];
                    if (c <= 0) {
                        continue;
                    }
                    local_assigned += c;
                    path_set[p].assigned_flow = c;
                    const double c_d = static_cast<double>(c);
                    for (int link_index : path_set[p].link_indices) {
                        local_flows[static_cast<std::size_t>(link_index)] += c_d;
                    }
                    if (collect_records) {
                        const auto& path_links = path_set[p].link_indices;
                        for (std::size_t idx = 1; idx < path_links.size(); ++idx) {
                            local_turns[{path_links[idx - 1], path_links[idx]}] += c;
                        }
                    }
                }

                if (collect_records && options.capture_paths) {
                    for (std::size_t p = 0; p < path_set.size(); ++p) {
                        if (path_set[p].assigned_flow <= 0) {
                            continue;
                        }
                        std::ostringstream oss;
                        oss << origin << ',' << destination << ',' << p << ','
                            << path_set[p].assigned_flow << ',' << path_set[p].probability << ','
                            << path_set[p].cost << ',' << path_set[p].link_indices.size();
                        for (int link_index : path_set[p].link_indices) {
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
            out.total_assigned += local_assigned;
            for (std::size_t i = 0; i < n_links; ++i) {
                out.aux_flows[i] += local_flows[i];
            }
            if (collect_records) {
                out.path_records.insert(out.path_records.end(),
                                        local_records.begin(), local_records.end());
                for (const auto& [key, flow] : local_turns) {
                    auto it = turn_index.find(key);
                    if (it != turn_index.end()) {
                        out.turn_movements[it->second].flow += flow;
                    } else {
                        const Link& in_link  = network.links[static_cast<std::size_t>(key.in_link_index)];
                        const Link& out_link = network.links[static_cast<std::size_t>(key.out_link_index)];
                        const std::size_t idx = out.turn_movements.size();
                        turn_index[key] = idx;
                        out.turn_movements.push_back({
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
    }
    return out;
}

// Run the final integer loading as an MSA average of `smoothing_iters` integer
// realizations, seeded from the relaxed fractional equilibrium.
//
// Single-pass integer loading (smoothing_iters==1) biases VHT upward on
// congested networks: each link sees the variance of one multinomial draw
// rather than its expectation, and BPR's convex f^power term converts that
// variance into extra travel-time by Jensen's inequality.  For chicago-
// regional this inflated VHT by ~29% vs the relaxed equilibrium.  MSA-averaging
// `N` integer draws shrinks the per-link variance ~1/N and recovers the
// relaxed-equilibrium VHT while still producing integer turn counts from
// the last realization.
AssignmentResult run_final_integer_loading(
    Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const std::vector<std::vector<int>>& od_nonzero,
    const AssignmentOptions& options,
    const std::vector<double>& seed_flows,
    std::int64_t expected_total = 0) {
    AssignmentResult result;
    const std::size_t n_links = network.links.size();

    const int smoothing_iters = std::max(1, options.final_smoothing_iters);
    const std::uint64_t base_seed = options.seed ^ 0x9E3779B97F4A7C15ULL;

    std::vector<double> msa_flows = seed_flows;
    if (msa_flows.size() != n_links) {
        msa_flows.assign(n_links, 0.0);
    }

    // Initialise network flows from the relaxed equilibrium so the first
    // pass's BPR costs match the seed state.
    for (std::size_t i = 0; i < n_links; ++i) {
        network.links[i].flow = msa_flows[i];
    }
    network.update_travel_times();

    std::vector<std::vector<double>> shared_costs_k_buf;
    IntegerSamplingPass last_pass;

    for (int iter = 0; iter < smoothing_iters; ++iter) {
        const bool is_last = (iter == smoothing_iters - 1);
        IntegerSamplingPass pass = run_integer_sampling_pass(
            network, int_od, od_nonzero, options, shared_costs_k_buf,
            base_seed, iter, /*collect_records=*/is_last);

        // MSA update: step size 1/(iter+2) — equivalent to treating the
        // seed (relaxed equilibrium) as a "0th" observation, so after one
        // pass we land halfway between seed and first integer draw.  This
        // preserves the relaxed equilibrium signal when smoothing_iters==1.
        const double alpha = 1.0 / static_cast<double>(iter + 2);
        for (std::size_t i = 0; i < n_links; ++i) {
            msa_flows[i] += alpha * (pass.aux_flows[i] - msa_flows[i]);
            network.links[i].flow = msa_flows[i];
        }
        network.update_travel_times();

        if (is_last) {
            last_pass = std::move(pass);
        }
    }

    std::sort(
        last_pass.turn_movements.begin(),
        last_pass.turn_movements.end(),
        [](const AssignmentResult::TurnMovementRecord& a, const AssignmentResult::TurnMovementRecord& b) {
            if (a.via_node != b.via_node) {
                return a.via_node < b.via_node;
            }
            if (a.from_node != b.from_node) {
                return a.from_node < b.from_node;
            }
            return a.to_node < b.to_node;
        });

    result.link_flows = std::move(msa_flows);
    result.total_assigned_vehicles = last_pass.total_assigned;
    result.path_records = std::move(last_pass.path_records);
    result.turn_movements = std::move(last_pass.turn_movements);

    if (expected_total > 0 && last_pass.total_assigned != expected_total) {
        std::cerr << "[iita] Warning: vehicle conservation mismatch — "
                  << "expected " << expected_total
                  << ", assigned " << last_pass.total_assigned
                  << " (" << (expected_total - last_pass.total_assigned) << " unrouted)\n";
    }
    return result;
}

}  // namespace

double compute_auto_theta(const Network& network, int n_sample) {
    const int num_zones = network.num_zones;
    if (num_zones < 2) {
        return 1.0;
    }
    const int n_actual = std::min(num_zones, std::max(1, n_sample));

    std::vector<double> link_costs;
    link_costs.reserve(network.links.size());
    for (const Link& link : network.links) {
        link_costs.push_back(link.travel_time);
    }

    std::vector<int> sample_origins;
    sample_origins.reserve(static_cast<std::size_t>(n_actual));
    for (int i = 0; i < n_actual; ++i) {
        const int origin = 1 + (n_actual == 1 ? 0 : (i * (num_zones - 1)) / (n_actual - 1));
        sample_origins.push_back(origin);
    }
    sample_origins.erase(
        std::unique(sample_origins.begin(), sample_origins.end()),
        sample_origins.end());

    std::vector<double> od_costs;
    od_costs.reserve(
        static_cast<std::size_t>(sample_origins.size()) * static_cast<std::size_t>(num_zones));
    ShortestPathTree tree;
    const double inf = std::numeric_limits<double>::infinity();
    for (int origin : sample_origins) {
        build_shortest_path_tree(network, origin, link_costs, tree);
        for (int dest = 1; dest <= num_zones; ++dest) {
            if (dest == origin) {
                continue;
            }
            const double cost =
                static_cast<std::size_t>(dest) < tree.dist.size() ? tree.dist[static_cast<std::size_t>(dest)] : inf;
            if (cost > 0.0 && cost < inf) {
                od_costs.push_back(cost);
            }
        }
    }

    if (od_costs.size() < 2) {
        return 1.0;
    }

    std::sort(od_costs.begin(), od_costs.end());
    const double median = od_costs[od_costs.size() / 2];

    const double sum = std::accumulate(od_costs.begin(), od_costs.end(), 0.0);
    const double mean = sum / static_cast<double>(od_costs.size());
    double var = 0.0;
    for (const double c : od_costs) {
        var += (c - mean) * (c - mean);
    }
    var /= static_cast<double>(od_costs.size());
    const double std_dev = std::sqrt(std::max(var, 1e-9));

    // Set sigma so E[Gumbel perturbation at T=median] == std_dev:
    //   theta = 0.5772 * median / std_dev  (0.5772 ≈ Euler–Mascheroni constant)
    const double theta = 0.5772 * median / std_dev;
    // Floor at 2.0: on large heterogeneous networks (e.g. chicago-regional)
    // the median/std ratio drops below 2, which yields heavy Logit dispersion
    // (SUE).  Pure IITA targets UE, so clamp σ = 1/θ ≤ 0.5 to keep perturbations
    // tight.  The Python reference uses θ = 2.0 as its default for the same
    // reason (see ref/itam_py/integer_assignment.py:894).
    return std::max(2.0, std::min(theta, 20.0));
}

AssignmentResult run_integer_assignment(
    Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const AssignmentOptions& options) {
    using Clock = std::chrono::steady_clock;

    AssignmentOptions resolved = options;
    if (options.auto_theta) {
        resolved.theta = compute_auto_theta(network, options.auto_theta_n_sample);
    }

    AssignmentResult result;
    result.resolved_theta = resolved.theta;

    const std::size_t n_links = network.links.size();
    std::vector<double> smoothed_flows(n_links, 0.0);
    network.reset_flows();
    network.update_travel_times();

    std::int64_t total_demand = 0;
    for (const auto& row : int_od) {
        total_demand += std::accumulate(row.begin(), row.end(), std::int64_t{0});
    }

    std::vector<std::vector<int>> od_nonzero(int_od.size());
    for (int o = 1; o < static_cast<int>(int_od.size()); ++o) {
        for (int d = 1; d < static_cast<int>(int_od[o].size()); ++d) {
            if (d != o && int_od[o][d] > 0) {
                od_nonzero[o].push_back(d);
            }
        }
    }

    double prev_tstt = 0.0;
    const auto expected_start = Clock::now();
    std::vector<std::vector<double>> shared_costs_k_buf;
    std::size_t nonzero_od_count = 0;
    for (const auto& dests : od_nonzero) {
        nonzero_od_count += dests.size();
    }
    std::vector<std::vector<CachedOdPaths>> choice_cache;
    if (should_enable_path_cache(network, nonzero_od_count)) {
        choice_cache.resize(od_nonzero.size());
        for (int origin = 1; origin < static_cast<int>(od_nonzero.size()); ++origin) {
            choice_cache[origin].resize(od_nonzero[origin].size());
        }
    }
    for (int iter = 0; iter < resolved.max_iters; ++iter) {
        const std::vector<double> expected_flows =
            run_expected_loading_iteration(
                network,
                int_od,
                od_nonzero,
                choice_cache.empty() ? nullptr : &choice_cache,
                resolved,
                iter,
                shared_costs_k_buf);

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

        if (iter > 0 && vht_gap < resolved.vht_gap) {
            break;
        }
        if (resolved.vht_gap < kPlateauTsttSpanRel &&
            result.iterations.size() >= static_cast<std::size_t>(kPlateauWindow) &&
            iter + 1 >= kPlateauMinIters) {
            const auto window_begin = result.iterations.end() - kPlateauWindow;
            double min_tstt = std::numeric_limits<double>::infinity();
            double max_tstt = 0.0;
            double max_flow_linf = 0.0;
            for (auto it = window_begin; it != result.iterations.end(); ++it) {
                min_tstt = std::min(min_tstt, it->tstt);
                max_tstt = std::max(max_tstt, it->tstt);
                max_flow_linf = std::max(max_flow_linf, it->flow_linf);
            }
            const double tstt_span_rel =
                (max_tstt - min_tstt) / std::max(1.0, std::abs(max_tstt));
            const double flow_linf_rel =
                max_flow_linf / static_cast<double>(std::max<std::int64_t>(1, total_demand));
            if (tstt_span_rel < kPlateauTsttSpanRel &&
                flow_linf_rel < kPlateauFlowLinfRel) {
                break;
            }
        }
    }
    result.expected_loading_seconds =
        std::chrono::duration<double>(Clock::now() - expected_start).count();

    result.relaxed_link_flows = smoothed_flows;

    const auto final_start = Clock::now();
    AssignmentResult final_result =
        run_final_integer_loading(
            network, int_od, od_nonzero, resolved, smoothed_flows, total_demand);
    result.final_integer_loading_seconds =
        std::chrono::duration<double>(Clock::now() - final_start).count();
    result.link_flows = std::move(final_result.link_flows);
    result.path_records = std::move(final_result.path_records);
    result.turn_movements = std::move(final_result.turn_movements);
    result.total_assigned_vehicles = final_result.total_assigned_vehicles;
    result.assignment_total_seconds =
        result.expected_loading_seconds + result.final_integer_loading_seconds;
    return result;
}

}  // namespace iita
