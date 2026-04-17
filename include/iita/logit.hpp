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

// Pointer-based overload: the hot ITA path already holds the link sequences
// inside PathAlternative objects, so passing pointers avoids an extra
// vector<int> copy per OD pair (one per K path).
std::vector<double> compute_path_size_factors(
    const std::vector<const std::vector<int>*>& paths,
    const std::vector<double>& costs,
    const std::vector<double>& link_costs);
double adaptive_theta(double shortest_cost, double scale);

}  // namespace iita
