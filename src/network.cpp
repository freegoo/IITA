#include "iita/network.hpp"

#include <cmath>
#include <filesystem>

namespace iita {

std::uint64_t edge_key(int tail, int head) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(tail)) << 32U) |
           static_cast<std::uint32_t>(head);
}

std::string dataset_prefix_from_dir(const std::string& dataset_dir) {
    const std::filesystem::path dir(dataset_dir);
    const std::string name = dir.filename().string();
    if (name == "Chicago-Sketch") {
        return "ChicagoSketch";
    }
    if (name == "chicago-regional") {
        return "ChicagoRegional";
    }
    return name;
}

void Network::initialize_adjacency() {
    adjacency.assign(static_cast<std::size_t>(num_nodes + 1), {});
    for (std::size_t i = 0; i < links.size(); ++i) {
        const Link& link = links[i];
        if (link.tail >= 0 && link.tail < static_cast<int>(adjacency.size())) {
            adjacency[link.tail].push_back({link.head, static_cast<int>(i)});
        }
    }
}

void Network::rebuild_edge_lookup() {
    edge_to_link.clear();
    for (std::size_t i = 0; i < links.size(); ++i) {
        edge_to_link[edge_key(links[i].tail, links[i].head)] = static_cast<int>(i);
    }
}

void Network::reset_flows() {
    for (Link& link : links) {
        link.flow = 0.0;
        link.travel_time = link.fftt;
    }
}

void Network::update_travel_times() {
    for (Link& link : links) {
        const double ratio = link.capacity > 0.0 ? link.flow / link.capacity : 0.0;
        link.travel_time = link.fftt * (1.0 + link.b_coef * std::pow(ratio, link.power));
    }
}

double Network::total_system_travel_time() const {
    double total = 0.0;
    for (const Link& link : links) {
        total += link.flow * link.travel_time;
    }
    return total;
}

double Network::total_od_demand() const {
    double total = 0.0;
    for (const auto& row : od_matrix) {
        for (double value : row) {
            total += value;
        }
    }
    return total;
}

const Link* Network::find_link(int tail, int head) const {
    auto it = edge_to_link.find(edge_key(tail, head));
    return it == edge_to_link.end() ? nullptr : &links[it->second];
}

Link* Network::find_link(int tail, int head) {
    auto it = edge_to_link.find(edge_key(tail, head));
    return it == edge_to_link.end() ? nullptr : &links[it->second];
}

}  // namespace iita
