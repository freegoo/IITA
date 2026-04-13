#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace iita {

enum class IntegerizationStrategy {
    kNaiveRound,
    kLargestRemainder,
    kStochasticRounding,
    kS2B
};

struct IntegerizationStats {
    double total_input = 0.0;
    std::int64_t total_output = 0;
    double total_diff = 0.0;
    double max_abs_error = 0.0;
    double mean_abs_error = 0.0;
    double nonzero_retention = 0.0;
};

std::vector<std::vector<std::int64_t>> integerize_od(
    const std::vector<std::vector<double>>& od,
    IntegerizationStrategy strategy,
    std::uint64_t seed,
    IntegerizationStats* stats = nullptr);

IntegerizationStrategy parse_integerization_strategy(const std::string& text);
std::string to_string(IntegerizationStrategy strategy);

}  // namespace iita
