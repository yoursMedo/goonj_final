#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Velvet-noise diffuser: a sparse FIR filter.
//
// Its impulse response is a velvet-noise sequence: time is cut into cells of Td samples,
// and each cell holds exactly one pulse (random position, random sign) under a decaying
// envelope. Every other sample is zero, so convolving with it costs one multiply-add per
// pulse instead of one per sample.
class VelvetDiffuser
{
public:
    // ---- Tunable constants, all in one place ----
    static constexpr double lengthMs   = 25.0;     // sequence length
    static constexpr double density    = 2000.0;   // pulses per second
    static constexpr double endLevelDb = -24.0;    // envelope level at the end of the sequence
    static constexpr std::uint32_t seedL = 1;      // left and right must differ
    static constexpr std::uint32_t seedR = 2;
    static constexpr double bufferSizingRate = 192000.0;   // buffer is big enough up to this rate

    // Call from prepareToPlay, never from the audio thread: allocates and builds the sequence.
    // Call again whenever the sample rate changes, so length (ms) and density (pulses/s) stay fixed.
    void prepare (double sampleRate, std::uint32_t seed);

    // Clears the input history. No allocation, safe on the audio thread.
    void reset() noexcept;

    // Audio thread: one sample in, one sample out.
    float process (float x) noexcept;

    // For tests.
    int getLengthSamples() const noexcept { return lengthSamples; }
    int getGridSize() const noexcept      { return gridSize; }
    int getNumPulses() const noexcept     { return static_cast<int> (tapPositions.size()); }

private:
    void generateSequence (double sampleRate, std::uint32_t seed);

    std::vector<std::size_t> tapPositions;   // k_m: delay of pulse m, in samples
    std::vector<float> tapGains;             // sign_m * g_m, energy-normalised
    std::vector<float> buffer;               // circular input history, power-of-two size
    std::size_t mask = 0;                    // buffer.size() - 1, for cheap wrap-around
    std::size_t writeIndex = 0;
    int lengthSamples = 0;
    int gridSize = 1;                        // Td
};
