#include "iita/tntp.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace iita {
namespace {

std::string trim(const std::string& s) {
    std::size_t first = 0;
    while (first < s.size() && std::isspace(static_cast<unsigned char>(s[first]))) {
        ++first;
    }
    std::size_t last = s.size();
    while (last > first && std::isspace(static_cast<unsigned char>(s[last - 1]))) {
        --last;
    }
    return s.substr(first, last - first);
}

std::vector<std::string> split_ws(std::string line) {
    std::replace(line.begin(), line.end(), ';', ' ');
    std::istringstream iss(line);
    std::vector<std::string> parts;
    std::string token;
    while (iss >> token) {
        parts.push_back(token);
    }
    return parts;
}

int parse_metadata_int(const std::string& line) {
    const auto parts = split_ws(line);
    if (parts.empty()) {
        throw std::runtime_error("Invalid metadata line: " + line);
    }
    return std::stoi(parts.back());
}

}  // namespace

Network load_tntp_network(const std::string& net_file, const std::string& trips_file) {
    Network network;

    {
        std::ifstream in(net_file);
        if (!in) {
            throw std::runtime_error("Failed to open net file: " + net_file);
        }
        std::string line;
        bool in_body = false;
        while (std::getline(in, line)) {
            const std::string t = trim(line);
            if (t.empty()) {
                continue;
            }
            if (!in_body) {
                if (t.rfind("<NUMBER OF ZONES>", 0) == 0) {
                    network.num_zones = parse_metadata_int(t);
                } else if (t.rfind("<NUMBER OF NODES>", 0) == 0) {
                    network.num_nodes = parse_metadata_int(t);
                } else if (t.rfind("<FIRST THRU NODE>", 0) == 0) {
                    network.first_thru_node = parse_metadata_int(t);
                } else if (t.rfind("<END OF METADATA>", 0) == 0) {
                    in_body = true;
                }
                continue;
            }
            if (t[0] == '~') {
                continue;
            }
            const auto parts = split_ws(t);
            if (parts.size() < 10) {
                continue;
            }
            Link link;
            link.id = static_cast<int>(network.links.size());
            link.tail = std::stoi(parts[0]);
            link.head = std::stoi(parts[1]);
            link.capacity = std::stod(parts[2]);
            link.length = std::stod(parts[3]);
            link.fftt = std::stod(parts[4]);
            link.b_coef = std::stod(parts[5]);
            link.power = std::stod(parts[6]);
            link.toll = std::stod(parts[8]);
            link.link_type = std::stoi(parts[9]);
            link.travel_time = link.fftt;
            network.links.push_back(link);
        }
    }

    network.od_matrix.assign(
        static_cast<std::size_t>(network.num_zones + 1),
        std::vector<double>(static_cast<std::size_t>(network.num_zones + 1), 0.0));

    {
        std::ifstream in(trips_file);
        if (!in) {
            throw std::runtime_error("Failed to open trips file: " + trips_file);
        }
        std::string line;
        int origin = -1;
        while (std::getline(in, line)) {
            const std::string t = trim(line);
            if (t.empty() || t[0] == '<') {
                continue;
            }
            if (t.rfind("Origin", 0) == 0) {
                const auto parts = split_ws(t);
                if (parts.size() < 2) {
                    throw std::runtime_error("Invalid Origin line: " + t);
                }
                origin = std::stoi(parts[1]);
                continue;
            }
            if (origin <= 0) {
                continue;
            }
            std::string cleaned = t;
            std::replace(cleaned.begin(), cleaned.end(), ';', ' ');
            std::replace(cleaned.begin(), cleaned.end(), ':', ' ');
            std::istringstream iss(cleaned);
            int dest = 0;
            double demand = 0.0;
            while (iss >> dest >> demand) {
                if (dest >= 0 && dest <= network.num_zones) {
                    network.od_matrix[origin][dest] += demand;
                }
            }
        }
    }

    network.initialize_adjacency();
    network.rebuild_edge_lookup();
    network.reset_flows();
    validate_network(network);
    return network;
}

int validate_network(const Network& network) {
    int warnings = 0;
    const int max_node = network.num_nodes;

    for (const Link& link : network.links) {
        if (link.tail < 1 || link.tail > max_node) {
            std::cerr << "[validate] link " << link.id
                      << " tail=" << link.tail
                      << " out of range [1," << max_node << "]\n";
            ++warnings;
        }
        if (link.head < 1 || link.head > max_node) {
            std::cerr << "[validate] link " << link.id
                      << " head=" << link.head
                      << " out of range [1," << max_node << "]\n";
            ++warnings;
        }
        if (link.capacity <= 0.0) {
            std::cerr << "[validate] link " << link.id
                      << " (" << link.tail << "->" << link.head << ")"
                      << " capacity=" << link.capacity << " <= 0\n";
            ++warnings;
        }
        if (link.fftt <= 0.0) {
            std::cerr << "[validate] link " << link.id
                      << " (" << link.tail << "->" << link.head << ")"
                      << " fftt=" << link.fftt << " <= 0\n";
            ++warnings;
        }
    }
    if (warnings > 0) {
        std::cerr << "[validate] " << warnings << " issue(s) found in network ("
                  << network.links.size() << " links, "
                  << network.num_nodes << " nodes, "
                  << network.num_zones << " zones)\n";
    }
    return warnings;
}

}  // namespace iita
