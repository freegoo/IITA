#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "iita/csv.hpp"
#include "iita/evaluation.hpp"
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

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::string dataset = arg_value(argc, argv, "--dataset", "Datasets/Chicago-Sketch");
        const std::string prefix = iita::dataset_prefix_from_dir(dataset);
        iita::Network network = iita::load_tntp_network(
            dataset + "/" + prefix + "_net.tntp",
            dataset + "/" + prefix + "_trips.tntp");

        const auto pred = iita::read_csv(
            arg_value(argc, argv, "--pred", "output/chicago_sketch/flows.csv"));
        const auto reference = iita::read_csv(
            arg_value(argc, argv, "--ref", dataset + "/SUE.csv"));

        // Load predicted flows into the network.
        int tail_col = -1, head_col = -1, flow_col = -1;
        for (std::size_t i = 0; i < pred.header.size(); ++i) {
            if (pred.header[i] == "tail")      { tail_col = static_cast<int>(i); }
            else if (pred.header[i] == "head") { head_col = static_cast<int>(i); }
            else if (pred.header[i] == "flow") { flow_col = static_cast<int>(i); }
        }
        if (tail_col < 0 || head_col < 0 || flow_col < 0) {
            throw std::runtime_error("Prediction CSV missing tail/head/flow columns");
        }
        for (const auto& row : pred.rows) {
            const int tail = std::stoi(row.values[static_cast<std::size_t>(tail_col)]);
            const int head = std::stoi(row.values[static_cast<std::size_t>(head_col)]);
            if (auto* link = network.find_link(tail, head); link != nullptr) {
                link->flow = std::stod(row.values[static_cast<std::size_t>(flow_col)]);
            }
        }
        network.update_travel_times();

        const auto metrics = iita::evaluate_against_reference(network, reference);

        std::cout << "RMSE: "               << metrics.rmse               << "\n";
        std::cout << "MAPE: "               << metrics.mape               << "\n";
        std::cout << "Max relative error: " << metrics.max_relative_error << "\n";
        std::cout << "Mean VC ratio error: "<< metrics.mean_vc_ratio_error<< "\n";
        std::cout << "Travel time bias: "   << metrics.travel_time_bias   << "\n";

        // Optional JSON output.
        const std::string out = arg_value(argc, argv, "--out", "");
        if (!out.empty()) {
            std::filesystem::create_directories(
                std::filesystem::path(out).parent_path());
            std::ofstream f(out);
            f << "{\n";
            f << "  \"rmse\": "               << metrics.rmse               << ",\n";
            f << "  \"mape\": "               << metrics.mape               << ",\n";
            f << "  \"max_relative_error\": " << metrics.max_relative_error << ",\n";
            f << "  \"mean_vc_ratio_error\": "<< metrics.mean_vc_ratio_error<< ",\n";
            f << "  \"travel_time_bias\": "   << metrics.travel_time_bias   << "\n";
            f << "}\n";
            std::cout << "Metrics written to " << out << "\n";
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
}
