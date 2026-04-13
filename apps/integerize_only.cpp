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
        const std::string trips = arg_value(argc, argv, "--trips", "Datasets/Chicago-Sketch/ChicagoSketch_trips.tntp");
        const std::string net = arg_value(argc, argv, "--net", "Datasets/Chicago-Sketch/ChicagoSketch_net.tntp");
        const std::string out = arg_value(argc, argv, "--out", "results/od_integerized.csv");
        const auto strategy = iita::parse_integerization_strategy(arg_value(argc, argv, "--strategy", "S2B"));

        iita::Network network = iita::load_tntp_network(net, trips);
        iita::IntegerizationStats stats;
        const auto int_od = iita::integerize_od(network.od_matrix, strategy, 42, &stats);

        std::ofstream file(out);
        for (std::size_t i = 1; i < int_od.size(); ++i) {
            for (std::size_t j = 1; j < int_od[i].size(); ++j) {
                if (int_od[i][j] > 0) {
                    file << i << ',' << j << ',' << int_od[i][j] << '\n';
                }
            }
        }
        std::cout << "Integerized demand written to " << out << "\n";
        std::cout << "Total output demand: " << stats.total_output << "\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
}
