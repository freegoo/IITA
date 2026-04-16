#pragma once

#include <string>

#include "iita/network.hpp"

namespace iita {

Network load_tntp_network(const std::string& net_file, const std::string& trips_file);

// Check link attribute sanity after loading.  Prints warnings to stderr for:
//   - link tail/head node id outside [1, num_nodes]
//   - non-positive capacity or free-flow travel time
// Returns the number of warnings emitted (0 = clean dataset).
int validate_network(const Network& network);

}  // namespace iita
