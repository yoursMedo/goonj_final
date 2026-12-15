#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

class SpectrumFifo
{
public:
    static constexpr int fftOrder = 11;
    static constexpr std::size_t fftSize = 1u << fftOrder;

    std::atomic<double> sampleRate { 48000.0 };

    void push (float sample) noexcept
    {
        fifo[index++] = sample;
        if (index == fftSize)
        {
            if (! ready.load (std::memory_order_acquire))
            {
                block = fifo;
                ready.store (true, std::memory_order_release);
            }
            index = 0;
        }
    }

    bool pull (std::array<float, fftSize>& dest) noexcept
    {
        if (! ready.load (std::memory_order_acquire))
            return false;
        dest = block;
        ready.store (false, std::memory_order_release);
        return true;
    }

private:
    std::array<float, fftSize> fifo {};
    std::array<float, fftSize> block {};
    std::size_t index = 0;
    std::atomic<bool> ready { false };
};

class SpectrumComponent : public juce::Component, private juce::Timer
{
public:
    // Colours for the display, so the editor's theme can set them.
    struct Palette
    {
        juce::Colour background, grid, label, line;
    };

    explicit SpectrumComponent (SpectrumFifo& f) : fifo (f)
    {
        startTimerHz (30);
    }

    void setPalette (const Palette& p)
    {
        palette = p;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float w = static_cast<float> (getWidth());
        const float h = static_cast<float> (getHeight());

        g.setColour (palette.background);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setFont (juce::FontOptions (11.0f));

        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float x = xForFrequency (f, w);
            g.setColour (palette.grid);
            g.drawVerticalLine (juce::roundToInt (x), 0.0f, h);

            const auto label = f >= 1000.0f ? juce::String (juce::roundToInt (f / 1000.0f)) + "k"
                                            : juce::String (juce::roundToInt (f));
            g.setColour (palette.label);
            g.drawText (label, juce::roundToInt (x) + 3, juce::roundToInt (h) - 16, 40, 14,
                        juce::Justification::left);
        }

        for (float db = -20.0f; db > minDb; db -= 20.0f)
        {
            const float y = h * (db / minDb);
            g.setColour (palette.grid);
            g.drawHorizontalLine (juce::roundToInt (y), 0.0f, w);
            g.setColour (palette.label);
            g.drawText (juce::String (juce::roundToInt (db)) + " dB", 4, juce::roundToInt (y) + 2,
                        50, 14, juce::Justification::left);
        }

        juce::Path path;
        for (std::size_t p = 0; p < numPoints; ++p)
        {
            const float x = w * static_cast<float> (p) / static_cast<float> (numPoints - 1);
            const float y = h * (1.0f - levels[p]);
            if (p == 0) path.startNewSubPath (x, y);
            else        path.lineTo (x, y);
        }
        // Faint fill under the curve, then the curve itself.
        juce::Path area (path);
        area.lineTo (w, h);
        area.lineTo (0.0f, h);
        area.closeSubPath();
        g.setColour (palette.line.withAlpha (0.14f));
        g.fillPath (area);

        g.setColour (palette.line);
        g.strokePath (path, juce::PathStrokeType (1.5f));
    }

private:
    void timerCallback() override
    {
        std::array<float, SpectrumFifo::fftSize> block;
        if (! fifo.pull (block))
            return;

        std::fill (fftData.begin(), fftData.end(), 0.0f);
        std::copy (block.begin(), block.end(), fftData.begin());
        window.multiplyWithWindowingTable (fftData.data(), SpectrumFifo::fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());

        const float fs        = static_cast<float> (fifo.sampleRate.load());
        const float binsPerHz = static_cast<float> (SpectrumFifo::fftSize) / fs;
        const float maxBin    = static_cast<float> (SpectrumFifo::fftSize / 2);
        const float norm      = 4.0f / static_cast<float> (SpectrumFifo::fftSize);

        for (std::size_t p = 0; p < numPoints; ++p)
        {
            const float bin  = juce::jlimit (0.0f, maxBin - 1.0f, frequencyForPoint (p) * binsPerHz);
            const auto  i0   = static_cast<std::size_t> (bin);
            const float frac = bin - static_cast<float> (i0);
            const float mag  = fftData[i0] + frac * (fftData[i0 + 1] - fftData[i0]);

            const float db    = juce::Decibels::gainToDecibels (mag * norm, minDb);
            const float level = juce::jlimit (0.0f, 1.0f, 1.0f - db / minDb);

            levels[p] = level > levels[p] ? level : levels[p] * 0.85f + level * 0.15f;
        }
        repaint();
    }

    static float frequencyForPoint (std::size_t p)
    {
        return 20.0f * std::pow (1000.0f, static_cast<float> (p) / static_cast<float> (numPoints - 1));
    }

    static float xForFrequency (float f, float width)
    {
        return width * std::log (f / 20.0f) / std::log (1000.0f);
    }

    static constexpr std::size_t numPoints = 256;
    static constexpr float minDb = -90.0f;

    SpectrumFifo& fifo;
    Palette palette { juce::Colour (0xff101216), juce::Colours::white.withAlpha (0.08f),
                      juce::Colours::white.withAlpha (0.4f), juce::Colour (0xff4fd1c5) };
    juce::dsp::FFT fft { SpectrumFifo::fftOrder };
    juce::dsp::WindowingFunction<float> window { SpectrumFifo::fftSize,
        juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, SpectrumFifo::fftSize * 2> fftData {};
    std::array<float, numPoints> levels {};
};
