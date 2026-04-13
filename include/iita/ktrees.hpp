#pragma once

#include <cstdint>
#include <random>
#include <vector>

#include "iita/network.hpp"
#include "iita/shortest_path.hpp"

namespace iita {

struct PathAlternative {
    std::vector<int> link_indices;
    double cost = 0.0;
    double overlap = 0.0;
    double utility = 0.0;
    double probability = 0.0;
    std::int64_t assigned_flow = 0;
};

using PathSet = std::vector<PathAlternative>;

std::vector<ShortestPathTree> build_k_trees(
    const Network& network,
    int origin,
    int max_k,
    double theta,
    std::mt19937_64& rng);

PathSet build_path_set(
    const Network& network,
    int origin,
    int destination,
    const std::vector<ShortestPathTree>& trees,
    bool use_psl,
    double overlap_threshold,
    int target_path_count);

// Overload that accepts pre-computed link_costs to avoid rebuilding the
// vector once per OD pair.  The rest of the behaviour is identical.
PathSet build_path_set(
    const Network& network,
    int origin,
    int destination,
    const std::vector<ShortestPathTree>& trees,
    const std::vector<double>& link_costs,
    bool use_psl,
    double overlap_threshold,
    int target_path_count);

}  // namespace iita
