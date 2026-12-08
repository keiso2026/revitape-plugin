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
        // v1.2.0 axes back to their neutral defaults.
        setParam (p, P::formatParameterID, 1.0f); setParam (p, P::nrParameterID, 0.0f);
        setParam (p, P::calParameterID, 1.0f); setParam (p, P::eqStdParameterID, 1.0f);
        setParam (p, P::printThruParameterID, 0.0f); setParam (p, P::azimuthParameterID, 0.0f);
        setParam (p, P::autoLevelParameterID, 0.0f);
        setParam (p, P::headParameterID, 0.0f); setParam (p, P::modNoiseParameterID, 0.0f);
        setParam (p, P::deckParameterID, 0.0f); setParam (p, P::trackParameterID, 0.0f);
        setParam (p, P::xtalkParameterID, 0.0f);
    };
    // --- Factory preset count: SPEC 5.3h list of 20 + 5.6's 3 ---
    {
        P p; int count = 0;
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.getValueTreeState().getParameter (P::presetParameterID))) count = choice->choices.size();
        std::printf ("factory preset count = %d\n", count);
        check (count == 23, "factory presets == 23 (SPEC 5.3h + 5.6)");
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
    // --- Factory preset values land (SPEC 5.3h rows) ---
    {
        P p; p.prepareToPlay (SR, 512);
        // One warm-up render first: the template's applyPresetIfChanged
        // treats the first block after prepare as a state restore and
        // does not apply the selector (by design), so clear that state
        // before changing the selector.
        long long idx = 0; render (p, 0.05, 1000.0, 0.3, idx);
        setParam (p, P::presetParameterID, 19.0f); // Lo-Fi Reel
        render (p, 0.1, 1000.0, 0.3, idx);
        bool ok = std::abs (getParam (p, P::driveParameterID) - 12.0f) < 0.01f
               && std::abs (getParam (p, P::biasParameterID) + 20.0f) < 0.01f
               && std::abs (getParam (p, P::wowParameterID) - 35.0f) < 0.01f
               && std::abs (getParam (p, P::noiseParameterID) - 20.0f) < 0.01f
               && std::abs (getParam (p, P::speedParameterID) - 0.0f) < 0.01f
               && std::abs (getParam (p, P::printThruParameterID) - 15.0f) < 0.01f
               && std::abs (getParam (p, P::formatParameterID) - 2.0f) < 0.01f;
        check (ok, "preset Lo-Fi Reel applies its SPEC 5.3h values");
        setParam (p, P::presetParameterID, 14.0f); // Hot Print: Cal +9 on 456
        render (p, 0.1, 1000.0, 0.3, idx);
        check (std::abs (getParam (p, P::calParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (p, P::machineParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (p, P::driveParameterID) - 12.0f) < 0.01f, "preset Hot Print sets American Master / Cal +9 / Drive +12 (SPEC 5.3h)");
        setParam (p, P::presetParameterID, 18.0f); // Vintage Cassette-era Demo
        render (p, 0.1, 1000.0, 0.3, idx);
        check (std::abs (getParam (p, P::nrParameterID) - 3.0f) < 0.01f
            && std::abs (getParam (p, P::wowParameterID) - 20.0f) < 0.01f
            && std::abs (getParam (p, P::noiseParameterID) - 25.0f) < 0.01f
            && std::abs (getParam (p, P::machineParameterID) - 4.0f) < 0.01f
            && std::abs (getParam (p, P::tapeParameterID) - 3.0f) < 0.01f, "preset Vintage Cassette-era Demo sets Swiss Tube / 206 / NR Wide / Wow 20 / Noise 25");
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
    // --- A/B linking (SPEC section 5.2a): the A/B GESTURE is shared
    // within the link group, but each receiver performs it on its
    // OWN snapshots. Group C is used here (the 5.1 tests above used
    // groups A and B; the registry is process-wide). ---
    {
        P a, b, g, h;
        a.prepareToPlay (SR, 512); b.prepareToPlay (SR, 512); g.prepareToPlay (SR, 512); h.prepareToPlay (SR, 512);
        // Build snapshots while still unlinked (no events publish).
        // a: A = machine 0 / drive 6, B = machine 2 / drive 10, end on A.
        setCommon (a, 0, 0, 1, 6.0f);
        a.setActiveABSlot (1);
        setParam (a, P::machineParameterID, 2.0f); setParam (a, P::driveParameterID, 10.0f);
        a.setActiveABSlot (0);
        // b: A = machine 0 / drive 3, B = machine 1 / drive 8, end on A.
        setCommon (b, 0, 0, 1, 3.0f);
        b.setActiveABSlot (1);
        setParam (b, P::machineParameterID, 1.0f); setParam (b, P::driveParameterID, 8.0f);
        b.setActiveABSlot (0);
        // g: A = machine 0 / drive 4, B edits machine 2 / drive 9, end ON B.
        setCommon (g, 0, 0, 1, 4.0f);
        g.setActiveABSlot (1);
        setParam (g, P::machineParameterID, 2.0f); setParam (g, P::driveParameterID, 9.0f);
        // h: A = drive 5, B edits drive 7, end on A.
        setCommon (h, 0, 0, 1, 5.0f);
        h.setActiveABSlot (1);
        setParam (h, P::driveParameterID, 7.0f);
        h.setActiveABSlot (0);
        // Join: a/b in group C with Scope Combination; g/h in group C
        // with Scope Power Only (receivers that must NOT follow A/B,
        // and a sender that must NOT publish A/B events).
        setParam (a, P::linkGroupParameterID, 3.0f); setParam (a, P::linkScopeParameterID, 0.0f);
        setParam (b, P::linkGroupParameterID, 3.0f); setParam (b, P::linkScopeParameterID, 0.0f);
        setParam (g, P::linkGroupParameterID, 3.0f); setParam (g, P::linkScopeParameterID, 2.0f);
        setParam (h, P::linkGroupParameterID, 3.0f); setParam (h, P::linkScopeParameterID, 2.0f);
        for (int i = 0; i < 3; ++i) { a.pollLink(); b.pollLink(); g.pollLink(); h.pollLink(); }
        // Power Only sender publishes no A/B event.
        const auto abV0 = a.getLinkABVersion();
        h.setActiveABSlot (1); h.pollLink();
        std::printf ("AB link: version before/after Power Only sender switch = %llu / %llu\n",
                     (unsigned long long) abV0, (unsigned long long) a.getLinkABVersion());
        check (a.getLinkABVersion() == abV0, "AB link: Power Only sender does not publish A/B events");
        h.setActiveABSlot (0); h.pollLink();
        // Slot switch on a: b must switch too, loading its OWN B
        // snapshot (machine 1, drive 8 - NOT a's machine 2 / drive 10).
        a.setActiveABSlot (1);
        a.pollLink(); b.pollLink();
        std::printf ("AB link switch: a slot = %d, b slot = %d, b machine = %.0f, b drive = %.1f (a machine = %.0f, a drive = %.1f)\n",
                     a.getActiveABSlot(), b.getActiveABSlot(), getParam (b, P::machineParameterID),
                     getParam (b, P::driveParameterID), getParam (a, P::machineParameterID), getParam (a, P::driveParameterID));
        check (a.getActiveABSlot() == 1 && b.getActiveABSlot() == 1, "AB link: slot switch follows within the group");
        check (std::abs (getParam (b, P::machineParameterID) - 1.0f) < 0.01f, "AB link: receiver Machine follows its OWN B snapshot");
        check (std::abs (getParam (b, P::driveParameterID) - 8.0f) < 0.01f, "AB link: receiver Drive follows its OWN B snapshot (not the sender's)");
        check (std::abs (getParam (a, P::machineParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (a, P::driveParameterID) - 10.0f) < 0.01f, "AB link: sender keeps its own values (no receiver write-back)");
        // Regression: snapshots captured before joining hold the Off
        // defaults for Link Group/Scope; an A/B slot load must not
        // drop either instance out of its group (SPEC 5.1 setup rule).
        check (std::abs (getParam (a, P::linkGroupParameterID) - 3.0f) < 0.01f
            && std::abs (getParam (b, P::linkGroupParameterID) - 3.0f) < 0.01f
            && std::abs (getParam (b, P::linkScopeParameterID) - 0.0f) < 0.01f, "AB link: slot load preserves Link Group/Scope on sender and receiver");
        // A->B copy on a: b copies its OWN A into its OWN B.
        a.copyABSlotAToB();
        a.pollLink(); b.pollLink();
        auto slotVal = [] (P& p, int slot, const char* id)
        {
            const auto& s = p.getABSlot (slot);
            auto it = s.values.find (id);
            return it != s.values.end() ? it->second : -999.0f;
        };
        std::printf ("AB link copy: a B drive = %.1f | b A drive = %.1f, b B drive = %.1f, b A machine = %.0f, b B machine = %.0f\n",
                     slotVal (a, 1, P::driveParameterID), slotVal (b, 0, P::driveParameterID),
                     slotVal (b, 1, P::driveParameterID), slotVal (b, 0, P::machineParameterID),
                     slotVal (b, 1, P::machineParameterID));
        check (std::abs (slotVal (a, 1, P::driveParameterID) - 6.0f) < 0.01f, "AB link: sender copy puts its own A into its B");
        check (std::abs (slotVal (b, 1, P::driveParameterID) - slotVal (b, 0, P::driveParameterID)) < 0.01f
            && std::abs (slotVal (b, 1, P::driveParameterID) - 3.0f) < 0.01f, "AB link: receiver copy puts its OWN A drive into its B");
        check (std::abs (slotVal (b, 1, P::machineParameterID) - slotVal (b, 0, P::machineParameterID)) < 0.01f, "AB link: receiver copy matches its own A for synced parameters");
        // Switch back to A: b follows; g (Power Only) must NOT follow.
        a.setActiveABSlot (0);
        a.pollLink(); b.pollLink(); g.pollLink();
        std::printf ("AB link switch back: b slot = %d, g slot = %d, g machine = %.0f\n",
                     b.getActiveABSlot(), g.getActiveABSlot(), getParam (g, P::machineParameterID));
        check (b.getActiveABSlot() == 0, "AB link: switch back to A follows within the group");
        check (g.getActiveABSlot() == 1 && std::abs (getParam (g, P::machineParameterID) - 2.0f) < 0.01f, "AB link: Power Only instance does NOT follow A/B events");
        // Events settle: no feedback loop in either version counter.
        const auto vP0 = a.getLinkGroupVersion(); const auto vAB1 = a.getLinkABVersion();
        for (int i = 0; i < 10; ++i) { a.pollLink(); b.pollLink(); g.pollLink(); h.pollLink(); }
        std::printf ("AB link settle: param version %llu -> %llu, AB version %llu -> %llu\n",
                     (unsigned long long) vP0, (unsigned long long) a.getLinkGroupVersion(),
                     (unsigned long long) vAB1, (unsigned long long) a.getLinkABVersion());
        check (a.getLinkGroupVersion() == vP0 && a.getLinkABVersion() == vAB1, "AB link: versions settle (no event / feedback loop)");
    }
    // --- Auto Level (SPEC section 5.2b): model-derived compensation,
    // measured with the reference signal itself (1 kHz sine at
    // -18 dBFS RMS), so the compensated output must land back on the
    // Drive = 0 output within +/-0.5 dB. refreshAutoLevelCompensation
    // is called directly, as the AsyncUpdater path does in real use.
    {
        const double refAmp = std::sqrt (2.0) * std::pow (10.0, -18.0 / 20.0); // -18 dBFS RMS
        auto outDb = [&] (P& p)
        {
            long long idx = 0; auto x = collect (p, 0.4, 0.5, 1000.0, refAmp, idx);
            double sum = 0; for (float v : x) sum += (double) v * v;
            return 20.0 * std::log10 (std::sqrt (sum / (double) x.size()));
        };
        // Baseline: 456 / 15 ips, Drive 0, Auto Level ON -> comp 0.
        P p0; p0.prepareToPlay (SR, 512); setCommon (p0, 0, 0, 1, 0.0f);
        setParam (p0, P::autoLevelParameterID, 1.0f); p0.refreshAutoLevelCompensation();
        const float comp0 = p0.getAutoLevelCompensationDb();
        const double baseDb = outDb (p0);
        std::printf ("Auto Level: comp @456 Drive 0 = %.2f dB, baseline out = %.2f dBFS RMS\n", comp0, baseDb);
        check (std::abs (comp0) < 0.01f, "Auto Level: compensation is 0 dB at Drive 0");
        // 456 at Drive +6 and +12.
        auto compCase = [&] (int tape, float drive, float& compOut)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, tape, 1, drive);
            setParam (p, P::autoLevelParameterID, 1.0f); p.refreshAutoLevelCompensation();
            compOut = p.getAutoLevelCompensationDb();
            return outDb (p);
        };
        float comp456at6 = 0, comp456at12 = 0, compGP9at12 = 0;
        const double out6 = compCase (0, 6.0f, comp456at6);
        const double out12 = compCase (0, 12.0f, comp456at12);
        const double outGP9 = compCase (1, 12.0f, compGP9at12);
        // Per-tape baseline for GP9 (v1.2.0): the SPEC 5.2 definition
        // is a ratio at the SAME settings vs Drive 0, and with the
        // Cal axis a tape's absolute Drive-0 level legitimately
        // shifts (GP9 at Cal +6 runs 3 dB under its +9 standard -
        // that is what alignment means). So GP9 is compared against
        // GP9's own Drive-0 output, not 456's.
        double baseGP9;
        {
            P pg; pg.prepareToPlay (SR, 512); setCommon (pg, 0, 1, 1, 0.0f);
            setParam (pg, P::autoLevelParameterID, 1.0f); pg.refreshAutoLevelCompensation();
            baseGP9 = outDb (pg);
        }
        std::printf ("Auto Level ON: 456 +6 comp = %.2f dB, out err = %+.2f dB | 456 +12 comp = %.2f dB, out err = %+.2f dB | GP9 +12 comp = %.2f dB, out err vs own baseline = %+.2f dB (GP9 Drive-0 baseline %.2f vs 456 %.2f dBFS)\n",
                     comp456at6, out6 - baseDb, comp456at12, out12 - baseDb, compGP9at12, outGP9 - baseGP9, baseGP9, baseDb);
        check (std::abs (out6 - baseDb) <= 0.5, "Auto Level ON: 456 Drive +6 output within +/-0.5 dB of Drive 0");
        check (std::abs (out12 - baseDb) <= 0.5, "Auto Level ON: 456 Drive +12 output within +/-0.5 dB of Drive 0");
        check (std::abs (outGP9 - baseGP9) <= 0.5, "Auto Level ON: GP9 Drive +12 output within +/-0.5 dB of its own Drive 0");
        check (comp456at12 < -3.0f && comp456at12 >= -24.0f, "Auto Level: 456 +12 compensation is a meaningful pull-down inside the clamp");
        // Signed comparison (compensation values are negative):
        // GP9's later saturation lets its level rise closer to the
        // full Drive amount, so its compensation value is the
        // smaller (more negative) of the two. See PROGRESS.md.
        check (compGP9at12 < comp456at12, "Auto Level: GP9 compensation smaller (more negative) than 456 at Drive +12");
        // OFF: the same Drive +12 rises as in v1.0.0 (no compensation).
        P pOff; pOff.prepareToPlay (SR, 512); setCommon (pOff, 0, 0, 1, 12.0f);
        setParam (pOff, P::autoLevelParameterID, 0.0f); pOff.refreshAutoLevelCompensation();
        const double outOff = outDb (pOff);
        std::printf ("Auto Level OFF: 456 +12 out rise vs baseline = %+.2f dB (comp = %.2f dB)\n", outOff - baseDb, pOff.getAutoLevelCompensationDb());
        check (outOff - baseDb > 5.0, "Auto Level OFF: Drive +12 output rises as in v1.0.0");
        // Drive below 0 is NOT boosted: compensation clamps at 0 and
        // the ON output matches the OFF output at Drive -6.
        P pNegOn; pNegOn.prepareToPlay (SR, 512); setCommon (pNegOn, 0, 0, 1, -6.0f);
        setParam (pNegOn, P::autoLevelParameterID, 1.0f); pNegOn.refreshAutoLevelCompensation();
        const float compNeg = pNegOn.getAutoLevelCompensationDb();
        const double outNegOn = outDb (pNegOn);
        P pNegOff; pNegOff.prepareToPlay (SR, 512); setCommon (pNegOff, 0, 0, 1, -6.0f);
        const double outNegOff = outDb (pNegOff);
        std::printf ("Auto Level: comp @Drive -6 = %.2f dB, ON out = %.2f, OFF out = %.2f dBFS RMS\n", compNeg, outNegOn, outNegOff);
        check (std::abs (compNeg) < 0.01f, "Auto Level: compensation clamps to 0 dB for Drive below 0 (no boost)");
        check (std::abs (outNegOn - outNegOff) <= 0.5, "Auto Level: Drive -6 output unchanged by Auto Level");
        // Toggling Auto Level during playback does not click (the
        // compensation gain ramps over ~50 ms).
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 12.0f);
            setParam (p, P::autoLevelParameterID, 0.0f); p.refreshAutoLevelCompensation();
            const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
            long long idx = 0; float prev = 0; double steadyMax = 0, toggleMax = 0; bool havePrev = false;
            auto runBlock = [&] (bool measureSteady, bool measureToggle)
            {
                buf.clear();
                for (int n = 0; n < bs; ++n) { float s = (float) (0.5 * std::sin (2 * 3.141592653589793 * 1000.0 * idx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx; }
                p.processBlock (buf, m);
                for (int n = 0; n < bs; ++n) { float v = buf.getSample (0, n); if (havePrev) { double d = std::abs ((double) v - prev); if (measureSteady) steadyMax = std::max (steadyMax, d); if (measureToggle) toggleMax = std::max (toggleMax, d); } prev = v; havePrev = true; }
            };
            for (int b = 0; b < 60; ++b) runBlock (b >= 50, false);
            setParam (p, P::autoLevelParameterID, 1.0f); p.refreshAutoLevelCompensation();
            for (int b = 0; b < 12; ++b) runBlock (false, true);
            std::printf ("Auto Level toggle: max sample step steady = %.4f, after toggle = %.4f\n", steadyMax, toggleMax);
            // Threshold note: the v1.0 tests' 0.20 absolute bound was
            // calibrated at Drive +6; at Drive +12 the steady-state
            // step itself is ~0.24 (harder saturation, steeper
            // waveform), so the no-click criterion here is relative:
            // the toggle step must stay within 1.5x the steady step
            // (and under a loose 0.30 absolute bound).
            check (toggleMax < 0.30 && toggleMax < steadyMax * 1.5, "Auto Level: toggling during playback does not click");
        }
    }
    // === v1.2.0 TESTS (SPEC section 5.3i) ===
    // --- v1.0.0 state still loads: machine/tape indices keep their
    // v1.0.0 meaning (state is index-based), and a state block saved
    // with the OLD choice indices restores the same indices now
    // that the choice lists have been extended by appending. ---
    {
        P p; p.prepareToPlay (SR, 512);
        setParam (p, P::machineParameterID, 2.0f); // v1.0 "American"
        setParam (p, P::tapeParameterID, 2.0f);    // v1.0 "911"
        juce::MemoryBlock state; p.getStateInformation (state);
        P q; q.prepareToPlay (SR, 512);
        q.setStateInformation (state.getData(), (int) state.getSize());
        std::printf ("state compat: restored machine = %.0f, tape = %.0f\n",
                     getParam (q, P::machineParameterID), getParam (q, P::tapeParameterID));
        check (std::abs (getParam (q, P::machineParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (q, P::tapeParameterID) - 2.0f) < 0.01f, "v1.0.0 state loads with machine/tape indices unchanged");
        int machineChoices = 0, tapeChoices = 0; juce::String machine2, tape3, tape4;
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q.getValueTreeState().getParameter (P::machineParameterID))) { machineChoices = c->choices.size(); machine2 = c->choices[2]; }
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q.getValueTreeState().getParameter (P::tapeParameterID))) { tapeChoices = c->choices.size(); tape3 = c->choices[3]; tape4 = c->choices[4]; }
        std::printf ("choices: machines = %d (index 2 = %s), tapes = %d (3 = %s, 4 = %s)\n",
                     machineChoices, machine2.toRawUTF8(), tapeChoices, tape3.toRawUTF8(), tape4.toRawUTF8());
        check (machineChoices == 7 && machine2 == "American Master", "machine choices: 7 entries, index 2 is American Master (v1.0 American relabelled)");
        check (tapeChoices == 5 && tape3 == "206" && tape4 == "111", "tape choices: 5 entries, appended 206 and 111");
    }
    // --- Hiss ordering by Format: Half < Quarter < Multi ---
    {
        double rms[3]; const int order[3] = { 0, 1, 2 }; // Multi, Half, Quarter
        for (int i = 0; i < 3; ++i)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
            setParam (p, P::noiseParameterID, 50.0f); setParam (p, P::formatParameterID, (float) order[i]);
            long long idx = 0; render (p, 0.3, 1000.0, 0.0, idx); // settle
            auto r = render (p, 0.5, 1000.0, 0.0, idx);
            rms[i] = r.rms;
        }
        std::printf ("hiss RMS @Noise 50: Multi = %.6f, Half = %.6f, Quarter = %.6f\n", rms[0], rms[1], rms[2]);
        check (rms[1] < rms[2] && rms[2] < rms[0], "hiss ordering Half < Quarter < Multi (SPEC 5.3d)");
    }
    // --- NR: hiss reduction in silence (Noise 50) and reference
    // pass-through within +/-0.5 dB at Drive 0 (SPEC 5.3e/i) ---
    {
        auto silenceRms = [&] (int nr)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
            setParam (p, P::noiseParameterID, 50.0f); setParam (p, P::nrParameterID, (float) nr);
            long long idx = 0; render (p, 0.4, 1000.0, 0.0, idx);
            auto r = render (p, 0.5, 1000.0, 0.0, idx);
            return r.rms;
        };
        const double off = silenceRms (0);
        const double redA = 20.0 * std::log10 (off / std::max (1e-9, silenceRms (1)));
        const double redSR = 20.0 * std::log10 (off / std::max (1e-9, silenceRms (2)));
        const double redWide = 20.0 * std::log10 (off / std::max (1e-9, silenceRms (3)));
        std::printf ("NR hiss reduction @Noise 50: NR A = %.1f dB, NR SR = %.1f dB, NR Wide = %.1f dB (off RMS = %.6f)\n",
                     redA, redSR, redWide, off);
        check (redA >= 4.0, "NR A reduces silence hiss by >= 4 dB");
        check (redSR >= 8.0, "NR SR reduces silence hiss by >= 8 dB");
        check (redWide >= 10.0, "NR Wide reduces silence hiss by >= 10 dB");
        // Reference pass-through: 1 kHz at -18 dBFS RMS, Drive 0.
        const double refAmp = std::sqrt (2.0) * std::pow (10.0, -18.0 / 20.0);
        auto refRms = [&] (int nr)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
            setParam (p, P::nrParameterID, (float) nr);
            long long idx = 0; auto x = collect (p, 0.4, 0.5, 1000.0, refAmp, idx);
            double sum = 0; for (float v : x) sum += (double) v * v;
            return std::sqrt (sum / (double) x.size());
        };
        const double base = refRms (0);
        for (int nr = 1; nr <= 3; ++nr)
        {
            const double err = 20.0 * std::log10 (refRms (nr) / base);
            std::printf ("NR pass-through @1kHz -18dBFS: type %d error = %+.2f dB\n", nr, err);
            check (std::abs (err) <= 0.5, "NR encode+decode cancels at the reference level within +/-0.5 dB");
        }
    }
    // --- Cal: +9 raises THD vs +6 on 456, +3 lowers it (SPEC 5.3f) ---
    {
        auto thdCal = [&] (float cal)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 8.0f);
            setParam (p, P::calParameterID, cal);
            return thdOf (p, 1000.0, 0.5);
        };
        const double t3 = thdCal (0.0f), t6 = thdCal (1.0f), t9 = thdCal (2.0f);
        std::printf ("THD @456 Drive +8: Cal +3 = %.4f, +6 = %.4f, +9 = %.4f\n", t3, t6, t9);
        check (t9 > t6, "Cal +9 raises THD vs +6 on 456 at the same Drive");
        check (t3 < t6, "Cal +3 lowers THD vs +6 on 456 at the same Drive");
    }
    // --- EQ Std: 12 kHz gain changes measurably at 15 ips, less
    // at 30 ips (SPEC 5.3f) ---
    {
        auto eqDiff = [&] (int speed)
        {
            P pn; pn.prepareToPlay (SR, 512); setCommon (pn, 0, 0, speed, 0.0f); setParam (pn, P::eqStdParameterID, 0.0f);
            const double gNab = gainAtFreq (pn, 12000.0, 0.25);
            P pi; pi.prepareToPlay (SR, 512); setCommon (pi, 0, 0, speed, 0.0f); setParam (pi, P::eqStdParameterID, 1.0f);
            const double gIec = gainAtFreq (pi, 12000.0, 0.25);
            return std::abs (20.0 * std::log10 (gNab / gIec));
        };
        const double d15 = eqDiff (1), d30 = eqDiff (2);
        std::printf ("EQ Std |NAB-IEC| @12kHz: 15 ips = %.2f dB, 30 ips = %.2f dB\n", d15, d30);
        check (d15 > 0.3, "EQ Std changes 12 kHz gain measurably at 15 ips");
        check (d30 < d15, "EQ Std effect at 12 kHz is smaller at 30 ips than at 15 ips");
    }
    // --- Print-Thru: ghost energy in the 0.7-1.1 s window after a
    // short burst ends, at 100; none at 0 (SPEC 5.3f) ---
    {
        auto ghostRms = [&] (float printPct)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 6.0f);
            setParam (p, P::printThruParameterID, printPct);
            const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
            long long idx = 0; std::vector<float> out;
            const int totalBlocks = (int) std::ceil (1.7 * SR / bs);
            const int burstSamples = (int) (0.3 * SR);
            for (int b = 0; b < totalBlocks; ++b)
            {
                buf.clear();
                for (int n = 0; n < bs; ++n) { const double amp = idx < burstSamples ? 0.5 : 0.0; float s = (float) (amp * std::sin (2 * 3.141592653589793 * 1000.0 * idx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx; }
                p.processBlock (buf, m);
                for (int n = 0; n < bs; ++n) out.push_back (buf.getSample (0, n));
            }
            // Window: 0.7..1.1 s after the burst end (0.3 s), less a
            // small guard for the oversampler latency.
            const int from = (int) ((0.3 + 0.7) * SR), to = (int) ((0.3 + 1.1) * SR);
            double sum = 0; long long cnt = 0;
            for (int n = from; n < to && n < (int) out.size(); ++n) { sum += (double) out[(size_t) n] * out[(size_t) n]; ++cnt; }
            return std::sqrt (sum / (double) std::max<long long> (1, cnt));
        };
        const double g100 = ghostRms (100.0f), g0 = ghostRms (0.0f);
        std::printf ("print-through ghost RMS in 0.7-1.1 s window: Print 100 = %.6f, Print 0 = %.8f\n", g100, g0);
        check (g100 > 0.0005, "Print-Thru 100 produces measurable ghost energy after a burst");
        check (g0 < 0.0001, "Print-Thru 0 produces no ghost");
    }
    // --- Azimuth: +50 splits the channels' 12 kHz gains; 0 is
    // transparent (L/R gains equal) (SPEC 5.3f) ---
    {
        auto gainChannel = [&] (P& p, double freq, double amp, int ch)
        {
            const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
            long long idx = 0; std::vector<float> out;
            const int blocks = (int) std::ceil (0.75 * SR / bs);
            for (int b = 0; b < blocks; ++b)
            {
                buf.clear();
                for (int n = 0; n < bs; ++n) { float s = (float) (amp * std::sin (2 * 3.141592653589793 * freq * idx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx; }
                p.processBlock (buf, m);
                if (b >= blocks / 2) for (int n = 0; n < bs; ++n) out.push_back (buf.getSample (ch, n));
            }
            double sum = 0; for (float v : out) sum += (double) v * v;
            return std::sqrt (sum / (double) out.size()) / (amp / std::sqrt (2.0));
        };
        P p50; p50.prepareToPlay (SR, 512); setCommon (p50, 0, 0, 1, 0.0f); setParam (p50, P::azimuthParameterID, 50.0f);
        const double gL = gainChannel (p50, 12000.0, 0.25, 0);
        P p50b; p50b.prepareToPlay (SR, 512); setCommon (p50b, 0, 0, 1, 0.0f); setParam (p50b, P::azimuthParameterID, 50.0f);
        const double gR = gainChannel (p50b, 12000.0, 0.25, 1);
        std::printf ("Azimuth +50 @12kHz: gain L = %.3f, gain R = %.3f (diff %.2f dB)\n",
                     gL, gR, std::abs (20.0 * std::log10 (gL / gR)));
        check (std::abs (20.0 * std::log10 (gL / gR)) > 1.0, "Azimuth +50 makes the channels' 12 kHz gains differ");
        P p0; p0.prepareToPlay (SR, 512); setCommon (p0, 0, 0, 1, 0.0f);
        const double g0L = gainChannel (p0, 12000.0, 0.25, 0);
        P p0b; p0b.prepareToPlay (SR, 512); setCommon (p0b, 0, 0, 1, 0.0f);
        const double g0R = gainChannel (p0b, 12000.0, 0.25, 1);
        std::printf ("Azimuth 0 @12kHz: gain L = %.3f, gain R = %.3f\n", g0L, g0R);
        check (std::abs (20.0 * std::log10 (g0L / g0R)) < 0.1, "Azimuth 0 is transparent (channels equal)");
    }
    // --- Crosstalk: L-only signal bleeds into R, less in Half
    // than in Multi (SPEC 5.3d) ---
    {
        auto bleedRms = [&] (int format)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
            setParam (p, P::formatParameterID, (float) format);
            const int bs = 512; juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer m;
            long long idx = 0; double sum = 0; long long cnt = 0;
            const int blocks = (int) std::ceil (0.8 * SR / bs);
            for (int b = 0; b < blocks; ++b)
            {
                buf.clear();
                for (int n = 0; n < bs; ++n) { float s = (float) (0.5 * std::sin (2 * 3.141592653589793 * 1000.0 * idx / SR)); buf.setSample (0, n, s); buf.setSample (1, n, 0.0f); ++idx; }
                p.processBlock (buf, m);
                if (b >= blocks / 2) for (int n = 0; n < bs; ++n) { const double v = buf.getSample (1, n); sum += v * v; ++cnt; }
            }
            return std::sqrt (sum / (double) std::max<long long> (1, cnt));
        };
        const double bleedMulti = bleedRms (0), bleedHalf = bleedRms (1);
        std::printf ("crosstalk bleed into R @1kHz: Multi = %.6f, Half = %.6f\n", bleedMulti, bleedHalf);
        check (bleedMulti > 0.0002, "crosstalk: L-only signal measurably bleeds into R (Multi)");
        check (bleedHalf < bleedMulti, "crosstalk: bleed in Half is lower than in Multi");
    }
    // --- All 23 presets apply and produce finite output ---
    {
        P p; p.prepareToPlay (SR, 512);
        long long idx = 0; render (p, 0.05, 1000.0, 0.3, idx); // warm-up (state restore)
        bool allOk = true;
        for (int i = 0; i < 23; ++i)
        {
            setParam (p, P::presetParameterID, (float) i);
            auto r = render (p, 0.15, 1000.0, 0.4, idx);
            if (! r.finite) { allOk = false; std::printf ("preset %d produced non-finite output\n", i); }
        }
        check (allOk, "all 23 factory presets apply and produce finite output");
    }
    // --- SPEC 5.6 preset revisions / additions land ---
    {
        P p; p.prepareToPlay (SR, 512);
        long long idx = 0; render (p, 0.05, 1000.0, 0.3, idx);
        setParam (p, P::presetParameterID, 1.0f); // 50s American Master
        render (p, 0.1, 1000.0, 0.3, idx);
        check (std::abs (getParam (p, P::noiseParameterID) - 12.0f) < 0.01f, "5.6: preset 50s American Master sets Noise 12");
        setParam (p, P::presetParameterID, 20.0f); // Overdub Sync
        render (p, 0.1, 1000.0, 0.3, idx);
        check (std::abs (getParam (p, P::headParameterID) - 1.0f) < 0.01f
            && std::abs (getParam (p, P::noiseParameterID) - 10.0f) < 0.01f
            && std::abs (getParam (p, P::modNoiseParameterID) - 30.0f) < 0.01f
            && std::abs (getParam (p, P::machineParameterID) - 1.0f) < 0.01f, "5.6: preset Overdub Sync sets Head Sync / Noise 10 / Mod 30 / Japanese MTR");
        setParam (p, P::presetParameterID, 21.0f); // 70s Raw Multitrack
        render (p, 0.1, 1000.0, 0.3, idx);
        check (std::abs (getParam (p, P::machineParameterID) - 5.0f) < 0.01f
            && std::abs (getParam (p, P::tapeParameterID) - 3.0f) < 0.01f
            && std::abs (getParam (p, P::noiseParameterID) - 30.0f) < 0.01f
            && std::abs (getParam (p, P::modNoiseParameterID) - 60.0f) < 0.01f
            && std::abs (getParam (p, P::nrParameterID) - 0.0f) < 0.01f, "5.6: preset 70s Raw Multitrack sets American MTR / 206 / Noise 30 / Mod 60 / NR Off");
        setParam (p, P::presetParameterID, 22.0f); // Hot Vocal Print
        render (p, 0.1, 1000.0, 0.3, idx);
        check (std::abs (getParam (p, P::calParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (p, P::driveParameterID) - 14.0f) < 0.01f
            && std::abs (getParam (p, P::machineParameterID) - 2.0f) < 0.01f, "5.6: preset Hot Vocal Print sets American Master / Cal +9 / Drive +14");
    }
    // --- Link Combination (v1.2.0): Format / NR / Cal / EQ Std
    // sync; Print-Thru / Azimuth do NOT (SPEC 5.3d/e/f). Group B
    // is reused with two fresh instances. ---
    {
        P a, b;
        a.prepareToPlay (SR, 512); b.prepareToPlay (SR, 512);
        setParam (a, P::linkGroupParameterID, 2.0f); setParam (a, P::linkScopeParameterID, 0.0f);
        setParam (b, P::linkGroupParameterID, 2.0f); setParam (b, P::linkScopeParameterID, 0.0f);
        for (int i = 0; i < 3; ++i) { a.pollLink(); b.pollLink(); } // join / settle
        setParam (a, P::formatParameterID, 0.0f); setParam (a, P::nrParameterID, 2.0f);
        setParam (a, P::calParameterID, 2.0f); setParam (a, P::eqStdParameterID, 0.0f);
        setParam (a, P::printThruParameterID, 40.0f); setParam (a, P::azimuthParameterID, 30.0f);
        a.pollLink(); b.pollLink();
        std::printf ("link v1.2: b format = %.0f, nr = %.0f, cal = %.0f, eq = %.0f, print = %.1f, azimuth = %.1f\n",
                     getParam (b, P::formatParameterID), getParam (b, P::nrParameterID), getParam (b, P::calParameterID),
                     getParam (b, P::eqStdParameterID), getParam (b, P::printThruParameterID), getParam (b, P::azimuthParameterID));
        check (std::abs (getParam (b, P::formatParameterID) - 0.0f) < 0.01f
            && std::abs (getParam (b, P::nrParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (b, P::calParameterID) - 2.0f) < 0.01f
            && std::abs (getParam (b, P::eqStdParameterID) - 0.0f) < 0.01f, "link Combination syncs Format/NR/Cal/EQ Std");
        check (std::abs (getParam (b, P::printThruParameterID) - 0.0f) < 0.01f
            && std::abs (getParam (b, P::azimuthParameterID) - 0.0f) < 0.01f, "link Combination does NOT sync Print-Thru/Azimuth");
    }
    // === v1.2.0 TESTS (SPEC 5.4: meter + deck crosstalk) ===
    // --- Tape Level meter: rises with signal, falls in silence ---
    {
        P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
        long long idx = 0; render (p, 0.4, 1000.0, 0.5, idx);
        const float lvlSignal = p.getTapeMeterLevelDb();
        render (p, 1.2, 1000.0, 0.0, idx);
        const float lvlSilence = p.getTapeMeterLevelDb();
        std::printf ("meter: level with 1kHz amp 0.5 = %.1f dB, after 1.2 s silence = %.1f dB (peak hold %.1f)\n",
                     lvlSignal, lvlSilence, p.getTapeMeterPeakDb());
        check (lvlSignal > -5.0f, "Tape Level meter rises with signal (post-Drive, pre-saturation)");
        check (lvlSilence < -15.0f, "Tape Level meter falls back in silence (VU release)");
    }
    // --- Deck crosstalk (SPEC 5.4b): instances processed
    // sequentially per block, as the SPEC's test note allows. ---
    {
        auto setupDeck = [&] (P& p, float deck, float track, float xtalk)
        {
            p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
            setParam (p, P::formatParameterID, 0.0f); // Multi
            setParam (p, P::deckParameterID, deck); setParam (p, P::trackParameterID, track);
            setParam (p, P::xtalkParameterID, xtalk);
        };
        auto runDeck = [&] (std::vector<P*> procs, double seconds, double& senderRms, std::vector<double>& outRms)
        {
            const int bs = 512; const int blocks = (int) std::ceil (seconds * SR / bs);
            std::vector<juce::AudioBuffer<float>> bufs (procs.size(), juce::AudioBuffer<float> (2, bs));
            juce::MidiBuffer m; long long idx = 0;
            std::vector<double> sums (procs.size(), 0.0); std::vector<long long> cnts (procs.size(), 0);
            for (int b = 0; b < blocks; ++b)
            {
                for (size_t pi = 0; pi < procs.size(); ++pi)
                {
                    auto& buf = bufs[pi]; buf.clear();
                    if (pi == 0)
                        for (int n = 0; n < bs; ++n) { float s = (float) (0.5 * std::sin (2 * 3.141592653589793 * 1000.0 * (idx + n) / SR)); buf.setSample (0, n, s); buf.setSample (1, n, s); }
                    procs[pi]->processBlock (buf, m);
                    if (b >= blocks / 2)
                        for (int n = 0; n < bs; ++n) { const double v = buf.getSample (0, n); sums[pi] += v * v; ++cnts[pi]; }
                }
                idx += bs;
            }
            senderRms = std::sqrt (sums[0] / (double) std::max<long long> (1, cnts[0]));
            outRms.assign (procs.size(), 0.0);
            for (size_t pi = 0; pi < procs.size(); ++pi) outRms[pi] = std::sqrt (sums[pi] / (double) std::max<long long> (1, cnts[pi]));
        };
        // Scenario 1: Deck A tracks 5 (sender), 6, 7 + Deck B track 6.
        {
            P s, r6, r7, rb;
            setupDeck (s, 1.0f, 5.0f, 100.0f); setupDeck (r6, 1.0f, 6.0f, 100.0f);
            setupDeck (r7, 1.0f, 7.0f, 100.0f); setupDeck (rb, 2.0f, 6.0f, 100.0f);
            double sRms = 0; std::vector<double> rms;
            runDeck ({ &s, &r6, &r7, &rb }, 1.0, sRms, rms);
            const double db6 = 20.0 * std::log10 (rms[1] / sRms);
            const double db7 = 20.0 * std::log10 (rms[2] / sRms);
            const double dbB = 20.0 * std::log10 (std::max (1e-9, rms[3]) / sRms);
            std::printf ("deck xtalk: sender RMS = %.4f | track6 bleed = %.1f dB, track7 bleed = %.1f dB, deck B track6 = %.1f dB\n",
                         sRms, db6, db7, dbB);
            check (db6 > -56.0 && db6 < -42.0, "deck crosstalk: neighbour (+/-1) bleed roughly -48 dB at Xtalk 100 / Multi");
            check (db7 < db6 - 10.0, "deck crosstalk: second neighbour (+/-2) bleeds less than the first (falloff)");
            check (dbB < -90.0, "deck crosstalk: Deck B instance receives nothing from Deck A");
        }
        // Scenario 2: Xtalk 0 - the receiver neither sends nor
        // receives, so its output stays silent.
        {
            P s, r;
            setupDeck (s, 1.0f, 5.0f, 0.0f); setupDeck (r, 1.0f, 6.0f, 0.0f);
            double sRms = 0; std::vector<double> rms;
            runDeck ({ &s, &r }, 0.6, sRms, rms);
            std::printf ("deck xtalk off: receiver RMS = %.8f (sender %.4f)\n", rms[1], sRms);
            check (rms[1] < 1.0e-6, "deck crosstalk: absent (below -90 dB) when Xtalk is 0");
        }
    }
    // === v1.2.0 TESTS (SPEC 5.5: Sync head + Mod Noise) ===
    // --- Sync: at least 3 dB less 12 kHz gain at 15 ips, and the
    // bump peak shifts up (58 -> ~81 Hz) ---
    {
        P pr; pr.prepareToPlay (SR, 512); setCommon (pr, 0, 0, 1, 0.0f);
        const double g12Repro = gainAtFreq (pr, 12000.0, 0.25);
        P ps; ps.prepareToPlay (SR, 512); setCommon (ps, 0, 0, 1, 0.0f); setParam (ps, P::headParameterID, 1.0f);
        const double g12Sync = gainAtFreq (ps, 12000.0, 0.25);
        const double diffDb = 20.0 * std::log10 (g12Repro / g12Sync);
        std::printf ("Sync head @15 ips: 12 kHz gain Repro = %.3f, Sync = %.3f (%.2f dB less)\n", g12Repro, g12Sync, diffDb);
        check (diffDb >= 3.0, "Sync reduces 12 kHz gain by >= 3 dB vs Repro at 15 ips");
        P pb1; pb1.prepareToPlay (SR, 512); setCommon (pb1, 0, 0, 1, 0.0f); setParam (pb1, P::headParameterID, 1.0f);
        const double s58 = gainAtFreq (pb1, 58.0, 0.25);
        P pb2; pb2.prepareToPlay (SR, 512); setCommon (pb2, 0, 0, 1, 0.0f); setParam (pb2, P::headParameterID, 1.0f);
        const double s81 = gainAtFreq (pb2, 81.0, 0.25);
        P pb3; pb3.prepareToPlay (SR, 512); setCommon (pb3, 0, 0, 1, 0.0f);
        const double r58 = gainAtFreq (pb3, 58.0, 0.25);
        P pb4; pb4.prepareToPlay (SR, 512); setCommon (pb4, 0, 0, 1, 0.0f);
        const double r81 = gainAtFreq (pb4, 81.0, 0.25);
        std::printf ("bump peak: Repro gain58 = %.3f, gain81 = %.3f | Sync gain58 = %.3f, gain81 = %.3f\n", r58, r81, s58, s81);
        check (r58 > r81 && s81 > s58, "Sync shifts the head-bump peak upward (58 -> ~81 Hz)");
    }
    // --- Mod Noise: hiss clings to a loud LF tone; no effect at
    // Noise 0 ---
    {
        // Measurement method: a single-frequency DFT probe turned
        // out to be unusable here (a deterministic non-harmonic
        // component in the tone path sits ~20 dB above the per-bin
        // hiss level and masks the ratio). Instead the hiss is
        // isolated exactly: the tone path is deterministic, so
        // subtracting a Noise-0 render of the same tone leaves the
        // pure hiss (with its modulation) as the residual.
        auto renderTone = [&] (float noise, float modNoise)
        {
            P p; p.prepareToPlay (SR, 512); setCommon (p, 0, 0, 1, 0.0f);
            setParam (p, P::noiseParameterID, noise); setParam (p, P::modNoiseParameterID, modNoise);
            long long idx = 0; return collect (p, 0.4, 0.5, 100.0, 0.9, idx);
        };
        auto residualRms = [&] (const std::vector<float>& x, const std::vector<float>& ref)
        {
            double sum = 0; const size_t n = std::min (x.size(), ref.size());
            for (size_t i = 0; i < n; ++i) { const double d = (double) x[i] - ref[i]; sum += d * d; }
            return std::sqrt (sum / (double) std::max<size_t> (1, n));
        };
        const auto xRef = renderTone (0.0f, 0.0f);
        const double h0 = residualRms (renderTone (50.0f, 0.0f), xRef);
        const double h100 = residualRms (renderTone (50.0f, 100.0f), xRef);
        const double liftDb = 20.0 * std::log10 (h100 / std::max (1e-9, h0));
        std::printf ("mod noise: isolated hiss RMS under a loud 100 Hz tone: Mod 0 = %.6f, Mod 100 = %.6f (lift %+.2f dB)\n", h0, h100, liftDb);
        check (liftDb >= 2.0, "Mod Noise 100 / Noise 50 raises hiss during a loud LF tone by >= 2 dB");
        // Noise 0: Mod Noise changes nothing (outputs identical).
        P pa; pa.prepareToPlay (SR, 512); setCommon (pa, 0, 0, 1, 0.0f); setParam (pa, P::modNoiseParameterID, 0.0f);
        long long ia = 0; auto xa = collect (pa, 0.3, 0.4, 100.0, 0.9, ia);
        P pb; pb.prepareToPlay (SR, 512); setCommon (pb, 0, 0, 1, 0.0f); setParam (pb, P::modNoiseParameterID, 100.0f);
        long long ib = 0; auto xb = collect (pb, 0.3, 0.4, 100.0, 0.9, ib);
        double maxDiff = 0; for (size_t n = 0; n < std::min (xa.size(), xb.size()); ++n) maxDiff = std::max (maxDiff, (double) std::abs (xa[n] - xb[n]));
        std::printf ("mod noise @Noise 0: max output difference Mod 100 vs Mod 0 = %.8f\n", maxDiff);
        check (maxDiff < 1.0e-6, "Mod Noise has zero effect when Noise = 0");
    }
    std::printf ("%d checks, %d failures\n", checks, failures);
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
