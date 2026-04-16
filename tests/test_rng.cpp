#include <cmath>
#include <cstdint>
#include <numeric>

#include "test_framework.hpp"

#include "iita/rng.hpp"

TEST_CASE(test_multinomial_sum_conserved) {
    std::mt19937_64 rng(12345);
    const std::vector<double> probs = {0.1, 0.3, 0.4, 0.2};
    std::vector<std::int64_t> out;
    iita::sample_multinomial(rng, 1000, probs, out);
    REQUIRE(out.size() == 4);
    const std::int64_t total = std::accumulate(out.begin(), out.end(), std::int64_t{0});
    REQUIRE(total == 1000);
}

TEST_CASE(test_multinomial_reproducible_with_same_seed) {
    std::mt19937_64 rng1(99999);
    std::mt19937_64 rng2(99999);
    const std::vector<double> probs = {0.25, 0.25, 0.25, 0.25};
    std::vector<std::int64_t> out1, out2;
    iita::sample_multinomial(rng1, 100, probs, out1);
    iita::sample_multinomial(rng2, 100, probs, out2);
    REQUIRE(out1.size() == out2.size());
    for (std::size_t i = 0; i < out1.size(); ++i) {
        REQUIRE(out1[i] == out2[i]);
    }
}

TEST_CASE(test_multinomial_single_nonzero_bucket) {
    // probs = {0, 0, 1} → all vehicles in last bucket.
    std::mt19937_64 rng(42);
    const std::vector<double> probs = {0.0, 0.0, 1.0};
    std::vector<std::int64_t> out;
    iita::sample_multinomial(rng, 50, probs, out);
    REQUIRE(out.size() == 3);
    REQUIRE(out[0] == 0);
    REQUIRE(out[1] == 0);
    REQUIRE(out[2] == 50);
}

TEST_CASE(test_multinomial_all_counts_nonnegative) {
    std::mt19937_64 rng(777);
    const std::vector<double> probs = {0.5, 0.3, 0.2};
    std::vector<std::int64_t> out;
    iita::sample_multinomial(rng, 200, probs, out);
    for (const auto c : out) {
        REQUIRE(c >= 0);
    }
}

TEST_CASE(test_gumbel_mean_approx_euler_mascheroni) {
    // Gumbel(0, scale=1) has mean = Euler-Mascheroni constant ≈ 0.5772.
    // Use 20 000 samples; tolerance ±0.05 is very conservative at this N.
    std::mt19937_64 rng(42);
    const int N = 20000;
    double sum = 0.0;
    for (int i = 0; i < N; ++i) {
        sum += iita::sample_gumbel(rng, 1.0);
    }
    const double mean = sum / static_cast<double>(N);
    REQUIRE_CLOSE(mean, 0.5772, 0.05);
}
