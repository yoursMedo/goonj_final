#pragma once

#include "DelayLine.h"
#include "VelvetDiffuser.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>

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

struct Allpass {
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

// Glides a value toward a target with a one-pole (exponential) curve.
// Snaps exactly onto the target once it's within 1e-4, so settled values are exact.
// The state is kept in double: delay lengths are thousands of samples, where a float can only
// step by about 0.00024. In float, each glide step would round to zero while still up to
// ~0.9 samples short of the target, leaving the delay fractional and the snap never reached.
struct Smoother {
    float target = 0.0f;
    float current = 0.0f;   // the value in use, as a float
    double state = 0.0;     // the glide itself, in double precision
    double coeff = 1.0;

    void setTime(double seconds, double updateRate)
    {
        coeff = 1.0 - std::exp(-1.0 / (seconds * updateRate));
    }

    void snap()
    {
        state = target;
        current = target;
    }

    float next()
    {
        state += coeff * (static_cast<double>(target) - state);
        if (std::abs(static_cast<double>(target) - state) < 1.0e-4)
            state = target;
        current = static_cast<float>(state);
        return current;
    }
};

namespace fdn_detail
{
    // Row `row` of the 16x16 Sylvester Hadamard matrix, as +1/-1 signs:
    // entry i is +1 if (i AND row) has an even number of 1 bits, else -1.
    constexpr std::array<float, 16> hadamardRow(unsigned row)
    {
        std::array<float, 16> r {};
        for (unsigned i = 0; i < 16; ++i)
            r[i] = (std::popcount(i & row) % 2 == 0) ? 1.0f : -1.0f;
        return r;
    }
}

class FDN {
public:
    static constexpr std::size_t N = 16;
    static constexpr std::size_t numDiffusers = 4;
    static constexpr float maxSize = 2.0f;
    static constexpr float maxPredelayMs = 500.0f;
    static constexpr std::size_t controlInterval = 32;   // update filter coefficients every 32 samples

    void prepare(double sampleRate)
    {
        fs = sampleRate;

        // Lines 0-7 take the left input, lines 8-15 the right. The lengths are
        // interleaved so each half covers the whole 23-97 ms range.
        constexpr std::array<double, N> delayMs {
            23.1, 27.9, 33.7, 40.3, 49.1, 59.3, 71.9, 87.1,    // left half
            25.7, 31.3, 37.9, 45.7, 55.3, 66.7, 80.9, 97.3 };  // right half

        for (std::size_t i = 0; i < N; ++i)
        {
            baseLengths[i] = delayMs[i] * 0.001 * fs;
            // Allocate for the largest Size, so changing Size never needs new memory.
            // +4: room for the cubic interpolator's extra taps.
            lines[i].allocate(static_cast<std::size_t>(baseLengths[i] * maxSize) + 4);
        }

        // One diffuser chain per side, with slightly different lengths so L and R differ.
        constexpr std::array<double, numDiffusers> diffuserMsL { 4.77, 3.60, 12.73, 9.31 };
        constexpr std::array<double, numDiffusers> diffuserMsR { 4.93, 3.43, 12.31, 9.71 };
        for (std::size_t k = 0; k < numDiffusers; ++k)
        {
            diffusersL[k].prepare(static_cast<std::size_t>(diffuserMsL[k] * 0.001 * fs));
            diffusersR[k].prepare(static_cast<std::size_t>(diffuserMsR[k] * 0.001 * fs));
        }

        // Velvet diffusers: regenerated here on every sample-rate change, so their length (ms)
        // and density (pulses/s) stay the same at 44.1, 48 or 96 kHz.
        velvetL.prepare(fs, VelvetDiffuser::seedL);
        velvetR.prepare(fs, VelvetDiffuser::seedR);

        // Allpass/velvet crossfade: 20 ms, and start at the chosen diffuser with no fade.
        diffuserFadeStep = static_cast<float>(1.0 / (0.020 * fs));
        diffuserFade = diffuserFadeTarget;
        updateDiffuserGains();

        maxPredelaySamples = static_cast<std::size_t>(maxPredelayMs * 0.001 * fs) + 4;
        predelayL.allocate(maxPredelaySamples);
        predelayR.allocate(maxPredelaySamples);

        // Delay lengths glide per sample; decay, damping and diffusion per control block.
        for (auto& l : lineLengths) l.setTime(0.15, fs);
        predelayLength.setTime(0.15, fs);
        const double controlRate = fs / static_cast<double>(controlInterval);
        decay.setTime(0.05, controlRate);
        damping.setTime(0.05, controlRate);
        diffusion.setTime(0.05, controlRate);

        // Set targets from the stored values, then jump straight to them.
        setSize(sizeAmount);
        setPredelay(predelayMs);
        setDecay(decay.target, damping.target);
        setDiffusion(diffusion.target);
        for (auto& l : lineLengths) l.snap();
        predelayLength.snap();
        decay.snap();
        damping.snap();
        diffusion.snap();

        for (auto& f : filters) f.reset();
        controlCounter = 0;
        updateControl();
    }

