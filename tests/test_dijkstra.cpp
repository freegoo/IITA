#include "test_framework.hpp"

#include "iita/network.hpp"
#include "iita/shortest_path.hpp"

TEST_CASE(test_shortest_path_tree_basic) {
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
    const auto tree = iita::build_shortest_path_tree(network, 1, {1.0, 1.0, 3.0});
    const auto path = iita::trace_path_links(network, 1, 3, tree.pred_link);
    REQUIRE(path.size() == 2);
    REQUIRE(path[0] == 0);
    REQUIRE(path[1] == 1);
}

TEST_CASE(test_centroid_destination_is_reachable_but_not_through_node) {
    iita::Network network;
    network.num_nodes = 4;
    network.num_zones = 2;
    network.first_thru_node = 3;
    network.links = {
        {0, 1, 3, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {1, 3, 2, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {2, 2, 4, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0}
    };
    network.initialize_adjacency();
    const auto tree = iita::build_shortest_path_tree(network, 1, {1.0, 1.0, 1.0});
    const auto path_to_dest = iita::trace_path_links(network, 1, 2, tree.pred_link);
    REQUIRE(path_to_dest.size() == 2);
    REQUIRE(path_to_dest[0] == 0);
    REQUIRE(path_to_dest[1] == 1);
    const auto path_past_dest = iita::trace_path_links(network, 1, 4, tree.pred_link);
    REQUIRE(path_past_dest.empty());
}

TEST_CASE(test_trace_path_rejects_intermediate_centroid_nodes) {
    iita::Network network;
    network.num_nodes = 4;
    network.num_zones = 2;
    network.first_thru_node = 3;
    network.links = {
        {0, 1, 3, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {1, 3, 2, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0},
        {2, 2, 4, 100.0, 1.0, 1.0, 0.15, 4.0, 0.0, 1, 0.0, 1.0}
    };

    std::vector<int> pred_link(5, -1);
    pred_link[3] = 0;
    pred_link[2] = 1;
    pred_link[4] = 2;

    const auto path = iita::trace_path_links(network, 1, 4, pred_link);
    REQUIRE(path.empty());
}
