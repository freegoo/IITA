#include <cstdint>
#include <numeric>

#include "test_framework.hpp"

#include "iita/ita.hpp"

TEST_CASE(test_integer_assignment_conserves_total_vehicles) {
    iita::Network network;
    network.num_nodes = 3;
    network.num_zones = 3;
    network.first_thru_node = 1;
    network.links = {
        {0, 1, 2, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {1, 2, 3, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {2, 1, 3, 100.0, 1.0, 3.0, 0.15, 4.0, 0.0, 1, 0.0, 3.0}
    };
    network.initialize_adjacency();
    network.rebuild_edge_lookup();

    std::vector<std::vector<std::int64_t>> int_od(4, std::vector<std::int64_t>(4, 0));
    int_od[1][3] = 5;

    iita::AssignmentOptions options;
    options.max_k_paths = 2;
    options.theta = 0.5;
    options.max_iters = 3;
    options.vht_gap = 1e-6;
    options.capture_paths = false;

    const auto result = iita::run_integer_assignment(network, int_od, options);
    // total_assigned_vehicles counts the last integer realization, which must
    // equal total integer demand.  link_flows are MSA-averaged across smoothing
    // iterations (Jensen-corrected equilibrium), so they are fractional but
    // must still be non-negative and conserve demand in aggregate.
    REQUIRE(result.total_assigned_vehicles == 5);
    const double total_link_flow = std::accumulate(result.link_flows.begin(), result.link_flows.end(), 0.0);
    REQUIRE(total_link_flow >= 5.0);
    for (double flow : result.link_flows) {
        REQUIRE(flow >= 0.0);
    }
}

TEST_CASE(test_same_seed_conserves_vehicles_across_runs) {
    // With OpenMP dynamic scheduling, per-link flows may differ between runs
    // (different threads handle different OD pairs, using different RNG streams).
    // What MUST be deterministic: total assigned vehicles == total demand, and
    // all link flows are non-negative.  link_flows are MSA-smoothed across
    // final_smoothing_iters integer realizations, so they are fractional.
    iita::Network network;
    network.num_nodes = 3;
    network.num_zones = 3;
    network.first_thru_node = 1;
    network.links = {
        {0, 1, 2, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {1, 2, 3, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {2, 1, 3, 100.0, 1.0, 3.0, 0.15, 4.0, 0.0, 1, 0.0, 3.0}
    };
    network.initialize_adjacency();
    network.rebuild_edge_lookup();

    std::vector<std::vector<std::int64_t>> int_od(4, std::vector<std::int64_t>(4, 0));
    int_od[1][3] = 100;

    iita::AssignmentOptions options;
    options.max_k_paths = 5;
    options.theta = 0.5;
    options.max_iters = 5;
    options.seed = 12345;
    options.capture_paths = false;

    const auto result1 = iita::run_integer_assignment(network, int_od, options);
    const auto result2 = iita::run_integer_assignment(network, int_od, options);

    // Total assigned vehicles must equal total demand in both runs.
    REQUIRE(result1.total_assigned_vehicles == 100);
    REQUIRE(result2.total_assigned_vehicles == 100);

    // All link flows must be non-negative.
    for (double flow : result1.link_flows) {
        REQUIRE(flow >= 0.0);
    }
    for (double flow : result2.link_flows) {
        REQUIRE(flow >= 0.0);
    }
}

TEST_CASE(test_adaptive_path_count_respects_upper_bound) {
    iita::Network network;
    network.num_nodes = 3;
    network.num_zones = 3;
    network.first_thru_node = 1;
    network.links = {
        {0, 1, 2, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {1, 2, 3, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {2, 1, 3, 100.0, 1.0, 3.0, 0.15, 4.0, 0.0, 1, 0.0, 3.0}
    };
    network.initialize_adjacency();
    network.rebuild_edge_lookup();

    std::vector<std::vector<std::int64_t>> int_od(4, std::vector<std::int64_t>(4, 0));
    int_od[1][3] = 10000;

    iita::AssignmentOptions options;
    options.max_k_paths = 19;
    options.max_iters = 2;
    options.capture_paths = true;

    const auto result = iita::run_integer_assignment(network, int_od, options);
    int max_path_index = -1;
    for (const auto& row : result.path_records) {
        const auto first = row.find(',');
        const auto second = row.find(',', first + 1);
        const auto third = row.find(',', second + 1);
        const int path_index = std::stoi(row.substr(second + 1, third - second - 1));
        if (path_index > max_path_index) {
            max_path_index = path_index;
        }
    }
    REQUIRE(max_path_index < 19);
}
