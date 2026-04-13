#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iita/demand.hpp"
#include "iita/ktrees.hpp"
#include "iita/network.hpp"

namespace iita {

struct IterationSummary {
    int iteration = 0;
    double flow_l1 = 0.0;
    double flow_linf = 0.0;
    double tstt = 0.0;
};

struct AssignmentOptions {
    int max_k_paths = 19;
    double theta = 0.5;
    bool adaptive_theta = true;
    bool use_psl = true;
    double overlap_threshold = 0.95;
    int max_iters = 20;
    double flow_gap = 1e-4;
    std::uint64_t seed = 42;
    bool capture_paths = true;
};

struct AssignmentResult {
    std::vector<double> link_flows;
    std::vector<double> relaxed_link_flows;
    std::vector<IterationSummary> iterations;
    std::vector<std::string> path_records;
    std::int64_t total_assigned_vehicles = 0;
    double expected_loading_seconds = 0.0;
    double final_integer_loading_seconds = 0.0;
    double assignment_total_seconds = 0.0;
};

AssignmentResult run_integer_assignment(
    Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const AssignmentOptions& options);

}  // namespace iita
