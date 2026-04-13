#include "test_framework.hpp"

#include "iita/tntp.hpp"

TEST_CASE(test_load_anaheim_metadata) {
    const auto network = iita::load_tntp_network(
        "Datasets/Anaheim/Anaheim_net.tntp",
        "Datasets/Anaheim/Anaheim_trips.tntp");
    REQUIRE(network.num_zones == 38);
    REQUIRE(network.num_nodes == 416);
    REQUIRE(network.first_thru_node == 39);
    REQUIRE(network.links.size() == 914);
}
