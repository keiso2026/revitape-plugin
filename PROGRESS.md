# ReviTape - Progress

## 2026-12-03
- SPEC v0.1 draft created (machine x tape x speed combination model).
  PCM-3348-style digital mode excluded from this spec (future candidate).

## 2026-12-08
- User approved SPEC v0.1 with "おすすめのまま作って": all section 8
  recommendations decided - name ReviTape / code RTAP, machines
  Swiss/Japanese/American, tapes 456/GP9/911, Bias knob in v1.0,
  NO auto-gain, oversampling fixed at 4x.
- v1.0.0 source implementation started from the shared template
  (~/workspace/vst-template, based on ReviComp 2A v1.0.1). Template
  contents copied in without overwriting SPEC.md; copied
  SPEC-template.md / TEMPLATE-NOTES.md deleted; all placeholders
  replaced (verified: grep for '__' outside SPEC.md returns nothing).
- GitHub upload and Mac build are NOT started; they wait for a
  separate user instruction.

### Implementation notes / interpretation differences (kept minimal)
1. Preset values (SPEC section 6): a preset sets Machine/Tape/Speed/
   Drive as listed, and also sets Bias / Wow-Flutter / Noise to 0 when
   the SPEC does not list them. Reason: otherwise switching from
   Lo-Fi Reel (Wow 35 / Noise 20) to e.g. Master Glue would leave
   wow and hiss behind, which contradicts the listed character of
   each preset. Mix / Output are untouched except where the SPEC
   lists them (Subtle Console Bus: Mix 70), per the template
   convention.
2. Output range: the template's shared Output parameter tops out at
   +12 dB; SPEC section 5 says -24..+24 dB, so the upper limit was
   widened to +24 dB in createParameterLayout (one line).
