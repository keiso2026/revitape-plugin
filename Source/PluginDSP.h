#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <vector>

// =====================================================================
// ReviTape DSP - analog tape saturator, machine x tape x speed model.
//
// Signal flow (SPEC sections 4, 5.3g):
//   in -> NR encode (if NR on) -> [4x oversampled: record EQ ->
//   tape saturation (Cal offset applied to its drive) -> repro EQ
//   (EQ Std offsets, Format bump factor)] -> wow/flutter -> hiss
//   (Format noise factor) -> Format crosstalk -> print-through add
//   -> azimuth -> NR decode (if NR on) -> out.
//   (Auto Level compensation / Mix / Output / bypass crossfade live
//   in the processor skeleton, after this stage.)
//
// The combination tables below are the internal model of SPEC
// sections 2 and 5.3. Machine indices (STATE COMPATIBLE with
// v1.0.0 - 0/1/2 keep their meaning):
//   0=Swiss MTR, 1=Japanese MTR, 2=American Master,
//   3=American Tube, 4=Swiss Tube, 5=American MTR, 6=Swiss Modern.
// Tape indices (0/1/2 unchanged): 0=456 (+6), 1=GP9 (+9), 2=911 (+6),
//   3=206 (+3), 4=111 (+0).
// Speed indices: 0=7.5 ips, 1=15 ips, 2=30 ips.
// Format indices: 0=Multi, 1=Half, 2=Quarter.
// NR indices: 0=Off, 1=NR A, 2=NR SR, 3=NR Wide.
// Cal indices: 0=+3, 1=+6, 2=+9. EQ Std indices: 0=NAB, 1=IEC.
// Parameter setters take TARGET values once per block; every audible
// scalar is smoothed inside the DSP, and a combination change starts
// a ~20 ms crossfade of the biquad coefficients so switching while
// playing does not click. No file IO, no allocation in process().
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
        // Print-through delay line: fixed ~0.9 s ghost delay.
        printDelaySamples = juce::jmax (1, static_cast<int> (std::lround (0.9 * sampleRate)));
        const int printSize = printDelaySamples + 8192;
        for (auto& buf : printBuffer)
            buf.assign ((size_t) printSize, 0.0f);
        // Tape tap buffer (SPEC 5.4b): post-tape-stage signal copy.
        for (auto& buf : tapBuffer)
            buf.assign ((size_t) juce::jmax (1, maxBlockSize), 0.0f);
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
        modLpState = 0.0;
        modEnvState = 0.0;
        rngState[0] = 22222u;
        rngState[1] = 55555u;
        transitionPos = transitionLength; // no transition in progress
        resetPostStates();
    }

    // --- Parameter targets (called once per block by the processor) ---
    void setMachine (int index) { if (index != targetMachine) { targetMachine = juce::jlimit (0, 6, index); combinationDirty = true; } }
    void setTape    (int index) { if (index != targetTape)    { targetTape    = juce::jlimit (0, 4, index); combinationDirty = true; } }
    void setSpeed   (int index) { if (index != targetSpeed)   { targetSpeed   = juce::jlimit (0, 2, index); combinationDirty = true; } }
    void setDriveDb (float db)  { targetDriveGain = juce::Decibels::decibelsToGain (db); }
    void setBias    (float b)   { targetBias = juce::jlimit (-50.0f, 50.0f, b); }
    void setWowAmount (float pct)  { targetWow = juce::jlimit (0.0f, 100.0f, pct) / 100.0f; }
    void setNoiseAmount (float pct) { targetNoise = juce::jlimit (0.0f, 100.0f, pct) / 100.0f; }
    // v1.2.0 axes (SPEC 5.3).
    void setFormat (int index) { if (index != targetFormat) { targetFormat = juce::jlimit (0, 2, index); combinationDirty = true; } }
    void setNR (int index)
    {
        const int v = juce::jlimit (0, 3, index);
        if (v != targetNR) { targetNR = v; nrResetPending = true; }
    }
    void setCal (int index) { targetCal = juce::jlimit (0, 2, index); }
    void setEqStd (int index) { if (index != targetEqStd) { targetEqStd = juce::jlimit (0, 1, index); combinationDirty = true; } }
    void setPrintThru (float pct) { targetPrint = juce::jlimit (0.0f, 100.0f, pct) / 100.0f; }
    void setAzimuth (float a) { targetAzimuth = juce::jlimit (-50.0f, 50.0f, a); }
    // v1.2.0 (SPEC 5.5): Head (0=Repro, 1=Sync) and Mod Noise.
    void setHead (int index) { if (index != targetHead) { targetHead = juce::jlimit (0, 1, index); combinationDirty = true; } }
    void setModNoise (float pct) { targetModNoise = juce::jlimit (0.0f, 100.0f, pct) / 100.0f; }

    // Initialise every smoothed value at its target (prepare time).
    void snapToTargets()
    {
        smoothDrive = targetDriveGain;
        smoothBias = targetBias;
        smoothWow = targetWow;
        smoothNoise = targetNoise;
        smoothPrint = targetPrint;
        smoothAzimuth = targetAzimuth;
        smoothModNoise = targetModNoise;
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
        smoothCalGain = targetCalGain;
        biasCoeffUsed = smoothBias;
        combinationDirty = false;
    }

    // --- Tape Level meter tap (SPEC 5.4a): the peak of the signal
    // hitting the saturation stage (post Drive / record EQ / Cal,
    // pre saturation), accumulated since the last call. One abs +
    // compare per oversampled sample on values already computed -
    // bookkeeping only, no extra audio processing. ---
    float consumeTapePeak()
    {
        const float p = tapePeakRaw;
        tapePeakRaw = 0.0f;
        return p;
    }

    // --- Deck crosstalk (SPEC 5.4b): the processor hands over the
    // neighbour tracks' previous-block stereo signals (post tape
    // stage, from the shared registry) plus one gain per source
    // (order: -2, -1, +1, +2). They are low-passed (~6 kHz) and
    // summed into the wet path in the post chain, before NR decode,
    // alongside the Format L/R crosstalk. Passing gains of 0 (or a
    // null call) disables the bleed completely. ---
    void setDeckBleed (const float* const* srcL, const float* const* srcR, const float* gains, int numSamplesIn)
    {
        for (int i = 0; i < 4; ++i)
        {
            bleedSrcL[i] = srcL != nullptr ? srcL[i] : nullptr;
            bleedSrcR[i] = srcR != nullptr ? srcR[i] : nullptr;
            bleedGain[i] = gains != nullptr ? gains[i] : 0.0f;
        }
        bleedNumSamples = numSamplesIn;
    }
    // The post-tape-stage signal of the last processed block (the
    // send source for the deck registry), and its length.
    const float* getTapeTapChannel (int ch) const { return tapBuffer[(size_t) juce::jlimit (0, 1, ch)].data(); }
    int getTapeTapNumSamples() const { return tapNumSamples; }

    // Test hook: render the tape section at the base rate instead of
    // 4x oversampled, so the test harness can measure the aliasing
    // difference (SPEC section 11). Not used in normal operation.
    void setOversamplingEnabledForTest (bool enabled) { oversamplingEnabled = enabled; }

    int getLatencySamples() const { return oversamplingEnabled ? latencySamples : 0; }

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        if (numSamples <= 0)
            return;
        if (nrResetPending) { resetNRStates(); nrResetPending = false; }
        // NR encode runs at the base rate, BEFORE the tape stage, so
        // tape saturation and hiss sit between encode and decode
        // exactly as on a real chain (SPEC 5.3e).
        if (targetNR != 0)
            for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
            {
                float* data = buffer.getWritePointer (ch);
                for (int n = 0; n < numSamples; ++n)
                    data[n] = nrEncode (data[n], ch);
            }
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
        processPostChain (buffer, numSamples);
        if (targetNR != 0)
            for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
            {
                float* data = buffer.getWritePointer (ch);
                for (int n = 0; n < numSamples; ++n)
                    data[n] = nrDecode (data[n], ch);
            }
    }