    // The setters only set targets. The values glide there inside process(),
    // so turning a knob never makes a delay or coefficient jump.

    void setSize(float size)
    {
        sizeAmount = std::clamp(size, 0.1f, maxSize);
        for (std::size_t i = 0; i < N; ++i)
        {
            // Target a whole number of samples: once settled, the cubic read is exact,
            // so the interpolator adds no extra filtering inside the loop.
            const double len = std::round(baseLengths[i] * sizeAmount);
            lineLengths[i].target = static_cast<float>(
                std::clamp(len, 2.0, static_cast<double>(lines[i].size()) - 2.0));
        }
    }

    void setPredelay(float ms)
    {
        predelayMs = ms;
        const double len = std::round(ms * 0.001 * fs);
        predelayLength.target = static_cast<float>(
            std::clamp(len, 2.0, static_cast<double>(maxPredelaySamples) - 2.0));
    }

    void setDecay(float t60, float dampingAmount)
    {
        decay.target   = t60;
        damping.target = dampingAmount;
    }

    void setDiffusion(float amount)
    {
        diffusion.target = amount;
    }

    // 0 = allpass chain, 1 = velvet diffuser. A change crossfades over 20 ms.
    void setDiffuserType(int type)
    {
        diffuserFadeTarget = (type == 1) ? 1.0f : 0.0f;
    }

    void process(float inL, float inR, float& outL, float& outR)
    {
        // 0. Every 32 samples, recompute filter and diffuser coefficients.
        if (controlCounter == 0)
            updateControl();
        if (++controlCounter == controlInterval)
            controlCounter = 0;

        // 1. Read every delay line's output, at its gliding (possibly fractional) length.
        std::array<float, N> s {};
        for (std::size_t i = 0; i < N; ++i)
            s[i] = lines[i].readCubic(lineLengths[i].next());

        // 2. Output taps: each side sums all 16 lines with a different Hadamard row.
        //    The two rows are orthogonal, so L and R are decorrelated.
        float l = 0.0f, r = 0.0f;
        for (std::size_t i = 0; i < N; ++i)
        {
            l += tapSignsL[i] * s[i];
            r += tapSignsR[i] * s[i];
        }
        outL = outputGain * l;
        outR = outputGain * r;

        // 3. Decay and damping: one-pole lowpass per line.
        for (std::size_t i = 0; i < N; ++i)
            s[i] = filters[i].process(s[i]);

        // 4. Feedback matrix: normalized 16x16 Hadamard, applied with a fast butterfly.
        hadamard16(s);

        // 5. Predelay and diffusion, separately for each side.
        const float pd = predelayLength.next();
        float xL = predelayL.readCubic(pd);
        float xR = predelayR.readCubic(pd);
        predelayL.write(inL);
        predelayR.write(inR);
        // Both diffusers run all the time, so switching never starts one from silence.
        float apL = xL, apR = xR;
        for (std::size_t k = 0; k < numDiffusers; ++k)
        {
            apL = diffusersL[k].process(apL);
            apR = diffusersR[k].process(apR);
        }
        const float vL = velvetL.process(xL);
        const float vR = velvetR.process(xR);

        // Step the crossfade toward its target. min/max make it land exactly on 0 or 1.
        if (diffuserFade < diffuserFadeTarget)
        {
            diffuserFade = std::min(diffuserFade + diffuserFadeStep, diffuserFadeTarget);
            updateDiffuserGains();
        }
        else if (diffuserFade > diffuserFadeTarget)
        {
            diffuserFade = std::max(diffuserFade - diffuserFadeStep, diffuserFadeTarget);
            updateDiffuserGains();
        }
        xL = allpassGain * apL + velvetGain * vL;
        xR = allpassGain * apR + velvetGain * vR;

        // 6. Write back: left input into lines 0-7, right input into lines 8-15.
        for (std::size_t i = 0; i < N / 2; ++i)
            lines[i].write(s[i] + inputGain * inputSigns[i] * xL);
        for (std::size_t i = N / 2; i < N; ++i)
            lines[i].write(s[i] + inputGain * inputSigns[i] * xR);
    }

private:
    // Equal-power crossfade: cos/sin of a quarter turn, so allpassGain^2 + velvetGain^2 = 1.
    // That keeps the level steady because the two diffusers' outputs are (nearly) uncorrelated.
    void updateDiffuserGains()
    {
        const float angle = diffuserFade * 1.5707963f;   // pi / 2
        allpassGain = std::cos(angle);
        velvetGain  = std::sin(angle);
    }

