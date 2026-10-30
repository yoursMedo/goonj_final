#pragma once

#include "DelayLine.h"
#include <algorithm>
#include <array>
#include <cstddef>

static constexpr float maxPredelayMs = 500.0f;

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

struct AllPass {
    DelayLine line;
    std::size_t length = 1;
    float g = 0.0f;

    void prepare(std::size_t len)
    {
        length = len;
        line.allocate(len);
    }

    float process(float x)
    {
        const float d = line.read(length);
        const float v = x + g * d;
        line.write(v);
        return d - g * v;
    }
};

class FDN {
public:
    static constexpr std::size_t N = 8;
    static constexpr float maxSize = 2.0f;
    static constexpr float maxPredelayMs = 200.0f;

    void prepare(double sampleRate)
    {
        fs = sampleRate;

        constexpr std::array<double, N> delayMs { 29.7, 37.1, 41.1, 43.7,
                                                  53.3, 59.9, 67.1, 73.3 };
        for (std::size_t i = 0; i < N; ++i)
        {
            baseLengths[i] = delayMs[i] * 0.001 * fs;
            // Allocate for the largest Size, so changing Size never needs new memory.
            lines[i].allocate(static_cast<std::size_t>(baseLengths[i] * maxSize) + 1);
        }

        constexpr std::array<double, 4> diffuserMs { 4.77, 3.60, 12.73, 9.31 };
        for (std::size_t i = 0; i < 4; ++i)
            diffusers[i].prepare(static_cast<std::size_t>(diffuserMs[i] * 0.001 * fs));

        maxPredelaySamples = static_cast<std::size_t>(maxPredelayMs * 0.001 * fs) + 1;
        predelayLine.allocate(maxPredelaySamples);

        for (auto& f : filters) f.reset();
        setSize(sizeAmount);
        setPredelay(predelayMs);
        setDecay(decaySeconds, dampingAmount);
        setDiffusion(diffusionAmount);
    }

    // Call before setDecay: the decay filters depend on the line lengths.
    void setSize(float size)
    {
        sizeAmount = std::clamp(size, 0.1f, maxSize);
        for (std::size_t i = 0; i < N; ++i)
            lengths[i] = std::max<std::size_t>(1,
                static_cast<std::size_t>(baseLengths[i] * sizeAmount));
    }

    void setPredelay(float ms)
    {
        predelayMs = ms;
        predelaySamples = std::clamp<std::size_t>(
            static_cast<std::size_t>(ms * 0.001 * fs), 1, maxPredelaySamples);
    }

    void setDecay(float t60, float damping)
    {
        decaySeconds  = t60;
        dampingAmount = damping;

        const float t60Low  = std::max (t60, 0.05f);
        const float t60High = std::max (t60Low * (1.0f - 0.9f * damping), 0.05f);

        for (std::size_t i = 0; i < N; ++i)
        {
            const auto m = static_cast<float>(lengths[i]);
            const float g0  = std::pow(10.0f, -3.0f * m / (t60Low  * static_cast<float>(fs)));
            const float gPi = std::pow(10.0f, -3.0f * m / (t60High * static_cast<float>(fs)));
            filters[i].setGains(g0, gPi);
        }
    }

    void setDiffusion(float amount)
    {
        diffusionAmount = amount;
        diffusers[0].g = 0.75f  * amount;
        diffusers[1].g = 0.75f  * amount;
        diffusers[2].g = 0.625f * amount;
        diffusers[3].g = 0.625f * amount;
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

        // Predelay: hold back the input before it reaches the reverb.
        float in = predelayLine.read(predelaySamples);
        predelayLine.write(0.5f * (inL + inR));

        for (auto& ap : diffusers)
            in = ap.process(in);

        for (std::size_t i = 0; i < N; ++i)
            lines[i].write(s[i] - k + inputSigns[i] * in);
    }

private:
    std::array<DelayLine, N> lines;
    std::array<double, N> baseLengths {};
    std::array<std::size_t, N> lengths {};
    std::array<OnePole, N> filters;
    std::array<AllPass, 4> diffusers;
    DelayLine predelayLine;
    std::size_t predelaySamples = 1;
    std::size_t maxPredelaySamples = 1;
    static constexpr std::array<float, N> inputSigns { 1, -1, 1, -1, 1, -1, 1, -1 };
    double fs = 48000.0;
    float sizeAmount = 1.0f;
    float predelayMs = 20.0f;
    float decaySeconds = 2.0f;
    float dampingAmount = 0.5f;
    float diffusionAmount = 0.4f;
};