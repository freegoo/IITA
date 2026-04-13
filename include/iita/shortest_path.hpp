#pragma once

#include <vector>

#include "iita/network.hpp"

namespace iita {

struct ShortestPathTree {
    std::vector<double> dist;
    std::vector<int> pred_link;
};

ShortestPathTree build_shortest_path_tree(
    const Network& network,
    int origin,
    const std::vector<double>& link_costs);

// Out-parameter overload: reuses caller-owned buffers to avoid per-call
// allocation of dist/pred vectors.  Resizes `out` only if needed; otherwise
// just refills existing storage.  Used by the ITA hot loop where this
// function is called K * n_origins times per iteration.
void build_shortest_path_tree(
    const Network& network,
    int origin,
    const std::vector<double>& link_costs,
    ShortestPathTree& out);

std::vector<int> trace_path_links(
    const Network& network,
    int origin,
    int destination,
    const std::vector<int>& pred_link);

}  // namespace iita