    // Advance the slow smoothers one step and recompute coefficients from them.
    void updateControl()
    {
        const float t60Low  = std::max(decay.next(), 0.05f);
        const float d       = damping.next();
        const float t60High = std::max(t60Low * (1.0f - 0.9f * d), 0.05f);
        const float fsF     = static_cast<float>(fs);

        for (std::size_t i = 0; i < N; ++i)
        {
            const float m   = lineLengths[i].current;   // the length right now, mid-glide or not
            const float g0  = std::pow(10.0f, -3.0f * m / (t60Low  * fsF));
            const float gPi = std::pow(10.0f, -3.0f * m / (t60High * fsF));
            filters[i].setGains(g0, gPi);
        }

        constexpr std::array<float, numDiffusers> baseGains { 0.75f, 0.75f, 0.625f, 0.625f };
        const float amount = diffusion.next();
        for (std::size_t k = 0; k < numDiffusers; ++k)
        {
            diffusersL[k].g = baseGains[k] * amount;
            diffusersR[k].g = baseGains[k] * amount;
        }
    }

    // Fast Walsh-Hadamard transform: 4 stages of add/subtract butterflies,
    // then scale by 1/sqrt(16) = 1/4 so the matrix is orthogonal.
    static void hadamard16(std::array<float, N>& x)
    {
        for (std::size_t len = 1; len < N; len *= 2)
            for (std::size_t i = 0; i < N; i += 2 * len)
                for (std::size_t j = i; j < i + len; ++j)
                {
                    const float a = x[j];
                    const float b = x[j + len];
                    x[j]       = a + b;
                    x[j + len] = a - b;
                }

        for (auto& v : x)
            v *= 0.25f;
    }

    // Two different Hadamard rows for the outputs: orthogonal sign patterns.
    static constexpr std::array<float, N> tapSignsL = fdn_detail::hadamardRow(5);
    static constexpr std::array<float, N> tapSignsR = fdn_detail::hadamardRow(10);

    // Input signs per half. Deliberately NOT Hadamard rows: a Hadamard row would be
    // collapsed into one or two lines by the first pass through the matrix.
    static constexpr std::array<float, N> inputSigns {
         1,  1,  1, -1,  1,  1, -1, -1,     // left half
         1, -1,  1,  1, -1,  1,  1,  1 };   // right half

    // Level matching: 16 lines are driven instead of 8, and each output sums
    // 16 lines instead of 4, so both gains are scaled to keep the old loudness.
    static constexpr float inputGain  = 0.7071f;   // 1/sqrt(2)
    static constexpr float outputGain = 0.175f;    // 0.7 / sqrt(16)

    std::array<DelayLine, N> lines;
    std::array<double, N> baseLengths {};
    std::array<Smoother, N> lineLengths;   // current length of each line, in samples
    std::array<OnePole, N> filters;
    std::array<Allpass, numDiffusers> diffusersL;
    std::array<Allpass, numDiffusers> diffusersR;
    VelvetDiffuser velvetL;
    VelvetDiffuser velvetR;
    float diffuserFade = 1.0f;          // 0 = allpass, 1 = velvet
    float diffuserFadeTarget = 1.0f;    // default: velvet
    float diffuserFadeStep = 0.001f;
    float allpassGain = 0.0f;
    float velvetGain = 1.0f;
    DelayLine predelayL;
    DelayLine predelayR;
    Smoother predelayLength;
    std::size_t maxPredelaySamples = 4;
    double fs = 48000.0;
    float sizeAmount = 1.0f;
    float predelayMs = 20.0f;
    Smoother decay     { 2.0f, 2.0f };
    Smoother damping   { 0.5f, 0.5f };
    Smoother diffusion { 0.4f, 0.4f };
    std::size_t controlCounter = 0;
};
