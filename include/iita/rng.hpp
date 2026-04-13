#pragma once

#include <cstdint>
#include <random>
#include <vector>

namespace iita {

double sample_gumbel(std::mt19937_64& rng, double scale);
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
