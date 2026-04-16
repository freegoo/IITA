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

TEST_CASE(test_s2b_conserves_matrix_total) {
    // S2B should preserve the rounded total across the entire matrix.
    std::vector<std::vector<double>> od = {
        {0.0, 0.0, 0.0},
        {0.0, 2.3, 5.7},
        {0.0, 0.0, 0.0}
    };
    iita::IntegerizationStats stats;
    const auto int_od = iita::integerize_od(od, iita::IntegerizationStrategy::kS2B, 42, &stats);
    // round(2.3 + 5.7) = 8
    REQUIRE(stats.total_output == 8);
    REQUIRE(int_od[1][1] + int_od[1][2] == 8);
}

TEST_CASE(test_naive_round_truncates_below_half) {
    std::vector<std::vector<double>> od = {
        {0.0, 0.0, 0.0},
        {0.0, 0.4, 0.6}
    };
    iita::IntegerizationStats stats;
    const auto int_od = iita::integerize_od(od, iita::IntegerizationStrategy::kNaiveRound, 42, &stats);
    // 0.4 → 0, 0.6 → 1
    REQUIRE(int_od[1][1] == 0);
    REQUIRE(int_od[1][2] == 1);
}

TEST_CASE(test_integerize_stats_nonzero_retention) {
    // All-positive OD entries should give nonzero_retention = 1.0.
    std::vector<std::vector<double>> od = {
        {0.0, 0.0, 0.0},
        {0.0, 5.0, 3.0}
    };
    iita::IntegerizationStats stats;
    iita::integerize_od(od, iita::IntegerizationStrategy::kLargestRemainder, 42, &stats);
    REQUIRE_CLOSE(stats.nonzero_retention, 1.0, 1e-9);
}
