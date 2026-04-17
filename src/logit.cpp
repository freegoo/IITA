#include "iita/logit.hpp"

#include <cmath>
#include <limits>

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
    const std::vector<const std::vector<int>*>& paths,
    const std::vector<double>& costs,
    const std::vector<double>& link_costs) {
    // Thread-local dense count array; `touched` lets us reset only visited
    // entries in O(sum|path_i|) rather than a full O(n_links) clear.
    thread_local std::vector<int> link_counts;
    if (link_counts.size() < link_costs.size()) {
        link_counts.assign(link_costs.size(), 0);
    }
    thread_local std::vector<int> touched;
    touched.clear();

    for (const auto* path : paths) {
        for (int link_index : *path) {
            const std::size_t idx = static_cast<std::size_t>(link_index);
            if (link_counts[idx] == 0) {
                touched.push_back(link_index);
            }
            ++link_counts[idx];
        }
    }

    std::vector<double> ps(paths.size(), 1.0);
    for (std::size_t i = 0; i < paths.size(); ++i) {
        double value = 0.0;
        const double denom = std::max(costs[i], 1e-9);
        for (int link_index : *paths[i]) {
            const std::size_t idx = static_cast<std::size_t>(link_index);
            value += (link_costs[idx] / denom) /
                     static_cast<double>(link_counts[idx]);
        }
        ps[i] = std::max(value, 1e-10);
    }

    for (int link_index : touched) {
        link_counts[static_cast<std::size_t>(link_index)] = 0;
    }
    return ps;
}

std::vector<double> compute_path_size_factors(
    const std::vector<std::vector<int>>& paths,
    const std::vector<double>& costs,
    const std::vector<double>& link_costs) {
    std::vector<const std::vector<int>*> ptrs;
    ptrs.reserve(paths.size());
    for (const auto& p : paths) {
        ptrs.push_back(&p);
    }
    return compute_path_size_factors(ptrs, costs, link_costs);
}

double adaptive_theta(double shortest_cost, double scale) {
    return scale / std::max(shortest_cost, 1e-6);
}

}  // namespace iita