3. Saturation: simplified hysteresis per SPEC section 3 - a stateful
   tanh soft clip with a short (~0.05 ms) signal memory, applied
   separately to an LF path and an HF path split at 2.5 kHz; the HF
   path uses a lower knee (factor by speed, and 0.90x for 911) so HF
   saturates earlier, as SPEC section 4 requires. The 911 "different
   distortion rise" of SPEC 2.2 is expressed as a slightly lower knee
   (1.04 vs 456's 1.10) plus the harder HF knee.
4. Record EQ / reproduction EQ split: the record EQ is a high shelf
   (emphasis by machine x speed). The reproduction high shelf is set
   to -(emphasis + net HF loss + bias loss), so the NET response is
   exactly the intended HF loss, while HF still hits the saturation
   stage harder before it. Head bump is a separate peaking filter in
   the reproduction stage.
5. Test thresholds chosen where SPEC section 11 is qualitative
   (recorded here per the task instructions): near-unity at Drive 0
   = gain 0.85..1.15 at 1 kHz; head bump present = bump-frequency
   gain at least 1.02x the 1 kHz gain; switching click = max sample
   step after switching < 0.20 absolute and < 3.2x the steady-state
   step; aliasing = 15 kHz alias magnitude (11 kHz input, Drive
   +18 dB) at least 2x (-6 dB) lower with 4x oversampling than
   without; hiss audible = silence RMS > 0.0008 at Noise 60.
6. Wow/flutter "transparent at 0" is verified numerically by
   correlation: with Wow 0 the output of a 100 Hz sine correlates
   > 0.98 with the input at exactly the reported oversampler
   latency (the delay path adds nothing); at Wow 100 the
   correlation measurably drops.

## 2026-12-08 (amendment, same day)
- SPEC AMENDMENT by explicit user decision ("ReviTape v1.0 に
  リンク機能を入れて"): instance LINK feature added to v1.0 as
  SPEC section 5.1 and implemented in this source.
  - New parameters: Link Group (Off/A/B/C, default Off) and Link
    Scope (Combination/All/Power Only, default Combination).
    Factory presets do not change either parameter.
  - Combination syncs Machine/Tape/Speed/Bias + internal ON/OFF;
    All syncs every parameter except Link Group/Scope (so applying
    a preset on one instance propagates its values); Power Only
    syncs only the internal ON/OFF. The linked ON/OFF is the
    plugin's internal ON/OFF (~40 ms crossfade), not the host
    bypass.
  - Mechanism: process-local shared registry
    (juce::SharedResourcePointer<LinkSharedState>, Source/
    LinkRegistry.h). Unique instance IDs; publish carries
    (group, parameter values, version, origin ID); instances poll
    from the editor timer (15 Hz, ~66 ms, inside the SPEC's
    50-100 ms window) and apply through the host-notifying APVTS
    path. Origin + version prevent feedback loops (verified by
    test: version stops advancing once settled).
  - Accepted v1.0 limitation (per SPEC 5.1): linking works only
    between instances of this plugin in the same process. No file
    IO, no network, no cross-process IPC; nothing is shared with
    other plugin types or other DAW processes.
  - GUI gained a Link row (Group Off/A/B/C segmented switch +
    Scope combo); the layout budget in PluginEditor.cpp was
    redone for the 680x560 window including this row.
  - Poll/publish runs on the message thread in real use; the
    headless tests call pollLink() directly on the test thread,
    which exercises the same code path.

## 2026-12-08 - Local verification results (Linux)
- Build: VST3 + Standalone + test harness + capture tool all built
  successfully (Release). Artefacts under build/ReviTape_artefacts/.
- DSP tests: 46 checks, 0 failures - ALL CHECKS PASSED.
  Key measured values (48 kHz):
  - Bypass: max difference vs dry input = 0.00000000 (exact).
  - Reported oversampler latency = 4 samples.
  - Gain at 1 kHz, Drive 0 (Swiss/456/15 ips) = 0.9994.
  - THD (1 kHz, amp 0.5): Drive 0 = 0.0129, Drive +12 = 0.1241.
    At Drive +12 by tape: 456 = 0.1241, GP9 = 0.0768, 911 = 0.1340
    (456 and 911 saturate earlier than the +9 GP9, as specified).
  - Head bump ratio vs 1 kHz: 7.5 ips @105 Hz = 1.426,
    15 ips @58 Hz = 1.302, 30 ips @30 Hz = 1.097; peak moves down
    with speed (105 Hz wins at 7.5, 30 Hz wins at 30); Japanese
    bump ratio 1.146 < Swiss 1.302 at 15 ips (machine table).
  - HF response at 12 kHz rel 1 kHz: 7.5 ips = -4.62 dB,
    15 ips = -1.18 dB, 30 ips = +0.60 dB (loss largest at 7.5,
    smallest at 30; the small +0.60 dB at 30 ips is the record
    shelf's transition region, net loss there is only 0.6 dB).
  - Bias: THD at Drive +8 rises 0.0662 (bias 0) -> 0.1214
    (bias -50); gain at 12 kHz falls 0.873 (bias 0) -> 0.676
    (bias +50).
  - Wow/flutter (DFT-phase delay spread over 1 s at 100 Hz):
    0 % = 0.000 samples (delay perfectly steady = transparent),
    100 % = 10.239 samples of wander.
  - Noise: silence RMS = 0.00000000 at Noise 0 (exact),
    0.002286 at Noise 60.
  - Switching Machine+Tape+Speed mid-stream: max sample step
    0.1259 vs steady-state 0.1254 (no click).
  - Aliasing (11 kHz in, Drive +18, alias at 15 kHz): 0.000112
    with 4x oversampling vs 0.133377 without = 61.5 dB lower.
  - Extremes (Drive +24, Bias -50, Wow/Noise 100, 7.5 ips):
    finite, peak 1.628.
  - Link (SPEC 5.1): Combination synced Machine/Tape/Speed/Bias
    and ON/OFF to the second instance, Drive stayed 0.0 (not
    synced); All synced Drive 18 / Mix 55 / Output -6; Power Only
    synced ON/OFF only (Machine unchanged); group B and group Off
    instances unaffected; factory preset left Link Group/Scope
    untouched; registry version stable at 5 across 10 extra poll
    pairs (no feedback loop).
- Bugs found by the tests and fixed during this verification:
  1. DC offset on silence (0.005 RMS): the HF saturation path used
     a zero-compensation scaled from the LF path instead of its
     own knee * tanh(asym / its own knee). Fixed per path; silence
     is now exactly 0.
  2. Test-harness bug (template generic bypass test): the
     reference length 4800 was not a whole number of 512-sample
     blocks, so the render helper read past the reference buffer
     (maxDiff garbage 0.609). Changed to 5120 in this project.
  3. Two test-side issues, not plugin bugs: the template applies a
     preset selector change only from the second block after
     prepare (first block = state restore), so preset tests now
     warm up with one render first; the wow correlation test was
     replaced by the DFT-phase delay-spread method above because
     fixed-lag correlation is swamped by EQ phase at low
     frequencies.
- UI capture: ui-capture.png rendered at 680x560 (2x = 1360x1120)
  and visually checked - title, preset row with A / ">" / B,
  Machine/Tape/Speed segmented rows, Link row (Off/A/B/C + Scope
  "Combination"), Drive/Bias/Wow-Flutter/Noise knobs, Mix/Output
  knobs and the v1.0.0 label all fit with no overflow, overlap
  or clipped labels.
- Final state: v1.0.0 source implementation COMPLETE and verified
  locally. GitHub upload NOT done, Mac build NOT started - both
  wait for a separate user instruction. DAW check by the user is
  still required after a Mac build.
