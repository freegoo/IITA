#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace iita {

struct Link {
    int id = -1;
    int tail = 0;
    int head = 0;
    double capacity = 0.0;
    double length = 0.0;
    double fftt = 0.0;
    double b_coef = 0.15;
    double power = 4.0;
    double toll = 0.0;
    int link_type = 0;
    double flow = 0.0;
    double travel_time = 0.0;
};

struct Network {
    int num_zones = 0;
    int num_nodes = 0;
    int first_thru_node = 1;
    std::vector<Link> links;
    std::vector<std::vector<std::pair<int, int>>> adjacency;
    // CSR adjacency for cache-friendly Dijkstra.
    // csr_ptr[u] .. csr_ptr[u+1]-1 are the indices into csr_head / csr_link
    // for all outgoing edges from node u.  Built by initialize_adjacency().
    std::vector<int> csr_ptr;   // size: num_nodes + 2
    std::vector<int> csr_head;  // destination node of each edge (size: links.size())
    std::vector<int> csr_link;  // link index of each edge   (size: links.size())
    std::vector<std::vector<double>> od_matrix;
    std::unordered_map<std::uint64_t, int> edge_to_link;

    void initialize_adjacency();
    void rebuild_edge_lookup();
    void reset_flows();
    void update_travel_times();
    double total_system_travel_time() const;
    double total_od_demand() const;
    const Link* find_link(int tail, int head) const;
    Link* find_link(int tail, int head);
};

std::uint64_t edge_key(int tail, int head);
std::string dataset_prefix_from_dir(const std::string& dataset_dir);

}  // namespace iita
