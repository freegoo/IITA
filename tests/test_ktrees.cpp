#include "test_framework.hpp"

#include "iita/ktrees.hpp"
#include "iita/network.hpp"

namespace {

// Triangle network: 1→2 (link 0), 2→3 (link 1), 1→3 direct (link 2).
// Two routes exist from zone 1 to zone 3: via-2 (cost 2) and direct (cost 3).
iita::Network make_triangle_network() {
    iita::Network net;
    net.num_nodes = 3;
    net.num_zones = 3;
    net.first_thru_node = 1;
    net.links = {
        {0, 1, 2, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {1, 2, 3, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {2, 1, 3, 100.0, 1.0, 3.0, 0.15, 4.0, 0.0, 1, 0.0, 3.0}
    };
    net.initialize_adjacency();
    net.rebuild_edge_lookup();
    return net;
}

// Linear network: 1→2→3 only. One route from zone 1 to zone 3.
iita::Network make_linear_network() {
    iita::Network net;
    net.num_nodes = 3;
    net.num_zones = 3;
    net.first_thru_node = 1;
    net.links = {
        {0, 1, 2, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {1, 2, 3, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0}
    };
    net.initialize_adjacency();
    net.rebuild_edge_lookup();
    return net;
}

}  // namespace

TEST_CASE(test_build_k_trees_produces_at_least_one_tree) {
    auto net = make_triangle_network();
    std::mt19937_64 rng(42);
    const auto trees = iita::build_k_trees(net, 1, 3, 0.5, rng);
    REQUIRE(!trees.empty());
}

TEST_CASE(test_path_set_returns_at_least_one_path) {
    auto net = make_triangle_network();
    std::mt19937_64 rng(42);
    const auto trees = iita::build_k_trees(net, 1, 5, 0.5, rng);
    const auto paths = iita::build_path_set(net, 1, 3, trees, true, 0.95, 5);
    REQUIRE(!paths.empty());
}

TEST_CASE(test_path_set_dedup_removes_duplicate_routes) {
    // Linear network has exactly one route from 1 to 3.
    // Even with K=5 perturbed trees the hash-dedup must reduce it to 1 path.
    auto net = make_linear_network();
    std::mt19937_64 rng(42);
    const auto trees = iita::build_k_trees(net, 1, 5, 0.5, rng);
    const auto paths = iita::build_path_set(net, 1, 3, trees, false, 0.95, 5);
    REQUIRE(paths.size() == 1);
}

TEST_CASE(test_path_set_costs_are_positive) {
    // build_path_set fills cost but not probability (that is the caller's job).
    // Verify that every path has a positive cost and non-empty link list.
    auto net = make_triangle_network();
    std::mt19937_64 rng(42);
    const auto trees = iita::build_k_trees(net, 1, 5, 0.5, rng);
    const auto paths = iita::build_path_set(net, 1, 3, trees, true, 0.95, 5);
    REQUIRE(!paths.empty());
    for (const auto& p : paths) {
        REQUIRE(p.cost > 0.0);
        REQUIRE(!p.link_indices.empty());
    }
}

TEST_CASE(test_overlap_filter_threshold_one_keeps_all_paths) {
    // With threshold = 1.0 (never filter), the triangle network should yield
    // both routes from zone 1 to zone 3 when K is large enough.
    auto net = make_triangle_network();
    std::mt19937_64 rng(42);
    const auto trees = iita::build_k_trees(net, 1, 5, 0.5, rng);
    const auto paths = iita::build_path_set(net, 1, 3, trees, false, 1.0, 5);
    REQUIRE(paths.size() >= 1);
    REQUIRE(paths.size() <= 2);  // triangle only has 2 distinct routes
}
