#include "iita/demand.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <stdexcept>

namespace iita {
namespace {

std::int64_t llround_to_i64(double value) {
    return static_cast<std::int64_t>(std::llround(value));
}

}  // namespace

std::vector<std::vector<std::int64_t>> integerize_od(
    const std::vector<std::vector<double>>& od,
    IntegerizationStrategy strategy,
    std::uint64_t seed,
    IntegerizationStats* stats) {
    std::vector<std::vector<std::int64_t>> out(
        od.size(), std::vector<std::int64_t>(od.empty() ? 0 : od.front().size(), 0));
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> unif(0.0, 1.0);

    double total_input = 0.0;
    std::int64_t total_output = 0;
    double total_abs_error = 0.0;
    double max_abs_error = 0.0;
    std::int64_t nonzero_input = 0;
    std::int64_t nonzero_output = 0;

    for (std::size_t r = 0; r < od.size(); ++r) {
        const auto& row = od[r];
        auto& row_out = out[r];

        if (strategy == IntegerizationStrategy::kLargestRemainder ||
            strategy == IntegerizationStrategy::kS2B) {
            std::vector<std::pair<double, int>> fractional;
            std::int64_t row_sum = 0;
            const std::int64_t target = llround_to_i64(
                std::accumulate(row.begin(), row.end(), 0.0));
            for (std::size_t s = 0; s < row.size(); ++s) {
                const double value = row[s];
                if (strategy == IntegerizationStrategy::kS2B && value > 0.0 && value < 1.0) {
                    row_out[s] = static_cast<std::int64_t>(std::floor(value)) +
                                 (unif(rng) < (value - std::floor(value)) ? 1 : 0);
                } else {
                    row_out[s] = static_cast<std::int64_t>(std::floor(value));
                    fractional.push_back({value - std::floor(value), static_cast<int>(s)});
                }
                row_sum += row_out[s];
            }
            std::sort(fractional.begin(), fractional.end(), [](const auto& a, const auto& b) {
                if (a.first != b.first) {
                    return a.first > b.first;
                }
                return a.second < b.second;
            });
            const std::int64_t delta = target - row_sum;
            for (std::int64_t i = 0;
                 i < delta && i < static_cast<std::int64_t>(fractional.size());
                 ++i) {
                ++row_out[static_cast<std::size_t>(fractional[static_cast<std::size_t>(i)].second)];
            }
        } else {
            for (std::size_t s = 0; s < row.size(); ++s) {
                const double value = row[s];
                if (strategy == IntegerizationStrategy::kNaiveRound) {
                    row_out[s] = llround_to_i64(value);
                } else {
                    row_out[s] = static_cast<std::int64_t>(std::floor(value)) +
                                 (unif(rng) < (value - std::floor(value)) ? 1 : 0);
                }
            }
        }

        for (std::size_t s = 0; s < row.size(); ++s) {
            const double value = row[s];
            total_input += value;
            total_output += row_out[s];
            const double err = std::abs(value - static_cast<double>(row_out[s]));
            total_abs_error += err;
            max_abs_error = std::max(max_abs_error, err);
            if (value > 0.0) {
                ++nonzero_input;
                if (row_out[s] > 0) {
                    ++nonzero_output;
                }
            }
        }
    }

    if (stats != nullptr) {
        stats->total_input = total_input;
        stats->total_output = total_output;
        stats->total_diff = static_cast<double>(total_output) - total_input;
        stats->max_abs_error = max_abs_error;
        stats->mean_abs_error = od.empty() || od.front().empty()
                                    ? 0.0
                                    : total_abs_error / static_cast<double>(od.size() * od.front().size());
        stats->nonzero_retention = nonzero_input == 0
                                       ? 1.0
                                       : static_cast<double>(nonzero_output) /
                                             static_cast<double>(nonzero_input);
    }
    return out;
}

IntegerizationStrategy parse_integerization_strategy(const std::string& text) {
    if (text == "S1" || text == "round" || text == "naive") {
        return IntegerizationStrategy::kNaiveRound;
    }
    if (text == "S2" || text == "largest-remainder") {
        return IntegerizationStrategy::kLargestRemainder;
    }
    if (text == "S3" || text == "stochastic") {
        return IntegerizationStrategy::kStochasticRounding;
    }
    if (text == "S2B") {
        return IntegerizationStrategy::kS2B;
    }
    throw std::invalid_argument("Unknown integerization strategy: " + text);
}

std::string to_string(IntegerizationStrategy strategy) {
    switch (strategy) {
        case IntegerizationStrategy::kNaiveRound:
            return "S1";
        case IntegerizationStrategy::kLargestRemainder:
            return "S2";
        case IntegerizationStrategy::kStochasticRounding:
            return "S3";
        case IntegerizationStrategy::kS2B:
            return "S2B";
    }
    return "S2B";
}

}  // namespace iita
