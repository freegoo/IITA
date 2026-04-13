#pragma once

#include <string>

#include "iita/csv.hpp"
#include "iita/ita.hpp"
#include "iita/network.hpp"

namespace iita {

struct FlowMetrics {
    double rmse = 0.0;
    double mape = 0.0;
    double max_relative_error = 0.0;
    double mean_vc_ratio_error = 0.0;
    double travel_time_bias = 0.0;
};

struct ProgramTiming {
    double load_seconds = 0.0;
    double integerize_seconds = 0.0;
    double assignment_seconds = 0.0;
    double evaluation_seconds = 0.0;
    double total_seconds = 0.0;
};

FlowMetrics evaluate_against_reference(const Network& network, const CsvTable& reference);
void write_assignment_outputs(
    const Network& network,
    const AssignmentResult& result,
    const IntegerizationStats& demand_stats,
    const AssignmentOptions& options,
    const ProgramTiming& timing,
    const std::string& out_dir,
    const FlowMetrics* sue_metrics,
    const FlowMetrics* ue_metrics);

}  // namespace iita
