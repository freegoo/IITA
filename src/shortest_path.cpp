#include "iita/shortest_path.hpp"

#include <algorithm>
#include <limits>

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

    // Early-termination: once every zone node (1..num_zones) has been settled
    // (popped with its final distance), all OD paths are available.
    // For large networks this avoids processing many non-zone leaf nodes.
    const int num_zones = network.num_zones;
    int zones_settled = 0;

    while (!pq_buf.empty()) {
        std::pop_heap(pq_buf.begin(), pq_buf.end(), cmp);
        const State top = pq_buf.back();
        pq_buf.pop_back();
        const double dist_u = top.first;
        const int u = top.second;
        if (dist_u > out.dist[u]) {
            continue;  // stale entry — skip without updating zone counter
        }

        // Track zone settlements for early termination.
        // Once all num_zones zone nodes are settled their pred_link paths are
        // final (all on-path nodes have smaller distances and were settled first).
        if (u >= 1 && u <= num_zones) {
            if (++zones_settled >= num_zones) {
                break;
            }
        }

        if (u < network.first_thru_node && u != origin) {
            continue;  // centroid node: don't forward traffic through it
        }

        // CSR adjacency: flat arrays, cache-friendly edge traversal.
        const int edge_begin = network.csr_ptr[static_cast<std::size_t>(u)];
        const int edge_end   = network.csr_ptr[static_cast<std::size_t>(u + 1)];
        for (int e = edge_begin; e < edge_end; ++e) {
            const int v          = network.csr_head[static_cast<std::size_t>(e)];
            const int link_index = network.csr_link[static_cast<std::size_t>(e)];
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
        // Guard against centroid nodes appearing as interior path nodes.
        if (node != origin && node < network.first_thru_node) {
            return {};
        }
    }
    std::reverse(links.begin(), links.end());
    return links;
}

}  // namespace iita
