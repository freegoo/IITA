#include "test_framework.hpp"

#include "iita/logit.hpp"

TEST_CASE(test_logit_probabilities_sum_to_one) {
    const auto probs = iita::logit_probability({10.0, 12.0}, 0.5);
    REQUIRE(probs.size() == 2);
    REQUIRE_CLOSE(probs[0] + probs[1], 1.0, 1e-9);
    REQUIRE(probs[0] > probs[1]);
}
