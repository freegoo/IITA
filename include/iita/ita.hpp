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
    int max_iters = 200;
    double vht_gap = 1e-6;
    std::uint64_t seed = 42;
    bool capture_paths = true;
};

struct AssignmentResult {
    struct TurnMovementRecord {
        int from_node = 0;
        int via_node = 0;
        int to_node = 0;
        int in_link_id = -1;
        int out_link_id = -1;
        std::int64_t flow = 0;
    };

    std::vector<double> link_flows;
    std::vector<double> relaxed_link_flows;
    std::vector<IterationSummary> iterations;
    std::vector<std::string> path_records;
    std::vector<TurnMovementRecord> turn_movements;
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
