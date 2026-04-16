#include "iita/evaluation.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace iita {
namespace {

int find_column(const CsvTable& table, const std::string& name) {
    for (std::size_t i = 0; i < table.header.size(); ++i) {
        if (table.header[i] == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

double parse_double(const std::string& s) {
    return std::stod(s);
}

}  // namespace

FlowMetrics evaluate_against_reference(const Network& network, const CsvTable& reference) {
    const int tail_col = find_column(reference, "tail") >= 0 ? find_column(reference, "tail")
                                                             : find_column(reference, "From");
    const int head_col = find_column(reference, "head") >= 0 ? find_column(reference, "head")
                                                             : find_column(reference, "To");
    const int flow_col = find_column(reference, "flow") >= 0 ? find_column(reference, "flow")
                                                             : find_column(reference, "Flow");
    const int vc_col = find_column(reference, "vc_ratio") >= 0 ? find_column(reference, "vc_ratio")
                                                                : find_column(reference, "VC_Ratio");
    const int tt_col = find_column(reference, "travel_time") >= 0 ? find_column(reference, "travel_time")
                                                                   : find_column(reference, "Cost");
    if (tail_col < 0 || head_col < 0 || flow_col < 0) {
        throw std::runtime_error("Reference CSV missing required columns");
    }

    double se = 0.0;
    double ape = 0.0;
    double max_re = 0.0;
    double vc_err = 0.0;
    double tt_bias = 0.0;
    std::size_t count = 0;

    for (const auto& row : reference.rows) {
        const int tail = std::stoi(row.values[static_cast<std::size_t>(tail_col)]);
        const int head = std::stoi(row.values[static_cast<std::size_t>(head_col)]);
        const double ref_flow = parse_double(row.values[static_cast<std::size_t>(flow_col)]);
        const Link* link = network.find_link(tail, head);
        if (link == nullptr) {
            continue;
        }
        const double err = link->flow - ref_flow;
        se += err * err;
        const double re = std::abs(err) / std::max(1.0, std::abs(ref_flow));
        ape += re;
        max_re = std::max(max_re, re);
        if (vc_col >= 0) {
            const double ref_vc = parse_double(row.values[static_cast<std::size_t>(vc_col)]);
            const double pred_vc = link->capacity > 0.0 ? link->flow / link->capacity : 0.0;
            vc_err += std::abs(pred_vc - ref_vc);
        }
        if (tt_col >= 0) {
            const double ref_tt = parse_double(row.values[static_cast<std::size_t>(tt_col)]);
            tt_bias += link->travel_time - ref_tt;
        }
        ++count;
    }

    FlowMetrics metrics;
    if (count > 0) {
        metrics.rmse = std::sqrt(se / static_cast<double>(count));
        metrics.mape = ape / static_cast<double>(count);
        metrics.max_relative_error = max_re;
        metrics.mean_vc_ratio_error = vc_err / static_cast<double>(count);
        metrics.travel_time_bias = tt_bias / static_cast<double>(count);
    }
    return metrics;
}

void write_assignment_outputs(
    const Network& network,
    const AssignmentResult& result,
    const IntegerizationStats& demand_stats,
    const AssignmentOptions& options,
    const ProgramTiming& timing,
    const std::string& out_dir,
    const FlowMetrics* sue_metrics,
    const FlowMetrics* ue_metrics) {
    std::filesystem::create_directories(out_dir);

    {
        std::ofstream flows(out_dir + "/flows.csv");
        flows << "link_id,tail,head,flow,travel_time,capacity,vc_ratio\n";
        for (const Link& link : network.links) {
            flows << link.id << ',' << link.tail << ',' << link.head << ','
                  << link.flow << ',' << link.travel_time << ',' << link.capacity
                  << ',' << (link.capacity > 0.0 ? link.flow / link.capacity : 0.0) << '\n';
        }
    }

    {
        std::ofstream flows(out_dir + "/relaxed_flows.csv");
        flows << "link_id,tail,head,relaxed_flow\n";
        for (std::size_t i = 0; i < network.links.size() && i < result.relaxed_link_flows.size(); ++i) {
            const Link& link = network.links[i];
            flows << link.id << ',' << link.tail << ',' << link.head << ','
                  << result.relaxed_link_flows[i] << '\n';
        }
    }

    {
        std::ofstream metrics(out_dir + "/metrics.json");
        metrics << "{\n";
        // --- Run configuration ---
        metrics << "  \"integerize_strategy\": \"" << options.integerize_strategy << "\",\n";
        metrics << "  \"seed\": " << options.seed << ",\n";
        metrics << "  \"max_k_paths\": " << options.max_k_paths << ",\n";
        metrics << "  \"auto_theta\": " << (options.auto_theta ? "true" : "false") << ",\n";
        metrics << "  \"adaptive_theta\": " << (options.adaptive_theta ? "true" : "false") << ",\n";
        metrics << "  \"use_psl\": " << (options.use_psl ? "true" : "false") << ",\n";
        metrics << "  \"overlap_threshold\": " << options.overlap_threshold << ",\n";
        metrics << "  \"theta\": " << result.resolved_theta << ",\n";
        metrics << "  \"max_iters\": " << options.max_iters << ",\n";
        metrics << "  \"vht_gap\": " << options.vht_gap << ",\n";
        // --- Demand integerization ---
        metrics << "  \"total_input_demand\": " << demand_stats.total_input << ",\n";
        metrics << "  \"total_output_demand\": " << demand_stats.total_output << ",\n";
        metrics << "  \"max_abs_error\": " << demand_stats.max_abs_error << ",\n";
        metrics << "  \"mean_abs_error\": " << demand_stats.mean_abs_error << ",\n";
        metrics << "  \"nonzero_retention\": " << demand_stats.nonzero_retention << ",\n";
        // --- Assignment results ---
        metrics << "  \"total_assigned_vehicles\": " << result.total_assigned_vehicles << ",\n";
        metrics << "  \"iteration_count\": " << result.iterations.size() << ",\n";
        // --- Timing ---
        metrics << "  \"load_seconds\": " << timing.load_seconds << ",\n";
        metrics << "  \"integerize_seconds\": " << timing.integerize_seconds << ",\n";
        metrics << "  \"assignment_seconds\": " << timing.assignment_seconds << ",\n";
        metrics << "  \"expected_loading_seconds\": " << result.expected_loading_seconds << ",\n";
        metrics << "  \"final_integer_loading_seconds\": " << result.final_integer_loading_seconds << ",\n";
        metrics << "  \"evaluation_seconds\": " << timing.evaluation_seconds << ",\n";
        metrics << "  \"total_seconds\": " << timing.total_seconds;
        if (sue_metrics != nullptr) {
            metrics << ",\n  \"sue_rmse\": " << sue_metrics->rmse
                    << ",\n  \"sue_mape\": " << sue_metrics->mape
                    << ",\n  \"sue_max_relative_error\": " << sue_metrics->max_relative_error
                    << ",\n  \"sue_mean_vc_ratio_error\": " << sue_metrics->mean_vc_ratio_error
                    << ",\n  \"sue_travel_time_bias\": " << sue_metrics->travel_time_bias;
        }
        if (ue_metrics != nullptr) {
            metrics << ",\n  \"ue_rmse\": " << ue_metrics->rmse
                    << ",\n  \"ue_mape\": " << ue_metrics->mape
                    << ",\n  \"ue_max_relative_error\": " << ue_metrics->max_relative_error
                    << ",\n  \"ue_mean_vc_ratio_error\": " << ue_metrics->mean_vc_ratio_error
                    << ",\n  \"ue_travel_time_bias\": " << ue_metrics->travel_time_bias;
        }
        metrics << "\n}\n";
    }

    {
        std::ofstream report(out_dir + "/report.md");
        report << "# IITA Report\n\n";
        report << "- Integerize strategy: `" << options.integerize_strategy << "`\n";
        report << "- Seed: `" << options.seed << "`\n";
        report << "- Max K: `" << options.max_k_paths << "`\n";
        report << "- Theta: `" << result.resolved_theta << "`"
               << (options.auto_theta ? " *(auto)*" : "") << "\n";
        report << "- Adaptive theta: `" << (options.adaptive_theta ? "true" : "false") << "`\n";
        report << "- PSL: `" << (options.use_psl ? "true" : "false") << "`\n";
        report << "- Max iters: `" << options.max_iters << "`\n";
        report << "- Iterations run: `" << result.iterations.size() << "`\n";
        report << "- VHT gap: `" << options.vht_gap << "`\n";
        report << "- Integerized demand: `" << demand_stats.total_output << "`\n";
        report << "- Final assigned vehicles: `" << result.total_assigned_vehicles << "`\n";
        report << "- Load time (s): `" << timing.load_seconds << "`\n";
        report << "- Integerize time (s): `" << timing.integerize_seconds << "`\n";
        report << "- Assignment time (s): `" << timing.assignment_seconds << "`\n";
        report << "- Expected loading time (s): `" << result.expected_loading_seconds << "`\n";
        report << "- Final integer loading time (s): `" << result.final_integer_loading_seconds << "`\n";
        report << "- Evaluation time (s): `" << timing.evaluation_seconds << "`\n";
        report << "- Total program time (s): `" << timing.total_seconds << "`\n";
        if (sue_metrics != nullptr) {
            report << "- SUE RMSE: `" << sue_metrics->rmse << "`\n";
            report << "- SUE MAPE: `" << sue_metrics->mape << "`\n";
            report << "- SUE max relative error: `" << sue_metrics->max_relative_error << "`\n";
            report << "- SUE mean VC ratio error: `" << sue_metrics->mean_vc_ratio_error << "`\n";
            report << "- SUE travel time bias: `" << sue_metrics->travel_time_bias << "`\n";
        }
        if (ue_metrics != nullptr) {
            report << "- UE RMSE: `" << ue_metrics->rmse << "`\n";
            report << "- UE MAPE: `" << ue_metrics->mape << "`\n";
            report << "- UE max relative error: `" << ue_metrics->max_relative_error << "`\n";
            report << "- UE mean VC ratio error: `" << ue_metrics->mean_vc_ratio_error << "`\n";
            report << "- UE travel time bias: `" << ue_metrics->travel_time_bias << "`\n";
        }
        report << "\n## Iterations\n\n";
        report << "| iter | flow_l1 | flow_linf | tstt |\n";
        report << "| --- | --- | --- | --- |\n";
        for (const auto& iter : result.iterations) {
            report << "| " << iter.iteration << " | " << iter.flow_l1 << " | "
                   << iter.flow_linf << " | " << iter.tstt << " |\n";
        }
    }

    {
        std::ofstream paths(out_dir + "/path_records.csv");
        paths << "origin,destination,path_index,flow,probability,cost,num_links,path\n";
        for (const auto& row : result.path_records) {
            paths << row << '\n';
        }
    }

    {
        std::ofstream turns(out_dir + "/turn_movements.csv");
        turns << "junction_node,from_node,to_node,volume\n";
        for (const auto& turn : result.turn_movements) {
            turns << turn.via_node << ',' << turn.from_node << ','
                  << turn.to_node << ',' << turn.flow << '\n';
        }
    }
}

}  // namespace iita
