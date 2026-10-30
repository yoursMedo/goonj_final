#pragma once

#include "DelayLine.h"
#include <array>

struct OnePole {
    float b0 = 1.0f, a1 = 0.0f, z1 = 0.0f;

    void setGains(float g0, float gPi)
    {
        a1 = (g0 - gPi) / (g0 + gPi);
        b0 = 2.0f * g0 * gPi / (g0 + gPi);
    }

    float process(float x)
   {
        z1 = b0 * x + a1 * z1;
        return z1;
   }

    void reset() { z1 = 0.0f; }

};

class FDN {
public:
    static constexpr std::size_t N = 8;

    void prepare(double sampleRate)
    {
        fs = sampleRate;

        constexpr std::array<double, N> delayMs { 29.7, 37.1, 41.1, 43.7,
                                                  53.3, 59.9, 67.1, 73.3 };

        for (std::size_t i = 0; i < N; ++i)
        {
            lengths[i] = static_cast<std::size_t>(delayMs[i] * 0.001 * fs);
            lines[i].allocate(lengths[i]);
        }

        for (auto& f : filters) f.reset();
        setDecay(decaySeconds, dampingAmount);
    }

    void setDecay(float t60, float damping)
    {
        decaySeconds  = t60;
        dampingAmount = damping;
        const float t60High = t60 * (1.0f - 0.9f * damping);

        for (std::size_t i = 0; i < N; ++i)
        {
            const auto m = static_cast<float>(lengths[i]);
            const auto g0  = std::pow(10.0f, -3.0f * m / (t60     * static_cast<float>(fs)));
            const auto gPi = std::pow(10.0f, -3.0f * m / (t60High * static_cast<float>(fs)));
            filters[i].setGains(g0, gPi);
        }
    }

    void process(float inL, float inR, float& outL, float& outR)
    {
        std::array<float, N> s {};
        for (std::size_t i = 0; i < N; ++i)
            s[i] = lines[i].read(lengths[i]);

        outL = 0.35f * (s[0] - s[2] + s[4] - s[6]);
        outR = 0.35f * (s[1] - s[3] + s[5] - s[7]);

        for (std::size_t i = 0; i < N; ++i)
            s[i] = filters[i].process(s[i]);

        float sum = 0.0f;
        for (float v : s) sum += v;
        const float k = (2.0f / static_cast<float>(N)) * sum;

        const float in = 0.5f * (inL + inR);
        for (std::size_t i = 0; i < N; ++i)
            lines[i].write(s[i] - k + inputSigns[i] * in);
    }

private:
    std::array<DelayLine, N> lines;
    std::array<std::size_t, N> lengths {};
    std::array<OnePole, N> filters;
    static constexpr std::array<float, N> inputSigns { 1, -1, 1, -1, 1, -1, 1, -1 };
    double fs = 48000.0;
    float decaySeconds = 2.0f;
    float dampingAmount = 0.5f;
};