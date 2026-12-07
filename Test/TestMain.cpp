// Headless DSP sanity tests for ReviTape (template skeleton).
// Build with -DREVITAPE_BUILD_TESTS=ON. The generic checks
// below cover the shared skeleton (bypass, finiteness, snapshots,
// user presets, A/B, preset count). Add this plugin's own DSP checks
// in the marked section - the core behaviour of the plugin is what
// needs testing most (see ReviComp 2A's optical-memory tests).
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/ParameterSnapshot.h"
#include <cmath>
#include <cstdio>
namespace {
constexpr double SR = 48000.0;
int failures = 0; int checks = 0;
void check (bool ok, const char* what) { ++checks; std::printf ("%s %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }
void setParam (ReviTapeAudioProcessor& p, const char* id, float v) { if (auto* pr = p.getValueTreeState().getParameter (id)) pr->setValueNotifyingHost (pr->convertTo0to1 (v)); }
float getParam (ReviTapeAudioProcessor& p, const char* id) { return p.getValueTreeState().getRawParameterValue (id)->load(); }
struct Run { double peak = 0, rms = 0; bool finite = true; double maxDiff = 0; };
// Renders a sine (amp 0 = silence), keeping the processor's DSP state
// across calls. If reference != nullptr, also tracks the max sample
// difference against it (for the bypass dry-only check).
Run render (ReviTapeAudioProcessor& proc, double seconds, double freq, double amp, long long& sampleIdx, const float* reference = nullptr)
{
    const int bs = 512; int blocks = (int) std::ceil (seconds * SR / bs); juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m; Run r; double sum = 0; long long tot = 0;
    for (int b = 0; b < blocks; ++b) { buf.clear(); for (int n = 0; n < bs; ++n) { float s = (float) (amp * std::sin (2 * 3.141592653589793 * freq * sampleIdx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++sampleIdx; } proc.processBlock (buf, m); for (int n = 0; n < bs; ++n) { float l = buf.getSample (0, n); if (! std::isfinite (l)) r.finite = false; r.peak = std::max (r.peak, (double) std::abs (l)); sum += (double) l * l; ++tot; if (reference != nullptr) r.maxDiff = std::max (r.maxDiff, (double) std::abs (l - reference[tot - 1])); } }
    r.rms = std::sqrt (sum / (double) std::max<long long> (1, tot)); return r;
}
} // namespace
int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    using P = ReviTapeAudioProcessor;
    // --- Factory preset count (standing rule: 10 or more) ---
    {
        P p;
        int count = 0;
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.getValueTreeState().getParameter (P::presetParameterID))) count = choice->choices.size();
        check (count >= 10, "factory presets >= 10");
    }
    // --- Bypass is dry-only (after the crossfade settles) ---
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::bypassParameterID, 1.0f);
        long long idx = 0; render (p, 0.3, 1000.0, 0.5, idx); // settle
        // Build the reference input for the measured stretch.
        // total must be a whole number of 512-sample blocks: the
        // render helper always processes full blocks, and a non-
        // multiple total would read past the reference (test bug
        // found in ReviTape's run: 4800 -> maxDiff garbage 0.609).
        const int total = 5120; std::vector<float> ref ((size_t) total);
        long long refIdx = idx; for (int n = 0; n < total; ++n) { ref[(size_t) n] = (float) (0.5 * std::sin (2 * 3.141592653589793 * 1000.0 * refIdx / SR)); ++refIdx; }
        auto r = render (p, total / SR, 1000.0, 0.5, idx, ref.data());
        std::printf ("bypass: finite = %d, maxDiff vs dry = %.8f\n", (int) r.finite, r.maxDiff);
        check (r.finite && r.maxDiff < 1.0e-4, "bypass output == dry input");
    }
    // --- Active path: finite, non-silent ---
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::bypassParameterID, 0.0f);
        long long idx = 0; auto r = render (p, 0.5, 1000.0, 0.5, idx);
        check (r.finite, "active path output is finite (no NaN/inf)");
        check (r.peak > 0.0, "active path output is not silent");
    }
    // --- Snapshot capture / apply round-trip ---
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::mixParameterID, 33.0f);
        auto snap = p.captureParameterSnapshot();
        setParam (p, P::mixParameterID, 77.0f);
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::mixParameterID) - 33.0f) < 0.01f, "snapshot round-trip restores values");
    }
    // --- A/B: copy A to B, switch slots ---
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::mixParameterID, 25.0f);
        p.copyABSlotAToB();
        check (p.getABSlot (1).initialised, "A/B copy initialises slot B");
        setParam (p, P::mixParameterID, 60.0f);
        p.setActiveABSlot (1);
        check (std::abs (getParam (p, P::mixParameterID) - 25.0f) < 0.01f, "switching to B restores the copied values");
        p.setActiveABSlot (0);
        check (std::abs (getParam (p, P::mixParameterID) - 60.0f) < 0.01f, "switching back to A restores A's edits");
    }
    // --- User preset file round-trip (writes under the real user
    // preset folder with a clearly-marked name, then deletes it) ---
    {
        P p; p.prepareToPlay (SR, 512);
        const juce::String name = "Template Self Test";
        keisoplug::deleteUserPreset (name);
        setParam (p, P::mixParameterID, 42.0f);
        check (p.saveUserPreset (name), "user preset save");
        check (p.userPresetExists (name), "user preset exists after save");
        setParam (p, P::mixParameterID, 5.0f);
        check (p.loadUserPreset (name) && std::abs (getParam (p, P::mixParameterID) - 42.0f) < 0.01f, "user preset load restores values");
        check (p.deleteUserPreset (name), "user preset delete");
    }
    // === PLUGIN-SPECIFIC DSP TESTS (ReviTape, SPEC section 11) ===
    // Helpers: collect channel-0 samples after a settle period, DFT
    // magnitude at an exact frequency (segments hold whole cycles),
    // THD from harmonics 2..5, and sine gain (out RMS / in RMS).
    auto collect = [] (P& p, double settleSec, double measureSec, double freq, double amp, long long& idx)
    {
        const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
        auto runFor = [&] (double seconds, bool keep, std::vector<float>& out)
        {
            int blocks = (int) std::ceil (seconds * SR / bs);
            for (int b = 0; b < blocks; ++b) { buf.clear(); for (int n = 0; n < bs; ++n) { float s = (float) (amp * std::sin (2 * 3.141592653589793 * freq * idx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx; } p.processBlock (buf, m); if (keep) for (int n = 0; n < bs; ++n) out.push_back (buf.getSample (0, n)); }
        };
        std::vector<float> dummy; runFor (settleSec, false, dummy);
        std::vector<float> out; runFor (measureSec, true, out); return out;
    };
    auto magAt = [] (const std::vector<float>& x, double freq)
    {
        double re = 0, im = 0; const double w = 2 * 3.141592653589793 * freq / SR;
        for (size_t n = 0; n < x.size(); ++n) { re += x[n] * std::cos (w * (double) n); im -= x[n] * std::sin (w * (double) n); }
        return 2.0 / (double) x.size() * std::sqrt (re * re + im * im);
    };
    auto thdOf = [&] (P& p, double freq, double amp)
    {
        long long idx = 0; auto x = collect (p, 0.4, 0.5, freq, amp, idx);
        double fund = magAt (x, freq), harm = 0;
        for (int k = 2; k <= 5; ++k) { double mk = magAt (x, freq * k); harm += mk * mk; }
        return fund > 0 ? std::sqrt (harm) / fund : 0.0;
    };
    auto gainAtFreq = [&] (P& p, double freq, double amp)
    {
        long long idx = 0; auto x = collect (p, 0.35, 0.4, freq, amp, idx);
        double sum = 0; for (float v : x) sum += (double) v * v;
        double rmsOut = std::sqrt (sum / (double) x.size());
        return rmsOut / (amp / std::sqrt (2.0));
    };
    auto setCommon = [&] (P& p, int machine, int tape, int speed, float drive)
    {
        setParam (p, P::machineParameterID, (float) machine); setParam (p, P::tapeParameterID, (float) tape);
        setParam (p, P::speedParameterID, (float) speed); setParam (p, P::driveParameterID, drive);
        setParam (p, P::biasParameterID, 0.0f); setParam (p, P::wowParameterID, 0.0f); setParam (p, P::noiseParameterID, 0.0f);
        setParam (p, P::mixParameterID, 100.0f); setParam (p, P::outputParameterID, 0.0f); setParam (p, P::bypassParameterID, 0.0f);
    };
    // --- Factory preset count is exactly the SPEC's 14 ---
    {
        P p; int count = 0;
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.getValueTreeState().getParameter (P::presetParameterID))) count = choice->choices.size();
        std::printf ("factory preset count = %d\n", count);
        check (count == 14, "factory presets == 14 (SPEC section 6)");
    }
    // --- Latency from the 4x oversampler is reported ---
    {
        P p; p.prepareToPlay (SR, 512);
        std::printf ("reported latency = %d samples\n", p.getLatencySamples());
        check (p.getLatencySamples() > 0, "oversampler latency reported to host");
    }
    // --- Drive 0: near unity at 1 kHz apart from combination EQ ---
    {
        P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
        double g = gainAtFreq (p, 1000.0, 0.25);
        std::printf ("gain @1kHz Drive 0 (Swiss/456/15) = %.4f\n", g);
        check (g > 0.85 && g < 1.15, "Drive 0 near unity at 1 kHz");
    }
    // --- THD rises with Drive ---
    {
        P p1; p1.prepareToPlay (SR, 512); setCommon (p1, 0, 0, 1, 0.0f);
        double t0 = thdOf (p1, 1000.0, 0.5);
        P p2; p2.prepareToPlay (SR, 512); setCommon (p2, 0, 0, 1, 12.0f);
        double t12 = thdOf (p2, 1000.0, 0.5);
        std::printf ("THD Drive 0 = %.4f, Drive +12 = %.4f\n", t0, t12);
        check (t12 > t0 * 1.5 && t12 > 0.01, "THD rises with Drive");
    }
    // --- THD ordering by tape at the same Drive (+12): 456 and 911
    // saturate earlier than GP9 (+9 tape, more headroom) ---
    {
        double thd[3];
        for (int t = 0; t < 3; ++t) { P p; p.prepareToPlay (SR, 512); setCommon (p, 0, t, 1, 12.0f); thd[t] = thdOf (p, 1000.0, 0.5); }
        std::printf ("THD @Drive+12: 456 = %.4f, GP9 = %.4f, 911 = %.4f\n", thd[0], thd[1], thd[2]);
        check (thd[0] > thd[1], "THD 456 > GP9 at same Drive");
        check (thd[2] > thd[1], "THD 911 > GP9 at same Drive");
    }
    // --- Head bump: peak frequency moves down 7.5 -> 15 -> 30 ips,
    // amount follows the machine table (Swiss > Japanese) ---
    {
        double bumpRatio[3]; // gain(bumpFreq)/gain(1kHz) per speed
        const double bumpFreq[3] = { 105.0, 58.0, 30.0 };
        for (int s = 0; s < 3; ++s)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, s, 0.0f);
            double gBump = gainAtFreq (p, bumpFreq[s], 0.25);
            P p2; p2.prepareToPlay (SR, 512); setCommon (p2, 0, 0, s, 0.0f);
            double g1k = gainAtFreq (p2, 1000.0, 0.25);
            bumpRatio[s] = gBump / g1k;
            std::printf ("speed %d: gain(%.0f Hz) = %.3f, gain(1k) = %.3f, bump ratio = %.3f\n", s, bumpFreq[s], gBump, g1k, bumpRatio[s]);
            check (bumpRatio[s] > 1.02, "head bump present at its speed's frequency");
        }
        // Cross-check the peak moves: at 7.5 ips 105 Hz beats 30 Hz;
        // at 30 ips 30 Hz beats 105 Hz.
        P p75; p75.prepareToPlay (SR, 512); setCommon (p75, 0, 0, 0, 0.0f);
        double g105at75 = gainAtFreq (p75, 105.0, 0.25);
        P p75b; p75b.prepareToPlay (SR, 512); setCommon (p75b, 0, 0, 0, 0.0f);
        double g30at75 = gainAtFreq (p75b, 30.0, 0.25);
        P p30; p30.prepareToPlay (SR, 512); setCommon (p30, 0, 0, 2, 0.0f);
        double g30at30 = gainAtFreq (p30, 30.0, 0.25);
        P p30b; p30b.prepareToPlay (SR, 512); setCommon (p30b, 0, 0, 2, 0.0f);
        double g105at30 = gainAtFreq (p30b, 105.0, 0.25);
        std::printf ("7.5 ips: gain105 = %.3f vs gain30 = %.3f | 30 ips: gain30 = %.3f vs gain105 = %.3f\n", g105at75, g30at75, g30at30, g105at30);
        check (g105at75 > g30at75, "bump peak is higher at 7.5 ips (105 > 30 Hz)");
        check (g30at30 > g105at30, "bump peak moves down at 30 ips (30 > 105 Hz)");
        P pj; pj.prepareToPlay (SR, 512); setCommon (pj, 1, 0, 1, 0.0f);
        double g58j = gainAtFreq (pj, 58.0, 0.25);
        P pj2; pj2.prepareToPlay (SR, 512); setCommon (pj2, 1, 0, 1, 0.0f);
        double g1kj = gainAtFreq (pj2, 1000.0, 0.25);
        std::printf ("Japanese bump ratio @15 ips = %.3f (Swiss %.3f)\n", g58j / g1kj, bumpRatio[1]);
        check (g58j / g1kj < bumpRatio[1], "head bump amount follows machine table (Japanese < Swiss)");
    }
    // --- HF loss: largest at 7.5 ips, smallest at 30 ips ---
    {
        double rel[3];
        for (int s = 0; s < 3; ++s)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, s, 0.0f);
            double gHi = gainAtFreq (p, 12000.0, 0.25);
            P p2; p2.prepareToPlay (SR, 512); setCommon (p2, 0, 0, s, 0.0f);
            double g1k = gainAtFreq (p2, 1000.0, 0.25);
            rel[s] = 20.0 * std::log10 (gHi / g1k);
            std::printf ("speed %d: HF response @12kHz rel 1kHz = %.2f dB\n", s, rel[s]);
        }
        check (rel[0] < rel[1] && rel[1] < rel[2], "HF loss largest at 7.5, smallest at 30 ips");
    }
    // --- Bias: negative increases THD, positive increases HF loss ---
    {
        P p1; p1.prepareToPlay (SR, 512); setCommon (p1, 0, 0, 1, 8.0f);
        double thd0 = thdOf (p1, 1000.0, 0.5);
        P p2; p2.prepareToPlay (SR, 512); setCommon (p2, 0, 0, 1, 8.0f); setParam (p2, P::biasParameterID, -50.0f);
        double thdNeg = thdOf (p2, 1000.0, 0.5);
        std::printf ("THD bias 0 = %.4f, bias -50 = %.4f\n", thd0, thdNeg);
        check (thdNeg > thd0, "Bias negative increases THD");
        P p3; p3.prepareToPlay (SR, 512); setCommon (p3, 0, 0, 1, 0.0f);
        double gBase = gainAtFreq (p3, 12000.0, 0.25);
        P p4; p4.prepareToPlay (SR, 512); setCommon (p4, 0, 0, 1, 0.0f); setParam (p4, P::biasParameterID, 50.0f);
        double gPos = gainAtFreq (p4, 12000.0, 0.25);
        std::printf ("gain @12kHz bias 0 = %.3f, bias +50 = %.3f\n", gBase, gPos);
        check (gPos < gBase * 0.95, "Bias positive increases HF loss");
    }
    // --- Wow/Flutter at 0 is transparent in the delay path: the
    // output stays locked to the input (best correlation lag equals
    // the reported oversampler latency); at 100 % the modulation
    // measurably smears that correlation. Direct DSP renders. ---
    {
        auto dspRender = [] (float wowPct, double seconds, double freq, double amp, int& latencyOut)
        {
            keisoplug::PluginDSP d; d.prepare (SR, 512);
            d.setMachine (0); d.setTape (0); d.setSpeed (1); d.setDriveDb (0.0f); d.setBias (0.0f);
            d.setWowAmount (wowPct); d.setNoiseAmount (0.0f); d.snapToTargets();
            latencyOut = d.getLatencySamples();
            const int bs = 512; int blocks = (int) std::ceil (seconds * SR / bs);
            juce::AudioBuffer<float> buf (2, bs); std::vector<float> out; long long idx = 0;
            for (int b = 0; b < blocks; ++b) { buf.clear(); for (int n = 0; n < bs; ++n) { float s = (float) (amp * std::sin (2 * 3.141592653589793 * freq * idx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx; } d.process (buf, bs); if (b >= blocks / 2) for (int n = 0; n < bs; ++n) out.push_back (buf.getSample (0, n)); }
            return out;
        };
        // Method: DFT phase at 100 Hz over four consecutive
        // 12000-sample sub-segments (25 whole cycles each, so the
        // harmonics stay orthogonal), converted to an equivalent
        // delay in samples per sub-segment. Constant EQ phase and
        // the oversampler latency are the same in every sub-segment,
        // so only DELAY VARIATION shows up in the spread: at Wow 0
        // the delay must be rock-steady (the delay path adds no
        // modulation = transparent), at Wow 100 it must wander by
        // several samples (the wow rate is 0.6 Hz, so 0.75 s of
        // audio covers most of a wow cycle).
        auto delaySpread = [] (const std::vector<float>& out, long long segStart, double freq)
        {
            const int sub = 12000; const double w = 2 * 3.141592653589793 * freq / SR;
            const double period = SR / freq;
            double d0 = 0, dMin = 0, dMax = 0;
            for (int k = 0; k < 4; ++k)
            {
                double re = 0, im = 0;
                for (int n = 0; n < sub; ++n) { double v = out[(size_t) k * sub + n]; re += v * std::cos (w * n); im -= v * std::sin (w * n); }
                double thetaOut = std::atan2 (im, re) + 3.141592653589793 / 2.0; // C = sum x*e^{-iwn} has arg = theta - pi/2
                double thetaIn = w * (double) (segStart + (long long) k * sub);
                double d = (thetaIn - thetaOut) / w;
                d = std::fmod (d, period); if (d < 0) d += period; // 0..period
                if (k == 0) { d0 = dMin = dMax = d; }
                else { while (d - d0 > period / 2) d -= period; while (d - d0 < -period / 2) d += period; dMin = std::min (dMin, d); dMax = std::max (dMax, d); }
            }
            return dMax - dMin;
        };
        int lat0 = 0, lat100 = 0;
        auto out0 = dspRender (0.0f, 2.0, 100.0, 0.5, lat0);
        auto out100 = dspRender (100.0f, 2.0, 100.0, 0.5, lat100);
        // dspRender collects the second half: 94 blocks * 512 = 48128.
        const long long segStart = 48128;
        double spread0 = delaySpread (out0, segStart, 100.0);
        double spread100 = delaySpread (out100, segStart, 100.0);
        std::printf ("wow delay spread over 1 s: 0 %% = %.3f samples, 100 %% = %.3f samples (oversampler latency %d)\n", spread0, spread100, lat0);
        check (spread0 < 1.5, "Wow/Flutter 0: delay is steady (delay path transparent, no modulation)");
        check (spread100 > 3.0, "Wow/Flutter 100: delay measurably wanders (modulation present)");
    }
    // --- Noise: 0 adds nothing (silence stays silent), 60 is audible ---
    {
        P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
        long long idx = 0; auto r0 = render (p, 0.5, 1000.0, 0.0, idx);
        std::printf ("silence RMS with Noise 0 = %.8f\n", r0.rms);
        check (r0.rms < 1.0e-7, "Noise 0 adds nothing");
        setParam (p, P::noiseParameterID, 60.0f);
        auto r60 = render (p, 0.5, 1000.0, 0.0, idx);
        std::printf ("silence RMS with Noise 60 = %.6f\n", r60.rms);
        check (r60.rms > 0.0008, "Noise 60 produces measurable hiss on silence");
    }
    // --- Switching Machine + Speed mid-stream does not click ---
    {
        P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 6.0f);
        const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
        long long idx = 0; float prev = 0; double steadyMax = 0, switchMax = 0; bool havePrev = false;
        auto runBlock = [&] (bool measureSteady, bool measureSwitch)
        {
            buf.clear(); float firstIn = 0;
            for (int n = 0; n < bs; ++n) { float s = (float) (0.5 * std::sin (2 * 3.141592653589793 * 1000.0 * idx / SR)); if (n == 0) firstIn = s; buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx; }
            juce::ignoreUnused (firstIn);
            p.processBlock (buf, m);
            for (int n = 0; n < bs; ++n) { float v = buf.getSample (0, n); if (havePrev) { double d = std::abs ((double) v - prev); if (measureSteady) steadyMax = std::max (steadyMax, d); if (measureSwitch) switchMax = std::max (switchMax, d); } prev = v; havePrev = true; }
        };
        for (int b = 0; b < 60; ++b) runBlock (b >= 50, false); // settle + measure steady
        setParam (p, P::machineParameterID, 2.0f); setParam (p, P::speedParameterID, 0.0f); setParam (p, P::tapeParameterID, 2.0f);
        for (int b = 0; b < 12; ++b) runBlock (false, true); // ~0.13 s after the switch
        std::printf ("max sample step: steady = %.4f, after switch = %.4f\n", steadyMax, switchMax);
        check (switchMax < 0.20 && switchMax < steadyMax * 3.2, "Machine/Tape/Speed switching does not click");
    }
    // --- Aliasing: 4x oversampling vs none at high Drive ---
    {
        auto aliasMag = [&] (bool useOS)
        {
            keisoplug::PluginDSP d; d.prepare (SR, 512);
            d.setMachine (0); d.setTape (0); d.setSpeed (1); d.setDriveDb (18.0f); d.setBias (0.0f);
            d.setWowAmount (0.0f); d.setNoiseAmount (0.0f); d.snapToTargets();
            d.setOversamplingEnabledForTest (useOS);
            const int bs = 512; juce::AudioBuffer<float> buf (2, bs);
            long long idx = 0; std::vector<float> out;
            int blocks = (int) std::ceil (1.0 * SR / bs);
            for (int b = 0; b < blocks; ++b) { buf.clear(); for (int n = 0; n < bs; ++n) { float s = (float) (0.5 * std::sin (2 * 3.141592653589793 * 11000.0 * idx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx; } d.process (buf, bs); if (b >= blocks / 2) for (int n = 0; n < bs; ++n) out.push_back (buf.getSample (0, n)); }
            // Alias of the 3rd harmonic: 33 kHz folds to 48 - 33 = 15 kHz.
            return magAt (out, 15000.0);
        };
        double aliasOS = aliasMag (true), aliasNo = aliasMag (false);
        std::printf ("alias @15kHz: oversampled = %.6f, not oversampled = %.6f (%.1f dB lower)\n",
                     aliasOS, aliasNo, 20.0 * std::log10 (std::max (1e-9, aliasNo) / std::max (1e-9, aliasOS)));
        check (aliasOS < aliasNo * 0.5, "aliasing at 4x oversampling measurably lower than without");
    }
    // --- Extremes stay finite ---
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::machineParameterID, 2.0f); setParam (p, P::tapeParameterID, 0.0f); setParam (p, P::speedParameterID, 0.0f);
        setParam (p, P::driveParameterID, 24.0f); setParam (p, P::biasParameterID, -50.0f);
        setParam (p, P::wowParameterID, 100.0f); setParam (p, P::noiseParameterID, 100.0f);
        long long idx = 0; auto r = render (p, 0.5, 3000.0, 0.9, idx);
        std::printf ("extremes: peak = %.3f, finite = %d\n", r.peak, (int) r.finite);
        check (r.finite && r.peak < 4.0, "all parameters at extremes: finite, bounded output");
    }
    // --- Factory preset values land (Lo-Fi Reel, Subtle Console Bus) ---
    {
        P p; p.prepareToPlay (SR, 512);
        // One warm-up render first: the template's applyPresetIfChanged
        // treats the first block after prepare as a state restore and
        // does not apply the selector (by design), so clear that state
        // before changing the selector.
        long long idx = 0; render (p, 0.05, 1000.0, 0.3, idx);
        setParam (p, P::presetParameterID, 12.0f); // Lo-Fi Reel
        render (p, 0.1, 1000.0, 0.3, idx);
        bool ok = std::abs (getParam (p, P::driveParameterID) - 12.0f) < 0.01f
               && std::abs (getParam (p, P::biasParameterID) + 20.0f) < 0.01f
               && std::abs (getParam (p, P::wowParameterID) - 35.0f) < 0.01f
               && std::abs (getParam (p, P::noiseParameterID) - 20.0f) < 0.01f
               && std::abs (getParam (p, P::speedParameterID) - 0.0f) < 0.01f;
        check (ok, "preset Lo-Fi Reel applies its SPEC values");
        setParam (p, P::presetParameterID, 13.0f); // Subtle Console Bus
        render (p, 0.1, 1000.0, 0.3, idx);
        check (std::abs (getParam (p, P::mixParameterID) - 70.0f) < 0.01f, "preset Subtle Console Bus sets Mix 70 (SPEC)");
    }
    // --- Instance linking (SPEC section 5.1): two instances in one
    // process, polled directly (the editor timer does this at 15 Hz
    // in real use). ---
    {
        P a, b, c, d;
        a.prepareToPlay (SR, 512); b.prepareToPlay (SR, 512); c.prepareToPlay (SR, 512); d.prepareToPlay (SR, 512);
        auto joinGroup = [] (P& p, float group, float scope)
        {
            setParam (p, P::linkGroupParameterID, group); setParam (p, P::linkScopeParameterID, scope);
        };
        joinGroup (a, 1.0f, 0.0f); joinGroup (b, 1.0f, 0.0f); // group A, Combination
        joinGroup (c, 2.0f, 0.0f); // group B
        joinGroup (d, 0.0f, 0.0f); // Off
        a.pollLink(); b.pollLink(); c.pollLink(); d.pollLink(); // join / initial publish
        // Combination: Machine/Tape/Speed/Bias + ON/OFF sync, Drive does NOT.
        setParam (a, P::machineParameterID, 2.0f); setParam (a, P::tapeParameterID, 2.0f);
        setParam (a, P::speedParameterID, 0.0f); setParam (a, P::biasParameterID, -20.0f);
        setParam (a, P::driveParameterID, 15.0f); setParam (a, P::bypassParameterID, 1.0f);
        a.pollLink(); b.pollLink();
        std::printf ("link Combination: b machine = %.0f, tape = %.0f, speed = %.0f, bias = %.1f, bypass = %.0f, drive = %.1f\n",
                     getParam (b, P::machineParameterID), getParam (b, P::tapeParameterID), getParam (b, P::speedParameterID),
                     getParam (b, P::biasParameterID), getParam (b, P::bypassParameterID), getParam (b, P::driveParameterID));
        check (std::abs (getParam (b, P::machineParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (b, P::tapeParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (b, P::speedParameterID) - 0.0f) < 0.01f
            && std::abs (getParam (b, P::biasParameterID) + 20.0f) < 0.01f, "link Combination syncs Machine/Tape/Speed/Bias");
        check (std::abs (getParam (b, P::bypassParameterID) - 1.0f) < 0.01f, "link Combination syncs ON/OFF");
        check (std::abs (getParam (b, P::driveParameterID) - 0.0f) < 0.01f, "link Combination does NOT sync Drive");
        // Factory presets must not change Link Group / Scope.
        // (Warm-up render first, same state-restore reason as above.)
        { long long idx = 0; render (a, 0.05, 1000.0, 0.3, idx); }
        setParam (a, P::presetParameterID, 5.0f);
        { long long idx = 0; render (a, 0.05, 1000.0, 0.3, idx); }
        check (std::abs (getParam (a, P::linkGroupParameterID) - 1.0f) < 0.01f
            && std::abs (getParam (a, P::linkScopeParameterID) - 0.0f) < 0.01f, "factory preset does not change Link Group/Scope");
        // Group B and Off instances are unaffected by group A.
        c.pollLink(); d.pollLink();
        check (std::abs (getParam (c, P::machineParameterID) - 0.0f) < 0.01f
            && std::abs (getParam (c, P::bypassParameterID) - 0.0f) < 0.01f, "group B instance unaffected by group A");
        check (std::abs (getParam (d, P::machineParameterID) - 0.0f) < 0.01f
            && std::abs (getParam (d, P::bypassParameterID) - 0.0f) < 0.01f, "group Off instance unaffected");
        // Scope All: Drive / Mix / Output also follow.
        joinGroup (a, 1.0f, 1.0f); joinGroup (b, 1.0f, 1.0f);
        setParam (a, P::driveParameterID, 18.0f); setParam (a, P::mixParameterID, 55.0f); setParam (a, P::outputParameterID, -6.0f);
        a.pollLink(); b.pollLink();
        std::printf ("link All: b drive = %.1f, mix = %.1f, output = %.1f\n",
                     getParam (b, P::driveParameterID), getParam (b, P::mixParameterID), getParam (b, P::outputParameterID));
        check (std::abs (getParam (b, P::driveParameterID) - 18.0f) < 0.01f
            && std::abs (getParam (b, P::mixParameterID) - 55.0f) < 0.01f
            && std::abs (getParam (b, P::outputParameterID) + 6.0f) < 0.01f, "link All syncs Drive/Mix/Output");
        // Scope Power Only: only ON/OFF follows.
        joinGroup (a, 1.0f, 2.0f); joinGroup (b, 1.0f, 2.0f);
        setParam (a, P::bypassParameterID, 0.0f); a.pollLink(); b.pollLink(); // both ON again
        // Capture b's machine now; a then moves to a different value -
        // under Power Only b's machine must stay exactly where it was.
        const float bMachineBefore = getParam (b, P::machineParameterID);
        const float aMachineTarget = bMachineBefore > 0.5f ? 0.0f : 2.0f;
        setParam (a, P::machineParameterID, aMachineTarget); setParam (a, P::bypassParameterID, 1.0f);
        a.pollLink(); b.pollLink();
        std::printf ("link Power Only: b machine = %.0f (before %.0f, a moved to %.0f), b bypass = %.0f\n",
                     getParam (b, P::machineParameterID), bMachineBefore, aMachineTarget, getParam (b, P::bypassParameterID));
        check (std::abs (getParam (b, P::bypassParameterID) - 1.0f) < 0.01f, "link Power Only syncs ON/OFF");
        check (std::abs (getParam (b, P::machineParameterID) - bMachineBefore) < 0.01f, "link Power Only does NOT sync Machine");
        // No feedback loop: polling settles, version stops advancing.
        auto v0 = a.getLinkGroupVersion();
        for (int i = 0; i < 10; ++i) { a.pollLink(); b.pollLink(); }
        auto v1 = a.getLinkGroupVersion();
        std::printf ("link version after settle: %llu -> %llu over 10 poll pairs\n",
                     (unsigned long long) v0, (unsigned long long) v1);
        check (v0 > 0 && v1 == v0, "link settles with no feedback loop (version stable)");
    }
    std::printf ("%d checks, %d failures\n", checks, failures);
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
