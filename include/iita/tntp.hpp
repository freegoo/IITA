#pragma once

#include <string>

#include "iita/network.hpp"

namespace iita {

Network load_tntp_network(const std::string& net_file, const std::string& trips_file);

}  // namespace iita
