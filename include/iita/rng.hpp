#pragma once

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace iita {

// Gumbel(0, scale) sample via direct 53-bit uniform, inlined to eliminate
// std::uniform_real_distribution construction overhead at hot-loop call sites.
inline double sample_gumbel(std::mt19937_64& rng, double scale) {
    constexpr double kInv2Pow53 = 1.0 / 9007199254740992.0;  // 1 / 2^53
    const double u = (static_cast<double>(rng() >> 11) + 1.0) * kInv2Pow53;
    const double u_clamped = u >= 1.0 ? 1.0 - 1e-15 : u;
    return -scale * std::log(-std::log(u_clamped));
}

int sample_categorical(std::mt19937_64& rng, const std::vector<double>& probs);

// Draw a multinomial(n, probs) sample and write the counts into `out`
// (resized to probs.size()).  Runs in O(K) time using the sequential
// conditional-binomial construction, replacing per-vehicle categorical
// sampling in the final integer loading pass.
void sample_multinomial(
    std::mt19937_64& rng,
    std::int64_t n,
    const std::vector<double>& probs,
    std::vector<std::int64_t>& out);

}  // namespace iita
