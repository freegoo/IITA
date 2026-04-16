#include <fstream>
#include <iostream>
#include <string>

#include "iita/demand.hpp"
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
        // Accept --dataset (auto-prefix) or explicit --net / --trips.
        const std::string dataset = arg_value(argc, argv, "--dataset", "");
        std::string net_path, trips_path;
        if (!dataset.empty()) {
            const std::string prefix = iita::dataset_prefix_from_dir(dataset);
            net_path   = dataset + "/" + prefix + "_net.tntp";
            trips_path = dataset + "/" + prefix + "_trips.tntp";
        } else {
            net_path   = arg_value(argc, argv, "--net",
                             "Datasets/Chicago-Sketch/ChicagoSketch_net.tntp");
            trips_path = arg_value(argc, argv, "--trips",
                             "Datasets/Chicago-Sketch/ChicagoSketch_trips.tntp");
        }

        const std::string out = arg_value(argc, argv, "--out", "output/od_integerized.csv");

        // Accept --integerize (primary) or --strategy (legacy alias).
        std::string strategy_str = arg_value(argc, argv, "--integerize", "");
        if (strategy_str.empty()) {
            strategy_str = arg_value(argc, argv, "--strategy", "S2B");
        }
        const auto strategy = iita::parse_integerization_strategy(strategy_str);
        const auto seed = std::stoull(arg_value(argc, argv, "--seed", "42"));

        iita::Network network = iita::load_tntp_network(net_path, trips_path);
        iita::IntegerizationStats stats;
        const auto int_od = iita::integerize_od(network.od_matrix, strategy, seed, &stats);

        std::ofstream file(out);
        for (std::size_t i = 1; i < int_od.size(); ++i) {
            for (std::size_t j = 1; j < int_od[i].size(); ++j) {
                if (int_od[i][j] > 0) {
                    file << i << ',' << j << ',' << int_od[i][j] << '\n';
                }
            }
        }
        std::cout << "Integerized demand written to " << out << "\n";
        std::cout << "Strategy: " << strategy_str << "\n";
        std::cout << "Seed: " << seed << "\n";
        std::cout << "Total input demand: " << stats.total_input << "\n";
        std::cout << "Total output demand: " << stats.total_output << "\n";
        std::cout << "Max abs error: " << stats.max_abs_error << "\n";
        std::cout << "Mean abs error: " << stats.mean_abs_error << "\n";
        std::cout << "Nonzero retention: " << stats.nonzero_retention << "\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
}
