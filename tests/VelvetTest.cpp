// Offline checks for the velvet diffuser. Not part of the plugin's audio path.
// Build target: VelvetTest. Run it from a folder you can write the two WAV files into.

#include "FDN.h"
#include "VelvetDiffuser.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace
{
    bool writeWav24 (const std::string& path, const std::vector<float>& left,
                     const std::vector<float>& right, std::uint32_t sampleRate)
    {
        std::ofstream out (path, std::ios::binary);
        if (! out)
            return false;

        const std::uint32_t numFrames = static_cast<std::uint32_t> (left.size());
        const std::uint32_t dataBytes = numFrames * 2u * 3u;
        auto u32 = [&] (std::uint32_t v) { for (int b = 0; b < 4; ++b) out.put (static_cast<char> ((v >> (8 * b)) & 0xff)); };
        auto u16 = [&] (std::uint16_t v) { out.put (static_cast<char> (v & 0xff)); out.put (static_cast<char> (v >> 8)); };

        out.write ("RIFF", 4); u32 (36 + dataBytes); out.write ("WAVE", 4);
        out.write ("fmt ", 4); u32 (16);
        u16 (1);                        // PCM
        u16 (2);                        // stereo
        u32 (sampleRate);
        u32 (sampleRate * 2u * 3u);     // bytes per second
        u16 (6);                        // bytes per frame
        u16 (24);                       // bits per sample
        out.write ("data", 4); u32 (dataBytes);

        for (std::uint32_t n = 0; n < numFrames; ++n)
        {
            for (float x : { left[n], right[n] })
            {
                const double clipped = std::fmax (-1.0, std::fmin (1.0, static_cast<double> (x)));
                const auto v = static_cast<std::int32_t> (std::lround (clipped * 8388607.0));
                for (int b = 0; b < 3; ++b)
                    out.put (static_cast<char> ((static_cast<std::uint32_t> (v) >> (8 * b)) & 0xff));
            }
        }
        return static_cast<bool> (out);
    }

    std::vector<float> impulseResponse (VelvetDiffuser& d, std::size_t length)
    {
        d.reset();
        std::vector<float> h (length);
        for (std::size_t n = 0; n < length; ++n)
            h[n] = d.process (n == 0 ? 1.0f : 0.0f);
        return h;
    }

    // Largest |normalised cross-correlation| over all lags, and the lag where it occurs.
    void peakCrossCorrelation (const std::vector<float>& a, const std::vector<float>& b,
                               double& peak, long& peakLag)
    {
        double ea = 0, eb = 0;
        for (float v : a) ea += double (v) * v;
        for (float v : b) eb += double (v) * v;

        const long n = static_cast<long> (a.size());
        peak = 0; peakLag = 0;
        for (long lag = -n + 1; lag < n; ++lag)
        {
            double sum = 0;
            for (long i = 0; i < n; ++i)
            {
                const long j = i + lag;
                if (j >= 0 && j < n)
                    sum += double (a[static_cast<std::size_t> (i)]) * b[static_cast<std::size_t> (j)];
            }
            const double c = std::fabs (sum) / std::sqrt (ea * eb);
            if (c > peak) { peak = c; peakLag = lag; }
        }
    }

    double rmsDb (const std::vector<float>& l, const std::vector<float>& r)
    {
        double sum = 0;
        for (std::size_t n = 0; n < l.size(); ++n)
            sum += double (l[n]) * l[n] + double (r[n]) * r[n];
        return 10.0 * std::log10 (sum / double (2 * l.size()));
    }

    void renderReverb (int diffuserType, double fs, double seconds,
                       std::vector<float>& left, std::vector<float>& right)
    {
        FDN fdn;
        fdn.setDiffuserType (diffuserType);   // before prepare: start on this diffuser, no fade
        fdn.prepare (fs);                     // plugin defaults: Size 1, Predelay 20 ms, Decay 2 s,
                                              // Brightness 50, Diffusion 0.4
        const auto n = static_cast<std::size_t> (fs * seconds);
        left.assign (n, 0.0f);
        right.assign (n, 0.0f);
        for (std::size_t i = 0; i < n; ++i)
        {
            const float x = (i == 0) ? 1.0f : 0.0f;
            fdn.process (x, x, left[i], right[i]);
        }
    }

    bool allOk = true;
    void check (bool ok, const char* what)
    {
        std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
        allOk = allOk && ok;
    }
}

