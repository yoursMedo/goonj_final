#include "VelvetDiffuser.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace
{
    // Uniform number in [0, 1), built straight from mt19937's 32-bit output.
    // std::uniform_real_distribution is implementation-defined, so macOS (libc++) and
    // Linux (libstdc++) could turn the same seed into different numbers. This can't.
    double uniform01 (std::mt19937& rng)
    {
        return static_cast<double> (rng()) / 4294967296.0;   // divide by 2^32
    }

    std::size_t nextPowerOfTwo (std::size_t n)
    {
        std::size_t p = 1;
        while (p < n)
            p <<= 1;
        return p;
    }
}

void VelvetDiffuser::prepare (double sampleRate, std::uint32_t seed)
{
    generateSequence (sampleRate, seed);

    // Next power of two above the longest sequence we could need. The +1 makes it strictly
    // above; at 25 ms and 192 kHz that is 4801 -> 8192 samples.
    const double rate = std::max (sampleRate, bufferSizingRate);
    const auto maxLength = static_cast<std::size_t> (std::ceil (lengthMs * rate / 1000.0)) + 1;
    buffer.assign (nextPowerOfTwo (maxLength), 0.0f);
    mask = buffer.size() - 1;
    writeIndex = 0;
}

void VelvetDiffuser::reset() noexcept
{
    std::fill (buffer.begin(), buffer.end(), 0.0f);
    writeIndex = 0;
}

void VelvetDiffuser::generateSequence (double sampleRate, std::uint32_t seed)
{
    lengthSamples = static_cast<int> (std::lround (lengthMs * sampleRate / 1000.0));
    gridSize      = std::max (1, static_cast<int> (std::lround (sampleRate / density)));   // Td
    const int numPulses = std::max (1, lengthSamples / gridSize);                         // floor

    std::mt19937 rng (seed);
    const double endLevel = endLevelDb / 20.0;

    std::vector<double> gains (static_cast<std::size_t> (numPulses));
    tapPositions.assign (static_cast<std::size_t> (numPulses), 0);
    double energy = 0.0;

    for (int m = 0; m < numPulses; ++m)
    {
        // Two random numbers per pulse, drawn in this order for every pulse (including m = 0),
        // so changing the first-pulse rule never shifts the rest of the sequence.
        const double r1 = uniform01 (rng);   // where in its cell the pulse sits
        const double r2 = uniform01 (rng);   // its sign

        int k = m * gridSize + static_cast<int> (std::floor (r1 * (gridSize - 1)));
        double sign = (r2 < 0.5) ? -1.0 : 1.0;

        if (m == 0)
        {
            k = 0;        // onset exactly at the predelay, not up to Td samples later
            sign = 1.0;
        }

        // Exponential envelope: 0 dB at k = 0, endLevelDb at k = lengthSamples.
        const double g = std::pow (10.0, endLevel * static_cast<double> (k) / lengthSamples);

        const auto mi = static_cast<std::size_t> (m);
        tapPositions[mi] = static_cast<std::size_t> (k);
        gains[mi] = sign * g;
        energy += g * g;
    }

    // Normalise so the sum of squared gains is 1, i.e. the filter passes energy unchanged,
    // like the allpasses did.
    const double norm = 1.0 / std::sqrt (energy);
    tapGains.resize (gains.size());
    for (std::size_t m = 0; m < gains.size(); ++m)
        tapGains[m] = static_cast<float> (gains[m] * norm);
}

float VelvetDiffuser::process (float x) noexcept
{
    buffer[writeIndex] = x;

    // Sparse convolution: y[n] = sum over pulses of gain_m * x[n - k_m].
    // (writeIndex - k) underflows for k > writeIndex, but unsigned arithmetic wraps
    // modulo 2^64, and masking with a power-of-two size turns that into the right index.
    float y = 0.0f;
    const std::size_t numTaps = tapPositions.size();
    for (std::size_t m = 0; m < numTaps; ++m)
        y += tapGains[m] * buffer[(writeIndex - tapPositions[m]) & mask];

    writeIndex = (writeIndex + 1) & mask;
    return y;
}
