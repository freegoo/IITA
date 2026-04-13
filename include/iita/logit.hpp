#pragma once

#include <vector>

namespace iita {

std::vector<double> logit_probability(const std::vector<double>& costs, double theta);
std::vector<double> psl_logit_probability(
    const std::vector<double>& costs,
    const std::vector<double>& ps_factors,
    double theta);
std::vector<double> compute_path_size_factors(
    const std::vector<std::vector<int>>& paths,
    const std::vector<double>& costs,
    const std::vector<double>& link_costs);
double adaptive_theta(double shortest_cost, double scale);

}  // namespace iita
