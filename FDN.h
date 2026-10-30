#pragma once

#include "DelayLine.h"
#include <array>

class FDN {
public:
    static constexpr std::size_t N = 8;

    void prepare(double sampleRate)
    {
        fs = sampleRate;

        // Delay lengths in ms: spread out and not multiples of each other,
        // so the modes don't pile up (Part 6 of the lesson).
        constexpr std::array<double, N> delayMs { 29.7, 37.1, 41.1, 43.7,
                                                  53.3, 59.9, 67.1, 73.3 };

        for (std::size_t i = 0; i < N; ++i)
        {
            lengths[i] = static_cast<std::size_t>(delayMs[i] * 0.001 * fs);
            lines[i].allocate(lengths[i]);
        }
        setDecay(decaySeconds);
    }

    // Part 4: g_i = 10^(-3 * m_i / (T60 * fs)), so every mode decays at the same rate.
    void setDecay(float t60)
    {
        decaySeconds = t60;
        for (std::size_t i = 0; i < N; ++i)
            gains[i] = std::pow(10.0f, -3.0f * static_cast<float>(lengths[i])
                                       / (t60 * static_cast<float>(fs)));
    }

    void process(float inL, float inR, float& outL, float& outR)
    {
        // 1. Read every delay line's output.
        std::array<float, N> s {};
        for (std::size_t i = 0; i < N; ++i)
            s[i] = lines[i].read(lengths[i]);

        // 2. Output: even lines to the left, odd lines to the right, with signs,
        //    so left and right are different (stereo).
        outL = 0.35f * (s[0] - s[2] + s[4] - s[6]);
        outR = 0.35f * (s[1] - s[3] + s[5] - s[7]);

        // 3. Decay: apply each line's gain.
        for (std::size_t i = 0; i < N; ++i)
            s[i] *= gains[i];

        // 4. Householder matrix: each output = its input minus (2/N) times the sum.
        float sum = 0.0f;
        for (float v : s) sum += v;
        const float k = (2.0f / static_cast<float>(N)) * sum;

        // 5. Write mixed feedback plus the input back into each line.
        const float in = 0.5f * (inL + inR);
        for (std::size_t i = 0; i < N; ++i)
            lines[i].write(s[i] - k + inputSigns[i] * in);
    }

private:
    std::array<DelayLine, N> lines;
    std::array<std::size_t, N> lengths {};
    std::array<float, N> gains {};
    static constexpr std::array<float, N> inputSigns { 1, -1, 1, -1, 1, -1, 1, -1 };
    double fs = 48000.0;
    float decaySeconds = 2.0f;
};