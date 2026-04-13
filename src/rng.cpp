#include "iita/rng.hpp"

#include <cmath>

namespace iita {

double sample_gumbel(std::mt19937_64& rng, double scale) {
    std::uniform_real_distribution<double> unif(1e-12, 1.0 - 1e-12);
    const double u = unif(rng);
    return -scale * std::log(-std::log(u));
}

int sample_categorical(std::mt19937_64& rng, const std::vector<double>& probs) {
    std::discrete_distribution<int> dist(probs.begin(), probs.end());
    return dist(rng);
}

void sample_multinomial(
    std::mt19937_64& rng,
    std::int64_t n,
    const std::vector<double>& probs,
    std::vector<std::int64_t>& out) {
    const std::size_t k = probs.size();
    out.assign(k, 0);
    if (k == 0 || n <= 0) {
        return;
    }
    // Sequential conditional binomial: draw counts[i] ~ Binom(remaining, p_i/rem_p).
    double remaining_p = 0.0;
    for (double p : probs) {
        remaining_p += p;
    }
    std::int64_t left = n;
    for (std::size_t i = 0; i + 1 < k; ++i) {
        if (left == 0) {
            return;
        }
        const double p_i = probs[i];
        if (p_i <= 0.0 || remaining_p <= 0.0) {
            remaining_p -= p_i;
            continue;
        }
        double q = p_i / remaining_p;
        if (q >= 1.0) {
            out[i] = left;
            left = 0;
            remaining_p -= p_i;
            continue;
        }
        std::binomial_distribution<std::int64_t> bd(left, q);
        const std::int64_t c = bd(rng);
        out[i] = c;
        left -= c;
        remaining_p -= p_i;
    }
    out[k - 1] = left;
}

}  // namespace iita
