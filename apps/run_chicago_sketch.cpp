#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>

#include "iita/csv.hpp"
#include "iita/demand.hpp"
#include "iita/evaluation.hpp"
#include "iita/ita.hpp"
#include "iita/tntp.hpp"

namespace {

std::string arg_value(int argc, char** argv, const std::string& name, const std::string& def) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (argv[i] == name) {
            return argv[i + 1];
        }
    }
    return def;
}

bool has_flag(int argc, char** argv, const std::string& name) {
    for (int i = 1; i < argc; ++i) {
        if (argv[i] == name) {
            return true;
        }
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        using Clock = std::chrono::steady_clock;
        const auto total_start = Clock::now();
        const std::string dataset = arg_value(argc, argv, "--dataset", "Datasets/Chicago-Sketch");
        const std::string prefix = iita::dataset_prefix_from_dir(dataset);
        const std::string net = dataset + "/" + prefix + "_net.tntp";
        const std::string trips = dataset + "/" + prefix + "_trips.tntp";
        const std::string out_dir = arg_value(argc, argv, "--out", "output/chicago_sketch");

        const auto load_start = Clock::now();
        iita::Network network = iita::load_tntp_network(net, trips);
        const double load_seconds = std::chrono::duration<double>(Clock::now() - load_start).count();

        // Optional demand scaling: multiply every OD entry by the given factor.
        const double demand_scale = std::stod(arg_value(argc, argv, "--demand-scale", "1.0"));
        if (demand_scale != 1.0) {
            for (auto& row : network.od_matrix)
                for (auto& v : row)
                    v *= demand_scale;
        }

        iita::IntegerizationStats demand_stats;
        const auto strategy = iita::parse_integerization_strategy(
            arg_value(argc, argv, "--integerize", "S2B"));
        const auto seed = std::stoull(arg_value(argc, argv, "--seed", "42"));
        const auto int_start = Clock::now();
        const auto int_od = iita::integerize_od(network.od_matrix, strategy, seed, &demand_stats);
        const double integerize_seconds = std::chrono::duration<double>(Clock::now() - int_start).count();

        iita::AssignmentOptions options;
        options.integerize_strategy = iita::to_string(strategy);
        options.max_k_paths = std::stoi(arg_value(argc, argv, "--max-k", "19"));
        {
            const std::string theta_str = arg_value(argc, argv, "--theta", "0.5");
            if (theta_str == "auto") {
                options.auto_theta = true;
                // options.theta will be overwritten inside run_integer_assignment;
                // keep the default 0.5 as a fallback for display before assignment.
            } else {
                options.theta = std::stod(theta_str);
            }
        }
        options.auto_theta_n_sample = std::stoi(arg_value(argc, argv, "--theta-sample", "50"));
        options.adaptive_theta = has_flag(argc, argv, "--adaptive-theta");
        options.max_iters = std::stoi(arg_value(argc, argv, "--max-iters", "200"));
        options.vht_gap = std::stod(
            arg_value(argc, argv, "--vht-gap", arg_value(argc, argv, "--flow-gap", "1e-4")));
        options.final_smoothing_iters =
            std::stoi(arg_value(argc, argv, "--final-smooth", "8"));
        options.seed = seed;
        options.capture_paths = has_flag(argc, argv, "--capture-paths");

        const auto assign_start = Clock::now();
        const iita::AssignmentResult result = iita::run_integer_assignment(network, int_od, options);
        const double assignment_seconds = std::chrono::duration<double>(Clock::now() - assign_start).count();
        const auto eval_start = Clock::now();
        const auto sue = iita::read_csv(dataset + "/SUE.csv");
        const auto ue = iita::read_csv(dataset + "/UE.csv");
        const auto sue_metrics = iita::evaluate_against_reference(network, sue);
        const auto ue_metrics = iita::evaluate_against_reference(network, ue);
        const double evaluation_seconds = std::chrono::duration<double>(Clock::now() - eval_start).count();
        const double total_seconds = std::chrono::duration<double>(Clock::now() - total_start).count();
        const iita::ProgramTiming timing{
            load_seconds,
            integerize_seconds,
            assignment_seconds,
            evaluation_seconds,
            total_seconds
        };
        iita::write_assignment_outputs(
            network, result, demand_stats, options, timing, out_dir, &sue_metrics, &ue_metrics);

        std::cout << "Completed assignment.\n";
        std::cout << "Links: " << network.links.size() << "\n";
        std::cout << "Zones: " << network.num_zones << "\n";
        std::cout << "Assigned vehicles: " << result.total_assigned_vehicles << "\n";
        std::cout << "Iterations: " << result.iterations.size() << "\n";
        if (options.auto_theta) {
            std::cout << "Theta (auto): " << result.resolved_theta << "\n";
        } else {
            std::cout << "Theta: " << options.theta << "\n";
        }
        std::cout << "SUE RMSE: " << sue_metrics.rmse << "\n";
        std::cout << "UE RMSE: " << ue_metrics.rmse << "\n";
        std::cout << "Program seconds: " << total_seconds << "\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
}
