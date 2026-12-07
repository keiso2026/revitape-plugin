#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>

// =====================================================================
// ReviTape DSP - analog tape saturator, machine x tape x speed model.
//
// Signal flow (SPEC section 4):
//   Drive -> record EQ -> tape saturation (simplified hysteresis-style
//   stateful soft clip; HF component saturates earlier than LF)
//   -> reproduction EQ (head bump + HF loss)   [these stages run at
//   4x oversampling] -> wow/flutter modulated delay -> hiss -> out.
//   (Mix / Output / bypass crossfade live in the processor skeleton.)
//
// The combination tables below are the internal model of SPEC
// section 2. Machine indices: 0=Swiss, 1=Japanese, 2=American.
// Tape indices: 0=456 (+6), 1=GP9 (+9), 2=911 (+6).
// Speed indices: 0=7.5 ips, 1=15 ips, 2=30 ips.
// Parameter setters take TARGET values once per block; every audible
// scalar is smoothed inside the DSP, and a machine/tape/speed change
// starts a ~20 ms crossfade of the biquad coefficients so switching
// while playing does not click. No file IO, no allocation in process().
// =====================================================================
namespace keisoplug
{

class PluginDSP
{
public:
    void prepare (double newSampleRate, int maxBlockSize)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
            2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
        oversampling->initProcessing (static_cast<size_t> (juce::jmax (1, maxBlockSize)));
        latencySamples = static_cast<int> (std::lround (oversampling->getLatencyInSamples()));
        reset();
        snapToTargets();
    }

    void reset()
    {
        for (auto& ch : channels)
            ch = ChannelState {};
        wowWriteIndex = 0;
        for (auto& buf : wowBuffer)
            std::fill (buf.begin(), buf.end(), 0.0f);
        wowPhase = 0.0;
        flutterPhase = 0.0;
        rngState[0] = 22222u;
        rngState[1] = 55555u;
        transitionPos = transitionLength; // no transition in progress
    }

    // --- Parameter targets (called once per block by the processor) ---
    void setMachine (int index) { if (index != targetMachine) { targetMachine = juce::jlimit (0, 2, index); combinationDirty = true; } }
    void setTape    (int index) { if (index != targetTape)    { targetTape    = juce::jlimit (0, 2, index); combinationDirty = true; } }
    void setSpeed   (int index) { if (index != targetSpeed)   { targetSpeed   = juce::jlimit (0, 2, index); combinationDirty = true; } }
    void setDriveDb (float db)  { targetDriveGain = juce::Decibels::decibelsToGain (db); }
    void setBias    (float b)   { targetBias = juce::jlimit (-50.0f, 50.0f, b); }
    void setWowAmount (float pct)  { targetWow = juce::jlimit (0.0f, 100.0f, pct) / 100.0f; }
    void setNoiseAmount (float pct) { targetNoise = juce::jlimit (0.0f, 100.0f, pct) / 100.0f; }

    // Initialise every smoothed value at its target (prepare time).
    void snapToTargets()
    {
        smoothDrive = targetDriveGain;
        smoothBias = targetBias;
        smoothWow = targetWow;
        smoothNoise = targetNoise;
        rebuildCoefficients (sampleRate * 4.0, smoothBias);
        computeTargetCoefficients (smoothBias);
        for (int f = 0; f < 3; ++f)
        {
            currentCoeffs[(size_t) f] = targetCoeffs[(size_t) f];
            fromCoeffs[(size_t) f] = targetCoeffs[(size_t) f];
        }
        transitionPos = transitionLength;
        updateScalarTargets();
        smoothKnee = targetKnee;
        smoothAsym = targetAsym;
        smoothNoiseGain = targetNoiseGain;
        biasCoeffUsed = smoothBias;
        combinationDirty = false;
    }

    // Test hook: render the tape section at the base rate instead of
    // 4x oversampled, so the test harness can measure the aliasing
    // difference (SPEC section 11). Not used in normal operation.
    void setOversamplingEnabledForTest (bool enabled) { oversamplingEnabled = enabled; }

