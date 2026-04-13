#include "iita/shortest_path.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>

namespace iita {

void build_shortest_path_tree(
    const Network& network,
    int origin,
    const std::vector<double>& link_costs,
    ShortestPathTree& out) {
    const double inf = std::numeric_limits<double>::infinity();
    const std::size_t n = static_cast<std::size_t>(network.num_nodes + 1);

    // Reuse existing storage where possible — cheap refill when vector size
    // already matches (hot path: same size across all origins in an iter).
    if (out.dist.size() != n) {
        out.dist.assign(n, inf);
    } else {
        std::fill(out.dist.begin(), out.dist.end(), inf);
    }
    if (out.pred_link.size() != n) {
        out.pred_link.assign(n, -1);
    } else {
        std::fill(out.pred_link.begin(), out.pred_link.end(), -1);
    }
    out.dist[origin] = 0.0;

    using State = std::pair<double, int>;
    // Thread-local heap storage avoids reallocating the PQ buffer on every
    // call.  std::priority_queue has no clear(), so we adapt a vector+heap.
    thread_local std::vector<State> pq_buf;
    pq_buf.clear();
    auto cmp = [](const State& a, const State& b) { return a.first > b.first; };
    pq_buf.push_back({0.0, origin});

    while (!pq_buf.empty()) {
        std::pop_heap(pq_buf.begin(), pq_buf.end(), cmp);
        const State top = pq_buf.back();
        pq_buf.pop_back();
        const double dist_u = top.first;
        const int u = top.second;
        if (dist_u > out.dist[u]) {
            continue;
        }
        if (u < network.first_thru_node && u != origin) {
            continue;
        }
        for (const auto& [v, link_index] : network.adjacency[u]) {
            const double nd = dist_u + link_costs[static_cast<std::size_t>(link_index)];
            if (nd < out.dist[v]) {
                out.dist[v] = nd;
                out.pred_link[v] = link_index;
                pq_buf.push_back({nd, v});
                std::push_heap(pq_buf.begin(), pq_buf.end(), cmp);
            }
        }
    }
}

ShortestPathTree build_shortest_path_tree(
    const Network& network,
    int origin,
    const std::vector<double>& link_costs) {
    ShortestPathTree tree;
    build_shortest_path_tree(network, origin, link_costs, tree);
    return tree;
}

std::vector<int> trace_path_links(
    const Network& network,
    int origin,
    int destination,
    const std::vector<int>& pred_link) {
    std::vector<int> links;
    int node = destination;
    while (node != origin) {
        if (node <= 0 || node >= static_cast<int>(pred_link.size())) {
            return {};
        }
        const int link_index = pred_link[static_cast<std::size_t>(node)];
        if (link_index < 0) {
            return {};
        }
        links.push_back(link_index);
        node = network.links[static_cast<std::size_t>(link_index)].tail;
        // Guard against any future predecessor-chain changes that would let
        // paths traverse centroid nodes. Endpoints may be centroids; internal
        // nodes may not.
        if (node != origin && node < network.first_thru_node) {
            return {};
        }
    }
    std::reverse(links.begin(), links.end());
    return links;
}

}  // namespace iita
