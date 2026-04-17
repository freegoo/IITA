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
    // When true, theta is computed from the network's OD shortest-path cost
    // distribution before the first iteration and overwrites the value above.
    // The chosen formula sets sigma so that the mean Gumbel path perturbation
    // equals one standard deviation of sampled OD costs — network-scale-aware.
    bool auto_theta = false;
    int auto_theta_n_sample = 50;  // origins to sample for the estimate
    bool adaptive_theta = true;
    bool use_psl = true;
    double overlap_threshold = 0.95;
    int max_iters = 200;
    double vht_gap = 1e-4;
    // Number of integer-sampling MSA iterations in the final loading phase.
    // At >1 the final loading averages multiple multinomial realizations,
    // which cancels the convex-BPR Jensen bias introduced by a single
    // integer realization (single-sample VHT can be ~20–30% above the
    // relaxed equilibrium on congested networks like chicago-regional).
    // Set to 1 to reproduce the legacy one-shot behaviour.
    int final_smoothing_iters = 8;
    std::uint64_t seed = 42;
    bool capture_paths = true;
    // Name of the OD integerization strategy used before this assignment run.
    // Set by the caller for inclusion in metrics.json output.
    std::string integerize_strategy = "S2B";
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
    // Theta actually used during assignment (equals options.theta unless
    // options.auto_theta was true, in which case it is the computed value).
    double resolved_theta = 0.0;
    double expected_loading_seconds = 0.0;
    double final_integer_loading_seconds = 0.0;
    double assignment_total_seconds = 0.0;
};

// Compute a network-scale-aware theta by sampling OD shortest-path costs.
// Samples min(network.num_zones, n_sample) evenly-spaced origins, runs
// unperturbed Dijkstra from each, and returns:
//   theta = 0.5772 * median_OD_cost / std_OD_cost
// so that the mean Gumbel path perturbation equals one std dev of OD costs.
// Result is clamped to [0.1, 20.0].  Called automatically when
// AssignmentOptions::auto_theta is true.
double compute_auto_theta(const Network& network, int n_sample = 50);

AssignmentResult run_integer_assignment(
    Network& network,
    const std::vector<std::vector<std::int64_t>>& int_od,
    const AssignmentOptions& options);

}  // namespace iita
