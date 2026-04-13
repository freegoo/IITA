#include <vector>

#include "test_framework.hpp"

#include "iita/demand.hpp"

TEST_CASE(test_largest_remainder_row_total) {
    std::vector<std::vector<double>> od = {
        {0.0, 0.0, 0.0},
        {0.0, 1.2, 2.7}
    };
    iita::IntegerizationStats stats;
    const auto int_od = iita::integerize_od(
        od, iita::IntegerizationStrategy::kLargestRemainder, 42, &stats);
    REQUIRE(int_od[1][1] + int_od[1][2] == 4);
}