    int getLatencySamples() const { return oversamplingEnabled ? latencySamples : 0; }

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        if (numSamples <= 0)
            return;
        juce::dsp::AudioBlock<float> block (buffer);
        auto sub = block.getSubBlock (0, static_cast<size_t> (numSamples));
        if (oversamplingEnabled && oversampling != nullptr)
        {
            auto osBlock = oversampling->processSamplesUp (sub);
            processTapeSection (osBlock, sampleRate * 4.0);
            oversampling->processSamplesDown (sub);
        }
        else
        {
            processTapeSection (sub, sampleRate);
        }
        processWowAndHiss (buffer, numSamples);
    }

private:
    // -----------------------------------------------------------------
    // Combination tables (SPEC section 2)
    // -----------------------------------------------------------------
    struct Tables
    {
        // Head bump: peak frequency base by speed, gain by speed.
        static constexpr double bumpFreqBySpeed[3]  = { 105.0, 58.0, 30.0 };
        static constexpr double bumpGainBySpeed[3]  = { 3.2, 2.4, 0.9 };
        static constexpr double bumpFreqByMachine[3] = { 1.0, 0.90, 1.12 };
        static constexpr double bumpGainByMachine[3] = { 1.0, 0.55, 1.20 };
        // Record EQ high-shelf emphasis by speed / machine.
        static constexpr double recEmphBySpeed[3]   = { 5.0, 3.0, 1.2 };
        static constexpr double recEmphByMachine[3] = { 1.0, 0.75, 0.90 };
        // Net HF loss (after the record emphasis is undone) by speed.
        static constexpr double hfShelfFreqBySpeed[3] = { 5500.0, 8000.0, 11000.0 };
        static constexpr double netLossBySpeed[3]   = { 4.5, 2.2, 0.6 };
        static constexpr double netLossByMachine[3] = { 1.0, 0.65, 0.90 };
        // Saturation knee (linear amplitude) by tape: 456 +6, GP9 +9
        // (about 1.44x the level), 911 +6 slightly earlier.
        static constexpr double kneeByTape[3] = { 1.10, 1.58, 1.04 };
        // HF component knee factor by speed (HF saturates earlier).
        static constexpr double hfKneeBySpeed[3] = { 0.55, 0.75, 0.95 };
        static constexpr double hfKneeByTape[3]  = { 1.0, 1.0, 0.90 }; // 911 a little harder in HF
        // Electronics asymmetry (even-harmonic colour) by machine.
        static constexpr double asymByMachine[3] = { 0.020, 0.010, 0.038 };
        // Wow/flutter: stability by machine, depth/rate by speed.
        static constexpr double wowStabilityByMachine[3] = { 0.65, 0.80, 1.00 };
        static constexpr double wowDepthBySpeed[3] = { 1.35, 1.00, 0.60 };
        static constexpr double wowRateBySpeed[3]  = { 1.25, 1.00, 0.75 };
        // Hiss base level by tape / machine (Japanese repro slightly noisier).
        static constexpr double noiseByTape[3]    = { 1.0, 0.70, 0.90 };
        static constexpr double noiseByMachine[3] = { 0.90, 1.20, 1.00 };
    };

    // -----------------------------------------------------------------
    // RBJ biquad with coefficient interpolation support (DF2T)
    // -----------------------------------------------------------------
    struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct BiquadState { double s1 = 0, s2 = 0; };

    static Coeffs makePeak (double fs, double freq, double q, double gainDb)
    {
        const double a = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * juce::MathConstants<double>::pi * freq / fs;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cw = std::cos (w);
        const double b0 = 1 + alpha * a, b1 = -2 * cw, b2 = 1 - alpha * a;
        const double a0 = 1 + alpha / a, a1 = -2 * cw, a2 = 1 - alpha / a;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
    static Coeffs makeHighShelf (double fs, double freq, double gainDb)
    {
        const double a = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * juce::MathConstants<double>::pi * freq / fs;
        const double alpha = std::sin (w) / 2.0 * std::sqrt ((a + 1.0 / a) * (1.0 / 0.9 - 1.0) + 2.0); // shelf slope S ~ 0.9
        const double cw = std::cos (w);
        const double sq = 2.0 * std::sqrt (a) * alpha;
        const double b0 = a * ((a + 1) + (a - 1) * cw + sq);
        const double b1 = -2 * a * ((a - 1) + (a + 1) * cw);
        const double b2 = a * ((a + 1) + (a - 1) * cw - sq);
        const double a0 = (a + 1) - (a - 1) * cw + sq;
        const double a1 = 2 * ((a - 1) - (a + 1) * cw);
        const double a2 = (a + 1) - (a - 1) * cw - sq;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
    static float runBiquad (const Coeffs& c, BiquadState& s, float x)
    {
        const double y = c.b0 * x + s.s1;
        s.s1 = c.b1 * x - c.a1 * y + s.s2;
        s.s2 = c.b2 * x - c.a2 * y;
        if (std::abs (s.s1) < 1.0e-15) s.s1 = 0.0;
        if (std::abs (s.s2) < 1.0e-15) s.s2 = 0.0;
        return static_cast<float> (y);
    }

    void computeTargetCoefficients (float biasForCoeffs)
    {
        pendingBiasForCoeffs = biasForCoeffs;
        coeffsDirty = true;
    }

    void rebuildCoefficients (double fs, float bias)
    {
        const int m = targetMachine, s = targetSpeed;
        const double recGain = Tables::recEmphBySpeed[s] * Tables::recEmphByMachine[m];
        const double biasLoss = static_cast<double> (bias) / 50.0 * 3.0; // +bias: more HF loss, -bias: brighter
        const double reproGain = -(recGain + Tables::netLossBySpeed[s] * Tables::netLossByMachine[m] + biasLoss);
        targetCoeffs[0] = makeHighShelf (fs, 7000.0, recGain);
        targetCoeffs[1] = makePeak (fs, Tables::bumpFreqBySpeed[s] * Tables::bumpFreqByMachine[m], 0.8,
                                    Tables::bumpGainBySpeed[s] * Tables::bumpGainByMachine[m]);
        targetCoeffs[2] = makeHighShelf (fs, Tables::hfShelfFreqBySpeed[s], reproGain);
    }

    void updateScalarTargets()
    {
        const double biasNorm = static_cast<double> (smoothBias) / 50.0;
        const double kneeFactor = biasNorm < 0.0 ? 1.0 + biasNorm * 0.35   // under-bias: knee down to 0.65x, more THD
                                                 : 1.0 + biasNorm * 0.30;  // over-bias: smoother
        targetKnee = static_cast<float> (Tables::kneeByTape[targetTape] * kneeFactor);
        targetAsym = static_cast<float> (Tables::asymByMachine[targetMachine]);
        targetNoiseGain = smoothNoise * smoothNoise * 0.03f
                        * static_cast<float> (Tables::noiseByTape[targetTape] * Tables::noiseByMachine[targetMachine]);
    }

    struct ChannelState
    {
        BiquadState recShelf, bump, reproShelf;
        double lpState = 0.0;      // LF/HF split one-pole state
        double hysteresis = 0.0;   // simplified hysteresis memory
        double hissLp = 0.0;
    };

    static float tapeClip (float v, float knee, float asym, float asymComp)
    {
        // knee * tanh((v + asym) / knee) - compensation, so f(0) = 0
        // and the small-signal gain is ~1 (sech^2(asym/knee) ~ 1).
        return knee * std::tanh ((v + asym) / knee) - asymComp;
    }

    void processTapeSection (juce::dsp::AudioBlock<float>& block, double fs)
    {
        const int numCh = static_cast<int> (block.getNumChannels());
        const int numSamples = static_cast<int> (block.getNumSamples());
        if (coeffsDirty || fs != coeffFs)
        {
            // Start (or restart) a ~20 ms coefficient crossfade.
            for (int f = 0; f < 3; ++f) fromCoeffs[(size_t) f] = currentCoeffs[(size_t) f];
            rebuildCoefficients (fs, pendingBiasForCoeffs);
            coeffFs = fs;
            transitionPos = 0;
            transitionLength = juce::jmax (1, static_cast<int> (0.020 * fs));
            coeffsDirty = false;
            biasCoeffUsed = pendingBiasForCoeffs;
        }
        const double smoothCoeff = 1.0 - std::exp (-1.0 / (0.005 * fs)); // ~5 ms scalar smoothing
        const double lpCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 2500.0 / fs);
        const double hystCoeff = 1.0 - std::exp (-1.0 / (fs * 0.00005));  // ~0.05 ms memory
        const float hfKneeFactor = static_cast<float> (Tables::hfKneeBySpeed[targetSpeed] * Tables::hfKneeByTape[targetTape]);

        for (int n = 0; n < numSamples; ++n)
        {
            // Smooth scalars per sample.
            smoothDrive += static_cast<float> (smoothCoeff * (targetDriveGain - smoothDrive));
            smoothBias  += static_cast<float> (smoothCoeff * (targetBias - smoothBias));
            if (std::abs (smoothBias - biasCoeffUsed) > 0.5f && ! coeffsDirty)
                computeTargetCoefficients (smoothBias);
            updateScalarTargets();
            smoothKnee += static_cast<float> (smoothCoeff * (targetKnee - smoothKnee));
            smoothAsym += static_cast<float> (smoothCoeff * (targetAsym - smoothAsym));
            smoothNoiseGain += static_cast<float> (smoothCoeff * (targetNoiseGain - smoothNoiseGain));

            // Coefficient crossfade (~20 ms) for combination changes.
            if (transitionPos < transitionLength)
            {
                const double t = static_cast<double> (transitionPos) / static_cast<double> (transitionLength);
                for (int f = 0; f < 3; ++f)
                {
                    const auto& a = fromCoeffs[(size_t) f];
                    const auto& b = targetCoeffs[(size_t) f];
                    currentCoeffs[(size_t) f] = { a.b0 + (b.b0 - a.b0) * t, a.b1 + (b.b1 - a.b1) * t,
                                                  a.b2 + (b.b2 - a.b2) * t, a.a1 + (b.a1 - a.a1) * t,
                                                  a.a2 + (b.a2 - a.a2) * t };
                }
                ++transitionPos;
                if (transitionPos >= transitionLength)
                    currentCoeffs = targetCoeffs;
            }

            // Zero-compensation per path: each path's compensation is
            // its own knee * tanh(asym / its own knee), so f(0) = 0 on
            // BOTH paths (a shared compensation left a DC offset of
            // about 0.005 on silence - found by the Noise 0 test).
            const float asymComp = smoothKnee * std::tanh (smoothAsym / smoothKnee);
            const float kneeHf = smoothKnee * hfKneeFactor;
            const float asymCompHf = kneeHf * std::tanh (smoothAsym / kneeHf);
            for (int ch = 0; ch < numCh && ch < 2; ++ch)
            {
                auto& st = channels[(size_t) ch];
                float* data = block.getChannelPointer (static_cast<size_t> (ch));
                float x = data[n] * smoothDrive;
                x = runBiquad (currentCoeffs[0], st.recShelf, x);
                // Simplified hysteresis: short memory of the signal.
                st.hysteresis += hystCoeff * (static_cast<double> (x) - st.hysteresis);
                const float v = x + 0.10f * static_cast<float> (static_cast<double> (x) - st.hysteresis);
                // Split LF / HF; HF meets a lower knee (saturates earlier).
                st.lpState += lpCoeff * (static_cast<double> (v) - st.lpState);
                const float low = static_cast<float> (st.lpState);
                const float high = v - low;
                float y = tapeClip (low, smoothKnee, smoothAsym, asymComp)
                        + tapeClip (high, kneeHf, smoothAsym, asymCompHf);
                y = runBiquad (currentCoeffs[1], st.bump, y);
                y = runBiquad (currentCoeffs[2], st.reproShelf, y);
                data[n] = y;
            }
        }
        if (combinationDirty)
        {
            computeTargetCoefficients (smoothBias);
            combinationDirty = false;
        }
    }

    void processWowAndHiss (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        const double smoothCoeff = 1.0 - std::exp (-1.0 / (0.005 * sampleRate));
        const double baseDelay = sampleRate * 0.001; // 1 ms
        const double maxDepthMs = 0.30;
        const double depthSamples = maxDepthMs * 0.001 * sampleRate
                                  * Tables::wowDepthBySpeed[targetSpeed]
                                  * Tables::wowStabilityByMachine[targetMachine];
        const double wowRate = 0.6 * Tables::wowRateBySpeed[targetSpeed];
        const double hissCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 5000.0 / sampleRate);
        const int numCh = juce::jmin (2, buffer.getNumChannels());
        const int bufSize = static_cast<int> (wowBuffer[0].size());

        for (int n = 0; n < numSamples; ++n)
        {
            smoothWow += static_cast<float> (smoothCoeff * (targetWow - smoothWow));
            smoothNoise += static_cast<float> (smoothCoeff * (targetNoise - smoothNoise));
            // Note: smoothNoiseGain is updated in processTapeSection
            // (it follows the tape/machine tables); it is only read here.
            wowPhase += 2.0 * juce::MathConstants<double>::pi * wowRate / sampleRate;
            flutterPhase += 2.0 * juce::MathConstants<double>::pi * 5.5 / sampleRate;
            if (wowPhase > 2.0 * juce::MathConstants<double>::pi) wowPhase -= 2.0 * juce::MathConstants<double>::pi;
            if (flutterPhase > 2.0 * juce::MathConstants<double>::pi) flutterPhase -= 2.0 * juce::MathConstants<double>::pi;
            const double mod = 0.7 * std::sin (wowPhase) + 0.3 * std::sin (flutterPhase);
            const double delay = baseDelay + depthSamples * std::pow (static_cast<double> (smoothWow), 1.5) * mod;
            const bool wowActive = smoothWow > 0.0001f;

            for (int ch = 0; ch < numCh; ++ch)
            {
                float* data = buffer.getWritePointer (ch);
                float x = data[n];
                // Always write the delay line so re-engaging is clean.
                wowBuffer[(size_t) ch][(size_t) wowWriteIndex] = x;
                float y = x;
                if (wowActive)
                {
                    double readPos = static_cast<double> (wowWriteIndex) - delay;
                    while (readPos < 0.0) readPos += bufSize;
                    const int i0 = static_cast<int> (readPos);
                    const double frac = readPos - i0;
                    const float s0 = wowBuffer[(size_t) ch][(size_t) (i0 % bufSize)];
                    const float s1 = wowBuffer[(size_t) ch][(size_t) ((i0 + 1) % bufSize)];
                    y = static_cast<float> (s0 + (s1 - s0) * frac);
                }
                if (smoothNoiseGain > 0.0f)
                {
                    // xorshift white noise, gently low-passed (hiss band).
                    auto& rng = rngState[(size_t) ch];
                    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                    const double white = static_cast<double> (static_cast<int> (rng)) / 2147483648.0;
                    auto& st = channels[(size_t) ch];
                    st.hissLp += hissCoeff * (white - st.hissLp);
                    const double hiss = (white * 0.35 + st.hissLp * 0.65) * 0.6;
                    y += static_cast<float> (hiss * smoothNoiseGain);
                }
                data[n] = y;
            }
            wowWriteIndex = (wowWriteIndex + 1) % bufSize;
        }
    }

    // --- State ---
    double sampleRate = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int latencySamples = 0;
    bool oversamplingEnabled = true;

    int targetMachine = 0, targetTape = 0, targetSpeed = 1;
    float targetDriveGain = 1.0f, targetBias = 0.0f, targetWow = 0.0f, targetNoise = 0.0f;
    float smoothDrive = 1.0f, smoothBias = 0.0f, smoothWow = 0.0f, smoothNoise = 0.0f;
    float targetKnee = 1.10f, smoothKnee = 1.10f;
    float targetAsym = 0.020f, smoothAsym = 0.020f;
    float targetNoiseGain = 0.0f, smoothNoiseGain = 0.0f;

    std::array<Coeffs, 3> currentCoeffs, fromCoeffs, targetCoeffs;
    double coeffFs = 0.0;
    float pendingBiasForCoeffs = 0.0f, biasCoeffUsed = 0.0f;
    bool coeffsDirty = true, combinationDirty = false;
    int transitionPos = 0, transitionLength = 1;

    std::array<ChannelState, 2> channels;
    std::array<std::array<float, 4096>, 2> wowBuffer {};
    int wowWriteIndex = 0;
    double wowPhase = 0.0, flutterPhase = 0.0;
    std::array<unsigned int, 2> rngState { 22222u, 55555u };
};

} // namespace keisoplug
