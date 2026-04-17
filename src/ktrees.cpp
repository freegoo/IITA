#include "iita/ktrees.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "iita/logit.hpp"
#include "iita/rng.hpp"

namespace iita {
namespace {

std::uint64_t hash_path(const std::vector<int>& path) {
    std::uint64_t h = 1469598103934665603ULL;
    for (int x : path) {
        h ^= static_cast<std::uint64_t>(x + 1);
        h *= 1099511628211ULL;
    }
    return h;
}

// Piecewise cost-ratio filter cutoff as a function of the optimal (shortest)
// path's total cost t0.  Paths whose cost exceeds t0 * limit(t0) are dropped.
//
//   t0 <  30           : limit = 1.5
//   30 <= t0 < 90      : limit = (15 + (t0 - 30) * 0.25 + t0) / t0
//   t0 >= 90           : limit = (30 + t0) / t0
//
// Short trips get a generous 1.5× envelope; longer trips tighten toward 1.0×
// because travellers on long corridors are less willing to accept large
// percentage detours.  Continuous at t0 = 30 (1.5) and t0 = 90 (≈1.333).
double path_cost_ratio_limit(double t0) {
    if (t0 < 30.0) {
        return 1.5;
    }
    if (t0 < 90.0) {
        return (15.0 + (t0 - 30.0) * 0.25 + t0) / t0;
    }
    return (30.0 + t0) / t0;
}

// Jaccard overlap between two link-index paths.
//
// Short-path fast path (≤ LINEAR_THRESHOLD links each): nested linear scan
// that keeps all data in L1 cache, avoiding random accesses to the full-
// network mark array.  For typical transportation paths (10–40 links) this
// is dramatically faster than the mark-array approach.
//
// Long-path fallback: mark array (thread-local, O(|a|) reset).
double jaccard_overlap(
    const std::vector<int>& a,
    const std::vector<int>& b,
    std::vector<char>& mark) {
    constexpr std::size_t LINEAR_THRESHOLD = 64;

    const std::size_t sa = a.size();
    const std::size_t sb = b.size();
    if (sa == 0 || sb == 0) {
        return 0.0;
    }

    std::size_t intersection = 0;
    if (sa <= LINEAR_THRESHOLD && sb <= LINEAR_THRESHOLD) {
        // All data (≤128 ints) fits in L1 cache; O(|a|×|b|) beats cache-miss cost.
        for (int x : a) {
            for (int y : b) {
                if (x == y) {
                    ++intersection;
                    break;
                }
            }
        }
    } else {
        // Mark-array fallback for long paths.
        for (int x : a) {
            mark[static_cast<std::size_t>(x)] = 1;
        }
        for (int x : b) {
            if (mark[static_cast<std::size_t>(x)]) {
                ++intersection;
            }
        }
        for (int x : a) {
            mark[static_cast<std::size_t>(x)] = 0;
        }
    }

    const std::size_t union_size = sa + sb - intersection;
    return union_size == 0 ? 0.0
                           : static_cast<double>(intersection) / static_cast<double>(union_size);
}

}  // namespace

std::vector<ShortestPathTree> build_k_trees(
    const Network& network,
    int origin,
    int max_k,
    double theta,
    std::mt19937_64& rng) {
    // Used by external callers and tests.  The ITA hot loop calls
    // build_shortest_path_tree directly with pre-built shared_costs_k.
    std::vector<double> base_costs;
    base_costs.reserve(network.links.size());
    for (const Link& link : network.links) {
        base_costs.push_back(link.travel_time);
    }

    std::vector<ShortestPathTree> trees;
    const int capped_k = std::max(1, std::min(max_k, 19));
    trees.reserve(static_cast<std::size_t>(capped_k));
    trees.push_back(build_shortest_path_tree(network, origin, base_costs));

    const double sigma = 1.0 / std::max(theta, 1e-6);
    for (int i = 1; i < capped_k; ++i) {
        std::vector<double> perturbed = base_costs;
        for (std::size_t j = 0; j < perturbed.size(); ++j) {
            const double tt = base_costs[j];
            if (tt <= 0.0) {
                continue;
            }
            perturbed[j] = std::max(tt + sample_gumbel(rng, sigma * tt), 0.01 * tt);
        }
        trees.push_back(build_shortest_path_tree(network, origin, perturbed));
    }
    return trees;
}

PathSet build_path_set(
    const Network& network,
    int origin,
    int destination,
    const std::vector<ShortestPathTree>& trees,
    const std::vector<double>& link_costs,
    bool use_psl,
    double overlap_threshold,
    int target_path_count) {
    PathSet paths;
    std::unordered_set<std::uint64_t> seen;
    const int capped_target = std::max(1, std::min(target_path_count, 19));

    // Thread-local mark buffer for jaccard_overlap.  Resized once per thread
    // to the network's link count; subsequent calls incur no allocation.
    thread_local std::vector<char> overlap_mark;
    if (overlap_mark.size() < network.links.size()) {
        overlap_mark.assign(network.links.size(), 0);
    }

    for (const ShortestPathTree& tree : trees) {
        std::vector<int> links = trace_path_links(network, origin, destination, tree.pred_link);
        if (links.empty()) {
            continue;
        }
        if (!seen.insert(hash_path(links)).second) {
            continue;
        }
        PathAlternative alt;
        alt.link_indices = std::move(links);
        for (int link_index : alt.link_indices) {
            alt.cost += link_costs[static_cast<std::size_t>(link_index)];
        }
        paths.push_back(std::move(alt));
    }

    std::sort(paths.begin(), paths.end(), [](const PathAlternative& a, const PathAlternative& b) {
        return a.cost < b.cost;
    });
    if (paths.size() <= 1) {
        return paths;
    }

    PathSet filtered;
    filtered.reserve(static_cast<std::size_t>(capped_target));
    const double base_cost = std::max(paths.front().cost, 1e-9);
    const double cost_limit = base_cost * path_cost_ratio_limit(base_cost);
    for (std::size_t i = 0; i < paths.size(); ++i) {
        if (static_cast<int>(filtered.size()) >= capped_target) {
            break;
        }
        if (paths[i].cost > cost_limit && !filtered.empty()) {
            continue;
        }
        bool keep = true;
        double worst_overlap = 0.0;
        for (const auto& kept : filtered) {
            worst_overlap = std::max(
                worst_overlap,
                jaccard_overlap(paths[i].link_indices, kept.link_indices, overlap_mark));
            if (worst_overlap > overlap_threshold) {
                keep = false;
                break;
            }
        }
        paths[i].overlap = worst_overlap;
        if (keep) {
            filtered.push_back(paths[i]);
        }
    }
    if (filtered.empty()) {
        filtered.push_back(paths.front());
    }

    if (use_psl && filtered.size() > 1) {
        thread_local std::vector<const std::vector<int>*> path_links;
        thread_local std::vector<double> costs;
        path_links.clear();
        costs.clear();
        path_links.reserve(filtered.size());
        costs.reserve(filtered.size());
        for (const auto& alt : filtered) {
            path_links.push_back(&alt.link_indices);
            costs.push_back(alt.cost);
        }
        const auto ps = compute_path_size_factors(path_links, costs, link_costs);
        for (std::size_t i = 0; i < filtered.size(); ++i) {
            filtered[i].utility = -filtered[i].cost + std::log(std::max(ps[i], 1e-10));
        }
    } else {
        for (auto& alt : filtered) {
            alt.utility = -alt.cost;
        }
    }
    return filtered;
}

PathSet build_path_set(
    const Network& network,
    int origin,
    int destination,
    const std::vector<ShortestPathTree>& trees,
    bool use_psl,
    double overlap_threshold,
    int target_path_count) {
    // Convenience overload: builds link_costs from current travel times.
    // Prefer the overload with an explicit link_costs arg in the hot loop.
    std::vector<double> link_costs;
    link_costs.reserve(network.links.size());
    for (const Link& link : network.links) {
        link_costs.push_back(link.travel_time);
    }
    return build_path_set(
        network, origin, destination, trees, link_costs,
        use_psl, overlap_threshold, target_path_count);
}

}  // namespace iita
