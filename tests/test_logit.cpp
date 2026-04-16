#include "test_framework.hpp"

#include "iita/logit.hpp"

TEST_CASE(test_logit_probabilities_sum_to_one) {
    const auto probs = iita::logit_probability({10.0, 12.0}, 0.5);
    REQUIRE(probs.size() == 2);
    REQUIRE_CLOSE(probs[0] + probs[1], 1.0, 1e-9);
    REQUIRE(probs[0] > probs[1]);
}

TEST_CASE(test_psl_disjoint_paths_give_unit_ps_factors) {
    // Two disjoint paths: path 0 uses links {0,1}, path 1 uses link {2}.
    // Every link is used by exactly one path, so PS_k = 1.0 for both.
    const std::vector<std::vector<int>> paths = {{0, 1}, {2}};
    const std::vector<double> costs = {2.0, 2.0};
    const std::vector<double> link_costs = {1.0, 1.0, 2.0};
    const auto ps = iita::compute_path_size_factors(paths, costs, link_costs);
    REQUIRE(ps.size() == 2);
    REQUIRE_CLOSE(ps[0], 1.0, 1e-9);
    REQUIRE_CLOSE(ps[1], 1.0, 1e-9);
}

TEST_CASE(test_psl_sums_to_one) {
    // Disjoint paths with equal cost: PSL should give equal probabilities summing to 1.
    const std::vector<std::vector<int>> paths = {{0, 1}, {2}};
    const std::vector<double> costs = {2.0, 2.0};
    const std::vector<double> link_costs = {1.0, 1.0, 2.0};
    const auto ps = iita::compute_path_size_factors(paths, costs, link_costs);
    const auto probs = iita::psl_logit_probability(costs, ps, 0.5);
    REQUIRE(probs.size() == 2);
    REQUIRE_CLOSE(probs[0] + probs[1], 1.0, 1e-9);
}

TEST_CASE(test_psl_overlapping_paths_sums_to_one) {
    // Overlapping paths: path 0 = {0,1}, path 1 = {0,2} — share link 0.
    // PS factors are < 1 for the shared link, but probabilities must still sum to 1.
    const std::vector<std::vector<int>> paths = {{0, 1}, {0, 2}};
    const std::vector<double> costs = {2.0, 2.0};
    const std::vector<double> link_costs = {1.0, 1.0, 1.0};
    const auto ps = iita::compute_path_size_factors(paths, costs, link_costs);
    const auto probs = iita::psl_logit_probability(costs, ps, 0.5);
    REQUIRE(probs.size() == 2);
    REQUIRE_CLOSE(probs[0] + probs[1], 1.0, 1e-9);
}

TEST_CASE(test_psl_single_path_gives_probability_one) {
    const std::vector<std::vector<int>> paths = {{0, 1}};
    const std::vector<double> costs = {3.0};
    const std::vector<double> link_costs = {1.5, 1.5};
    const auto ps = iita::compute_path_size_factors(paths, costs, link_costs);
    const auto probs = iita::psl_logit_probability(costs, ps, 0.5);
    REQUIRE(probs.size() == 1);
    REQUIRE_CLOSE(probs[0], 1.0, 1e-9);
}

TEST_CASE(test_adaptive_theta_shorter_trip_is_more_deterministic) {
    // Short trip (low cost) → higher theta → tighter choice (more deterministic).
    const double theta_short = iita::adaptive_theta(1.0, 1.0);
    const double theta_long = iita::adaptive_theta(10.0, 1.0);
    REQUIRE(theta_short > theta_long);
}