private:
    // -----------------------------------------------------------------
    // Combination tables (SPEC sections 2 and 5.3)
    // -----------------------------------------------------------------
    struct Tables
    {
        // Head bump: peak frequency base by speed, gain by speed.
        static constexpr double bumpFreqBySpeed[3]  = { 105.0, 58.0, 30.0 };
        static constexpr double bumpGainBySpeed[3]  = { 3.2, 2.4, 0.9 };
        static constexpr double bumpFreqByMachine[7] = { 1.0, 0.90, 1.12, 1.05, 1.00, 1.10, 1.00 };
        static constexpr double bumpGainByMachine[7] = { 1.0, 0.55, 1.20, 1.25, 1.15, 1.25, 0.85 };
        // Record EQ high-shelf emphasis by speed / machine.
        static constexpr double recEmphBySpeed[3]   = { 5.0, 3.0, 1.2 };
        static constexpr double recEmphByMachine[7] = { 1.0, 0.75, 0.90, 0.85, 0.90, 0.90, 0.95 };
        // Net HF loss (after the record emphasis is undone) by speed.
        static constexpr double hfShelfFreqBySpeed[3] = { 5500.0, 8000.0, 11000.0 };
        static constexpr double netLossBySpeed[3]   = { 4.5, 2.2, 0.6 };
        static constexpr double netLossByMachine[7] = { 1.0, 0.65, 0.90, 1.60, 1.35, 1.05, 0.55 };
        // Saturation knee (linear amplitude) by tape. Operating
        // levels: 456 +6 (reference 1.10), GP9 +9 (about 1.44x),
        // 911 +6 slightly earlier, 206 +3 (3 dB earlier than +6),
        // 111 +0 (6 dB earlier than +6 - saturates earliest).
        static constexpr double kneeByTape[5] = { 1.10, 1.58, 1.04, 0.78, 0.55 };
        // HF component knee factor by speed (HF saturates earlier).
        static constexpr double hfKneeBySpeed[3] = { 0.55, 0.75, 0.95 };
        static constexpr double hfKneeByTape[5]  = { 1.0, 1.0, 0.90, 0.92, 0.75 }; // 111 much harder in HF
        // Electronics asymmetry (even-harmonic colour) by machine:
        // tube rows highest, Swiss Modern lowest.
        static constexpr double asymByMachine[7] = { 0.020, 0.010, 0.038, 0.070, 0.055, 0.034, 0.006 };
        // Wow/flutter: stability by machine, depth/rate by speed.
        static constexpr double wowStabilityByMachine[7] = { 0.65, 0.80, 1.00, 1.60, 1.35, 1.15, 0.45 };
        static constexpr double wowDepthBySpeed[3] = { 1.35, 1.00, 0.60 };
        static constexpr double wowRateBySpeed[3]  = { 1.25, 1.00, 0.75 };
        // Hiss base level by tape / machine (Japanese repro slightly
        // noisier; tube rows noisiest, Swiss Modern quietest).
        static constexpr double noiseByTape[5]    = { 1.0, 0.70, 0.90, 1.15, 1.45 };
        static constexpr double noiseByMachine[7] = { 0.90, 1.20, 1.00, 1.50, 1.30, 1.10, 0.75 };
        // Format (SPEC 5.3d): track width affects ONLY hiss level,
        // head-bump gain and L/R crosstalk - never the knee.
        // Indices: 0=Multi, 1=Half, 2=Quarter.
        static constexpr double formatNoiseFactor[3] = { 1.6, 0.55, 1.25 };
        static constexpr double formatBumpFactor[3]  = { 1.15, 1.0, 0.9 };
        static constexpr double formatCrosstalk[3]   = { 0.00251, 0.000316, 0.001 }; // -52 / -70 / -60 dB
        // Cal (SPEC 5.3f): selector dB values and each tape's
        // standard operating level; offset = Cal - standard.
        static constexpr double calDbByIndex[3] = { 3.0, 6.0, 9.0 };
        static constexpr double tapeStdDb[5] = { 6.0, 9.0, 6.0, 3.0, 0.0 };
        // EQ Std (SPEC 5.3f): NAB offsets relative to IEC, applied
        // to the repro high shelf (and a smaller bump offset).
        // Largest at 7.5 / 15 ips, minimal at 30 ips.
        static constexpr double nabShelfOffsetBySpeed[3] = { 1.8, 1.2, 0.3 };
        static constexpr double nabBumpOffsetBySpeed[3]  = { 0.6, 0.4, 0.1 };
        // Sync head (SPEC 5.5a): extra HF loss (shelf dB, by speed)
        // when playing back from the record head; bump gain and
        // frequency factors are applied in rebuildCoefficients.
        static constexpr double syncLossBySpeed[3] = { 7.0, 5.0, 3.0 };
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
        // EQ Std: NAB adds its documented offsets on top of the IEC
        // base (IEC is index 1 and is the neutral default).
        const double eqShelfOffset = targetEqStd == 0 ? Tables::nabShelfOffsetBySpeed[s] : 0.0;
        const double eqBumpOffset = targetEqStd == 0 ? Tables::nabBumpOffsetBySpeed[s] : 0.0;
        // Sync head (SPEC 5.5a): duller playback from the record
        // head - more HF loss, a weaker and higher bump.
        const double syncLoss = targetHead == 1 ? Tables::syncLossBySpeed[s] : 0.0;
        const double bumpFreqFactor = targetHead == 1 ? 1.4 : 1.0;
        const double bumpGainFactor = targetHead == 1 ? 0.8 : 1.0;
        const double reproGain = -(recGain + Tables::netLossBySpeed[s] * Tables::netLossByMachine[m] + biasLoss) + eqShelfOffset - syncLoss;
        targetCoeffs[0] = makeHighShelf (fs, 7000.0, recGain);
        targetCoeffs[1] = makePeak (fs, Tables::bumpFreqBySpeed[s] * Tables::bumpFreqByMachine[m] * bumpFreqFactor, 0.8,
                                    (Tables::bumpGainBySpeed[s] * Tables::bumpGainByMachine[m]
                                        * Tables::formatBumpFactor[targetFormat] + eqBumpOffset) * bumpGainFactor);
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
                        * static_cast<float> (Tables::noiseByTape[targetTape] * Tables::noiseByMachine[targetMachine]
                                              * Tables::formatNoiseFactor[targetFormat]);
        // Cal: offset of the selected Cal against the tape's standard
        // level, applied as extra drive into the saturation stage
        // only (SPEC 5.3f) - not an overall gain.
        targetCalGain = static_cast<float> (juce::Decibels::decibelsToGain (
            Tables::calDbByIndex[targetCal] - Tables::tapeStdDb[targetTape]));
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
            smoothCalGain += static_cast<float> (smoothCoeff * (targetCalGain - smoothCalGain));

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
                // Cal offset: extra drive into the saturation stage
                // only, after the record EQ (SPEC 5.3f).
                x *= smoothCalGain;
                // Tape Level meter tap (SPEC 5.4a): peak of the
                // signal about to hit saturation.
                const float ax = std::abs (x);
                if (ax > tapePeakRaw) tapePeakRaw = ax;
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
        // Mod Noise (SPEC 5.5b): ~200 Hz low-passed envelope of the
        // post-saturation signal lifts the hiss gain.
        const double modLpCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 200.0 / sampleRate);
        const double modEnvCoeff = 1.0 - std::exp (-1.0 / (0.050 * sampleRate));
        const int numCh = juce::jmin (2, buffer.getNumChannels());
        const int bufSize = static_cast<int> (wowBuffer[0].size());

        for (int n = 0; n < numSamples; ++n)
        {
            smoothWow += static_cast<float> (smoothCoeff * (targetWow - smoothWow));
            smoothNoise += static_cast<float> (smoothCoeff * (targetNoise - smoothNoise));
            smoothModNoise += static_cast<float> (smoothCoeff * (targetModNoise - smoothModNoise));
            // Hiss lift from the envelope state (updated at the end
            // of each sample): up to x2 (+6 dB) at Mod Noise 100 %
            // under a loud low-frequency signal.
            const double modMult = 1.0 + static_cast<double> (smoothModNoise) * juce::jmin (1.0, modEnvState * 2.0);
            double inAvg = 0.0;
            // Note: smoothNoiseGain is updated in processTapeSection
            // (it follows the tape/machine/format tables); it is only
            // read here.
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
                inAvg += static_cast<double> (x) / juce::jmax (1, numCh);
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
                    y += static_cast<float> (hiss * smoothNoiseGain * modMult);
                }
                data[n] = y;
            }
            // Update the modulation envelope from this sample's
            // post-saturation signal (used from the next sample on).
            modLpState += modLpCoeff * (inAvg - modLpState);
            modEnvState += modEnvCoeff * (std::abs (modLpState) - modEnvState);
            wowWriteIndex = (wowWriteIndex + 1) % bufSize;
        }
    }

    // -----------------------------------------------------------------
    // Post chain (SPEC 5.3g): Format crosstalk -> print-through add
    // -> azimuth. All at the base rate, on the wet path. Print-Thru
    // and Azimuth are fully bypassed (bit-transparent) at 0.
    // -----------------------------------------------------------------
    struct PostState
    {
        double ctLp = 0.0;     // crosstalk low-pass state (this channel as source)
        double printLp = 0.0;  // ghost low-pass state
        double azLp = 0.0;     // azimuth shelf low-pass state
    };

    void resetPostStates()
    {
        for (auto& st : postStates) st = PostState {};
        for (auto& buf : printBuffer) std::fill (buf.begin(), buf.end(), 0.0f);
        printWriteIndex = 0;
        for (auto& buf : azBuffer) std::fill (buf.begin(), buf.end(), 0.0f);
        azWriteIndex = 0;
        for (auto& lp : bleedLp) for (auto& v : lp) v = 0.0;
        tapNumSamples = 0;
        tapePeakRaw = 0.0f;
        resetNRStates();
    }

    void processPostChain (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        const int numCh = juce::jmin (2, buffer.getNumChannels());
        const double smoothCoeff = 1.0 - std::exp (-1.0 / (0.005 * sampleRate));
        const double ctCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 3000.0 / sampleRate);
        const double printLpCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 2500.0 / sampleRate);
        const double azLpCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 4000.0 / sampleRate);
        const double ctGain = Tables::formatCrosstalk[targetFormat];
        const int printSize = static_cast<int> (printBuffer[0].size());
        // Print gain curve: about -70 dB at low settings rising to
        // about -45 dB at 100 % (SPEC 5.3f).
        constexpr double printMaxGain = 0.005623; // -45 dB
        const double bleedLpCoeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 6000.0 / sampleRate);
        const bool bleedActive = (bleedGain[0] > 0.0f || bleedGain[1] > 0.0f || bleedGain[2] > 0.0f || bleedGain[3] > 0.0f)
                              && bleedNumSamples > 0;
        tapNumSamples = 0;

        for (int n = 0; n < numSamples; ++n)
        {
            smoothPrint += static_cast<float> (smoothCoeff * (targetPrint - smoothPrint));
            smoothAzimuth += static_cast<float> (smoothCoeff * (targetAzimuth - smoothAzimuth));
            float in[2] = { 0.0f, 0.0f };
            for (int ch = 0; ch < numCh; ++ch)
                in[ch] = buffer.getWritePointer (ch)[n];
            // Tape tap (SPEC 5.4b): the post-tape-stage signal, taken
            // BEFORE crosstalk / bleed / print / azimuth are added,
            // so a neighbour's bleed never re-enters the registry.
            if (n < (int) tapBuffer[0].size())
            {
                for (int ch = 0; ch < numCh; ++ch)
                    tapBuffer[(size_t) ch][(size_t) n] = in[ch];
                tapNumSamples = n + 1;
            }
            // Crosstalk: low-passed bleed from the other channel.
            float out[2] = { in[0], in[1] };
            if (numCh == 2 && ctGain > 0.0)
            {
                for (int ch = 0; ch < 2; ++ch)
                    postStates[(size_t) ch].ctLp += ctCoeff * (static_cast<double> (in[ch]) - postStates[(size_t) ch].ctLp);
                out[0] = in[0] + static_cast<float> (ctGain * postStates[1].ctLp);
                out[1] = in[1] + static_cast<float> (ctGain * postStates[0].ctLp);
            }
            // Deck crosstalk (SPEC 5.4b): neighbour tracks' signals,
            // low-passed at ~6 kHz, summed alongside the Format L/R
            // crosstalk (still before NR decode).
            if (bleedActive)
            {
                const int bn = juce::jmin (n, bleedNumSamples - 1);
                for (int s = 0; s < 4; ++s)
                {
                    if (bleedGain[s] <= 0.0f) continue;
                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        const float* src = ch == 0 ? bleedSrcL[s] : bleedSrcR[s];
                        if (src == nullptr) continue;
                        double& lp = bleedLp[s][ch];
                        lp += bleedLpCoeff * (static_cast<double> (src[bn]) - lp);
                        out[ch] += static_cast<float> (bleedGain[s] * lp);
                    }
                }
            }
            // Print-through: post-print ghost only (~0.9 s later,
            // low-passed). The delay line is fed with the current
            // (pre-ghost) wet signal, so there is no feedback.
            if (smoothPrint > 0.00001f && printSize > 0)
            {
                const double pg = printMaxGain * std::pow (static_cast<double> (smoothPrint), 1.5);
                int readIdx = printWriteIndex - printDelaySamples;
                while (readIdx < 0) readIdx += printSize;
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const double delayed = printBuffer[(size_t) ch][(size_t) readIdx];
                    auto& st = postStates[(size_t) ch];
                    st.printLp += printLpCoeff * (delayed - st.printLp);
                    out[ch] += static_cast<float> (pg * st.printLp);
                }
            }
            if (printSize > 0)
            {
                for (int ch = 0; ch < numCh; ++ch)
                    printBuffer[(size_t) ch][(size_t) printWriteIndex] = out[ch];
                printWriteIndex = (printWriteIndex + 1) % printSize;
            }
            // Azimuth: opposite HF shelf offsets for L and R plus a
            // tiny inter-channel delay (max ~15 us on one channel).
            if (std::abs (smoothAzimuth) > 0.001f)
            {
                const double azNorm = static_cast<double> (smoothAzimuth) / 50.0; // -1..+1
                const double delaySamples = std::abs (azNorm) * 15.0e-6 * sampleRate;
                for (int ch = 0; ch < numCh; ++ch)
                {
                    auto& st = postStates[(size_t) ch];
                    st.azLp += azLpCoeff * (static_cast<double> (out[ch]) - st.azLp);
                    const double k = (ch == 0 ? 0.35 : -0.35) * azNorm;
                    out[ch] = static_cast<float> (static_cast<double> (out[ch]) + k * (static_cast<double> (out[ch]) - st.azLp));
                }
                if (numCh == 2 && delaySamples > 0.001)
                {
                    // Delay R when azimuth is positive, L when negative.
                    const int dch = azNorm > 0.0 ? 1 : 0;
                    azBuffer[(size_t) dch][(size_t) azWriteIndex] = out[dch];
                    double readPos = static_cast<double> (azWriteIndex) - delaySamples;
                    while (readPos < 0.0) readPos += 128.0;
                    const int i0 = static_cast<int> (readPos);
                    const double frac = readPos - i0;
                    const float s0 = azBuffer[(size_t) dch][(size_t) (i0 % 128)];
                    const float s1 = azBuffer[(size_t) dch][(size_t) ((i0 + 1) % 128)];
                    out[dch] = static_cast<float> (s0 + (s1 - s0) * frac);
                    // Keep the undelayed channel's line fed too, so a
                    // sign flip does not read stale samples as signal.
                    const int och = 1 - dch;
                    azBuffer[(size_t) och][(size_t) azWriteIndex] = out[och];
                }
                azWriteIndex = (azWriteIndex + 1) % 128;
            }
            for (int ch = 0; ch < numCh; ++ch)
                buffer.getWritePointer (ch)[n] = out[ch];
        }
    }

    // -----------------------------------------------------------------
    // Noise reduction (SPEC 5.3e): structural companders at the base
    // rate. Encode runs before the tape stage, decode after it, so
    // hiss and saturation sit between the pair and mistracking
    // artefacts EMERGE from the model - none are added artificially.
    //   NR A  (index 1): 4-band compander, splits approx. 80 Hz /
    //     3 kHz / 9 kHz, gentle 2:1 action below a -40 dBFS band
    //     threshold on encode, inverse 1:2 expansion on decode.
    //   NR SR (index 2): same framework, threshold -28 dBFS, wider
    //     caps, plus a level-dependent HF shelf in the pair.
    //   NR Wide (index 3): wideband 2:1 RMS compander around a
    //     -18 dBFS reference with HF pre/de-emphasis.
    // At the reference (1 kHz, -18 dBFS RMS, Drive 0) every type
    // cancels to within +/-0.5 dB: the A/SR band gains are unity
    // above threshold, and the Wide gains are 0 dB at the reference
    // envelope with exactly inverse emphasis factors.
    // -----------------------------------------------------------------
    struct NRBandState
    {
        double lp80 = 0.0, lp3k = 0.0, lp9k = 0.0;
        double env[4] = { 0.0, 0.0, 0.0, 0.0 };
    };
    struct NRState
    {
        NRBandState enc, dec;
        double encMs = 0.0, decMs = 0.0;   // Wide RMS envelopes
        double encEmphLp = 0.0, decEmphLp = 0.0;
    };

    void resetNRStates()
    {
        for (auto& st : nrStates) st = NRState {};
    }

    void nrBandSplit (NRBandState& st, float x, double (&bands)[4]) const
    {
        const double fs = sampleRate;
        const double a80 = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 80.0 / fs);
        const double a3k = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 3000.0 / fs);
        const double a9k = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 9000.0 / fs);
        st.lp80 += a80 * (static_cast<double> (x) - st.lp80);
        st.lp3k += a3k * (static_cast<double> (x) - st.lp3k);
        st.lp9k += a9k * (static_cast<double> (x) - st.lp9k);
        bands[0] = st.lp80;
        bands[1] = st.lp3k - st.lp80;
        bands[2] = st.lp9k - st.lp3k;
        bands[3] = static_cast<double> (x) - st.lp9k; // bands sum exactly to x
    }

    double nrBandEnv (NRBandState& st, int band, double value)
    {
        const double fs = sampleRate;
        const double attack = 1.0 - std::exp (-1.0 / (0.002 * fs));
        const double release = 1.0 - std::exp (-1.0 / (0.060 * fs));
        const double target = std::abs (value);
        double& env = st.env[band];
        env += (target > env ? attack : release) * (target - env);
        return 20.0 * std::log10 (env + 1.0e-9);
    }

    float nrEncode (float x, int ch)
    {
        auto& st = nrStates[(size_t) ch];
        if (targetNR == 3) // Wide: wideband 2:1 RMS compander + pre-emphasis
        {
            const double coeff = 1.0 - std::exp (-1.0 / (0.015 * sampleRate));
            st.encMs += coeff * (static_cast<double> (x) * x - st.encMs);
            const double envDb = 10.0 * std::log10 (st.encMs + 1.0e-12);
            const double gainDb = juce::jlimit (-24.0, 24.0, -0.5 * (envDb - (-18.0)));
            double y = static_cast<double> (x) * juce::Decibels::decibelsToGain (gainDb);
            const double aEmph = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 6000.0 / sampleRate);
            st.encEmphLp += aEmph * (y - st.encEmphLp);
            y += 0.5 * (y - st.encEmphLp); // HF component x1.5
            return static_cast<float> (y);
        }
        // NR A / NR SR: 4-band low-level compander.
        const bool srType = targetNR == 2;
        const double threshold = srType ? -28.0 : -40.0;
        const double boostCap = srType ? 15.0 : 10.0;
        double bands[4];
        nrBandSplit (st.enc, x, bands);
        double out = 0.0;
        double hfShelf = 0.0;
        for (int b = 0; b < 4; ++b)
        {
            const double levelDb = nrBandEnv (st.enc, b, bands[b]);
            const double gainDb = levelDb < threshold ? juce::jmin (boostCap, 0.5 * (threshold - levelDb)) : 0.0;
            double v = bands[b] * juce::Decibels::decibelsToGain (gainDb);
            if (srType && b == 3)
            {
                // Sliding HF shelf approximation: the quieter the HF
                // band, the more shelf boost the encode applies.
                hfShelf = 1.5 * juce::jlimit (0.0, 1.0, (threshold - levelDb) / 20.0);
                v *= (1.0 + hfShelf);
            }
            out += v;
        }
        return static_cast<float> (out);
    }

    float nrDecode (float x, int ch)
    {
        auto& st = nrStates[(size_t) ch];
        if (targetNR == 3) // Wide: inverse expander + de-emphasis
        {
            const double coeff = 1.0 - std::exp (-1.0 / (0.015 * sampleRate));
            st.decMs += coeff * (static_cast<double> (x) * x - st.decMs);
            const double envDb = 10.0 * std::log10 (st.decMs + 1.0e-12);
            const double gainDb = juce::jlimit (-30.0, 24.0, envDb - (-18.0));
            double y = static_cast<double> (x) * juce::Decibels::decibelsToGain (gainDb);
            const double aEmph = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 6000.0 / sampleRate);
            st.decEmphLp += aEmph * (y - st.decEmphLp);
            y += (-0.5 / 1.5) * (y - st.decEmphLp); // HF component x(1/1.5): exact inverse
            return static_cast<float> (y);
        }
        const bool srType = targetNR == 2;
        const double threshold = srType ? -28.0 : -40.0;
        const double cutCap = srType ? -30.0 : -20.0;
        double bands[4];
        nrBandSplit (st.dec, x, bands);
        double out = 0.0;
        for (int b = 0; b < 4; ++b)
        {
            const double levelDb = nrBandEnv (st.dec, b, bands[b]);
            const double gainDb = levelDb < threshold ? juce::jmax (cutCap, levelDb - threshold) : 0.0;
            double v = bands[b] * juce::Decibels::decibelsToGain (gainDb);
            if (srType && b == 3)
            {
                // Inverse of the encode shelf, estimated from the
                // decode-side HF envelope (approximation, as on the
                // real sliding-band systems).
                const double s = 1.5 * juce::jlimit (0.0, 1.0, (threshold - levelDb) / 20.0);
                v /= (1.0 + s);
            }
            out += v;
        }
        return static_cast<float> (out);
    }

    // --- State ---
    double sampleRate = 44100.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int latencySamples = 0;
    bool oversamplingEnabled = true;

    int targetMachine = 0, targetTape = 0, targetSpeed = 1;
    int targetFormat = 1, targetNR = 0, targetCal = 1, targetEqStd = 1;
    int targetHead = 0;
    float targetDriveGain = 1.0f, targetBias = 0.0f, targetWow = 0.0f, targetNoise = 0.0f;
    float targetPrint = 0.0f, targetAzimuth = 0.0f, targetModNoise = 0.0f;
    float smoothDrive = 1.0f, smoothBias = 0.0f, smoothWow = 0.0f, smoothNoise = 0.0f;
    float smoothPrint = 0.0f, smoothAzimuth = 0.0f, smoothModNoise = 0.0f;
    double modLpState = 0.0, modEnvState = 0.0;
    float targetKnee = 1.10f, smoothKnee = 1.10f;
    float targetAsym = 0.020f, smoothAsym = 0.020f;
    float targetNoiseGain = 0.0f, smoothNoiseGain = 0.0f;
    float targetCalGain = 1.0f, smoothCalGain = 1.0f;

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

    // Post chain / NR state (v1.2.0).
    std::array<PostState, 2> postStates;
    std::array<std::vector<float>, 2> printBuffer;
    int printWriteIndex = 0, printDelaySamples = 0;
    std::array<std::array<float, 128>, 2> azBuffer {};
    int azWriteIndex = 0;
    std::array<NRState, 2> nrStates;
    bool nrResetPending = false;
    // Meter tap + deck crosstalk state (SPEC 5.4).
    float tapePeakRaw = 0.0f;
    std::array<std::vector<float>, 2> tapBuffer;
    int tapNumSamples = 0;
    const float* bleedSrcL[4] = { nullptr, nullptr, nullptr, nullptr };
    const float* bleedSrcR[4] = { nullptr, nullptr, nullptr, nullptr };
    float bleedGain[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    int bleedNumSamples = 0;
    double bleedLp[4][2] = {};
};

} // namespace keisoplug
