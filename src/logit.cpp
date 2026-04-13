#include "iita/logit.hpp"

#include <cmath>
#include <limits>
#include <unordered_map>

namespace iita {

std::vector<double> logit_probability(const std::vector<double>& costs, double theta) {
    if (costs.empty()) {
        return {};
    }
    std::vector<double> logits(costs.size(), 0.0);
    double max_v = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < costs.size(); ++i) {
        logits[i] = -theta * costs[i];
        max_v = std::max(max_v, logits[i]);
    }
    double denom = 0.0;
    for (double& value : logits) {
        value = std::exp(value - max_v);
        denom += value;
    }
    for (double& value : logits) {
        value /= denom;
    }
    return logits;
}

std::vector<double> psl_logit_probability(
    const std::vector<double>& costs,
    const std::vector<double>& ps_factors,
    double theta) {
    if (costs.empty()) {
        return {};
    }
    std::vector<double> logits(costs.size(), 0.0);
    double max_v = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < costs.size(); ++i) {
        logits[i] = -theta * costs[i] + std::log(std::max(ps_factors[i], 1e-10));
        max_v = std::max(max_v, logits[i]);
    }
    double denom = 0.0;
    for (double& value : logits) {
        value = std::exp(value - max_v);
        denom += value;
    }
    for (double& value : logits) {
        value /= denom;
    }
    return logits;
}

std::vector<double> compute_path_size_factors(
    const std::vector<std::vector<int>>& paths,
    const std::vector<double>& costs,
    const std::vector<double>& link_costs) {
    std::unordered_map<int, int> counts;
    for (const auto& path : paths) {
        for (int link_index : path) {
            ++counts[link_index];
        }
    }
    std::vector<double> ps(paths.size(), 1.0);
    for (std::size_t i = 0; i < paths.size(); ++i) {
        double value = 0.0;
        const double denom = std::max(costs[i], 1e-9);
        for (int link_index : paths[i]) {
            value += (link_costs[static_cast<std::size_t>(link_index)] / denom) /
                     static_cast<double>(counts[link_index]);
        }
        ps[i] = std::max(value, 1e-10);
    }
    return ps;
}

double adaptive_theta(double shortest_cost, double scale) {
    return scale / std::max(shortest_cost, 1e-6);
}

}  // namespace iita