int main()
{
    std::printf ("Velvet diffuser: %.1f ms, %.0f pulses/s, envelope to %.0f dB, seeds L=%u R=%u\n\n",
                 VelvetDiffuser::lengthMs, VelvetDiffuser::density, VelvetDiffuser::endLevelDb,
                 VelvetDiffuser::seedL, VelvetDiffuser::seedR);

    // 1. Sequence size and impulse-response checks at each sample rate.
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        VelvetDiffuser dl, dr;
        dl.prepare (fs, VelvetDiffuser::seedL);
        dr.prepare (fs, VelvetDiffuser::seedR);

        std::printf ("fs = %.0f Hz: lengthSamples = %d, Td = %d, numPulses = %d\n",
                     fs, dl.getLengthSamples(), dl.getGridSize(), dl.getNumPulses());

        const auto len = static_cast<std::size_t> (dl.getLengthSamples());
        for (VelvetDiffuser* d : { &dl, &dr })
        {
            const char* side = (d == &dl) ? "L" : "R";
            const auto h = impulseResponse (*d, 2 * len);   // run twice as long as the sequence

            long lastNonZero = -1; int count = 0; double energy = 0;
            for (std::size_t n = 0; n < h.size(); ++n)
                if (h[n] != 0.0f) { lastNonZero = long (n); ++count; energy += double (h[n]) * h[n]; }

            std::printf ("  %s: first sample %+.4f, last pulse at %ld, %d non-zero, energy %.5f\n",
                         side, double (h[0]), lastNonZero, count, energy);
            check (h[0] > 0.0f, "onset is a positive pulse at sample 0");
            check (lastNonZero < long (len), "response ends inside lengthSamples (all zero after)");
            check (count == d->getNumPulses(), "non-zero count equals numPulses");
            check (std::fabs (energy - 1.0) < 0.01, "total energy within 1% of 1.0");
        }

        // Same sequence twice from the same seed (deterministic on every load).
        VelvetDiffuser again; again.prepare (fs, VelvetDiffuser::seedL);
        check (impulseResponse (again, 2 * len) == impulseResponse (dl, 2 * len),
               "same seed gives an identical sequence");
        std::printf ("\n");
    }

    // 2. L/R decorrelation at 48 kHz.
    {
        VelvetDiffuser dl, dr;
        dl.prepare (48000.0, VelvetDiffuser::seedL);
        dr.prepare (48000.0, VelvetDiffuser::seedR);
        const auto len = static_cast<std::size_t> (dl.getLengthSamples());
        auto hl = impulseResponse (dl, len);
        auto hr = impulseResponse (dr, len);

        double peak; long lag;
        peakCrossCorrelation (hl, hr, peak, lag);
        std::printf ("L/R peak normalised cross-correlation: %.3f at lag %ld\n", peak, lag);

        hl[0] = 0.0f; hr[0] = 0.0f;   // drop the forced, shared first pulse
        peakCrossCorrelation (hl, hr, peak, lag);
        std::printf ("  ...without the forced first pulse:    %.3f at lag %ld\n\n", peak, lag);
    }

    // 3. Full reverb impulse responses, Allpass vs Velvet, wet output only.
    {
        const double fs = 48000.0, seconds = 4.0;
        std::vector<float> apL, apR, vL, vR;
        renderReverb (0, fs, seconds, apL, apR);
        renderReverb (1, fs, seconds, vL, vR);

        const double apDb = rmsDb (apL, apR), vDb = rmsDb (vL, vR);
        std::printf ("Full reverb IR (48 kHz, 4 s, default settings, wet only):\n");
        std::printf ("  Allpass RMS %.2f dB | Velvet RMS %.2f dB | difference %.2f dB\n",
                     apDb, vDb, vDb - apDb);
        check (std::fabs (vDb - apDb) < 2.0, "levels within 2 dB");

        const bool w1 = writeWav24 ("reverb_ir_allpass.wav", apL, apR, 48000);
        const bool w2 = writeWav24 ("reverb_ir_velvet.wav",  vL,  vR,  48000);
        check (w1 && w2, "wrote reverb_ir_allpass.wav and reverb_ir_velvet.wav (24-bit)");
        std::printf ("\n");
    }

    // 4. Switching diffuser while audio plays: compare the worst click during the
    //    20 ms crossfade with steady playback, using a 220 Hz tone.
    {
        const double fs = 48000.0;
        FDN fdn; fdn.setDiffuserType (1); fdn.prepare (fs);
        const auto n = static_cast<std::size_t> (fs * 3.0);
        std::vector<float> y (n);
        for (std::size_t i = 0; i < n; ++i)
        {
            if (i == static_cast<std::size_t> (fs * 2.0)) fdn.setDiffuserType (0);
            const float x = 0.3f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 220.0 * double (i) / fs));
            float l, r; fdn.process (x, x, l, r); y[i] = l;
        }
        auto spike = [&] (std::size_t a, std::size_t b) {
            double m = 0;
            for (std::size_t i = a + 2; i < b; ++i)
                m = std::fmax (m, std::fabs (double (y[i]) - 2.0 * y[i - 1] + y[i - 2]));
            return m;
        };
        const double steady = spike (std::size_t (fs * 1.5), std::size_t (fs * 2.0));
        const double during = spike (std::size_t (fs * 2.0), std::size_t (fs * 2.1));
        std::printf ("Switch Velvet -> Allpass mid-tone: worst click %.2fx steady playback\n", during / steady);
        check (during < 3.0 * steady, "no click when switching (under 3x steady)");
    }

    std::printf ("\n%s\n", allOk ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return allOk ? 0 : 1;
}
