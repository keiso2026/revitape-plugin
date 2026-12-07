# ReviTape - Specification v0.1 (draft)

Status: APPROVED by the user on 2026-12-08 ("おすすめのまま作って" -
proceed as recommended, including all ★ recommendations in section 8:
name ReviTape / code RTAP, machine set Swiss/Japanese/American,
tape set 456/GP9/911, Bias knob in v1.0, no auto-gain, oversampling
fixed at 4x). v1.0.0 source implementation COMPLETED locally on
2026-12-08 (Linux build + DSP tests + UI capture; see PROGRESS.md).
The Mac build has NOT started and waits for a separate user
instruction. GitHub upload has NOT been done either.
Scope decided by the user on 2026-12-03: machine x tape x speed
combination model. The Sony PCM-3348-style digital mode is NOT in
this specification (separate future candidate, see section 9).
Date: 2026-12-03

## 1. Basic Information
- Name (proposed): ReviTape
- Series: new tape series, standalone. Sits alongside ReviVerb
  (reverbs) and ReviComp (compressors); it is an effect, not a
  member of either series.
- Type: Analog tape saturator modelled as the combination of
  recorder (machine) x tape formulation x tape speed x calibration.
  The product name and GUI do NOT use "Studer", "Otari", "Ampex",
  "Sony" or any tape brand name (trademarks); those machines and
  tapes are the sonic models only, mentioned only in this internal
  specification. This is a behavioural / character model based on
  published specifications and known tendencies, NOT a measured
  circuit / transport clone of any specific unit. Individual units
  vary with alignment and condition; the model captures the type,
  not one serial number.
- Vendor: keiso (internal metadata only. GUI shows the plugin name only)
- Manufacturer code: Keis (unchanged) / Plugin code: RTAP (proposed)
- Formats: VST3 / AU / Standalone, JUCE 8.0.10, GitHub Actions
  (macos-15-intel; if that runner fails to start, do not re-queue
  the same runner indefinitely)
- Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later,
  fixed in both CMakeLists.txt (before project()) and the workflow;
  verified with vtool after the build. An empty/unparseable vtool
  result counts as unverified, not passed.
- Universal binary (do not switch to Intel-only)
- Bundle ID (proposed): com.keiso.revitape
- Repository (proposed): keiso2026/revitape-plugin (Public, needed
  for free GitHub Actions builds)
- Version display: small version label in the bottom-right corner
  of the GUI, taken from the project version definition
  (no hard-coded copy)
- Licence: AGPLv3 from the start (LICENSE file and README licence
  section, same as all other keiso plugins)

## 2. The combination model (core of this plugin)

The tape sound is treated as a product of four factors. Changing
any one of them changes the parameter set of the DSP stages in
section 4; the user does not adjust the underlying curves directly.

### 2.1 Machine (recorder) - 3 types (proposed)
Determines: head-bump frequency and amount, high-frequency
reproduction loss, record/replay electronics colour, wow/flutter
stability, electronics noise floor.

| Machine | Model (internal only) | Character in the model |
|---|---|---|
| Swiss | Studer A80 / A800 type | Very stable transport (wow/flutter about 0.04% class). Head bump around 40-70 Hz at 15 ips, gentle HF roll-off, clean and full. The reference setting. |
| Japanese | Otari MTR-90 type | Flatter, wider response, stable transport, more neutral / modern than Swiss. Slightly higher repro-electronics noise tendency is modelled only when Noise is turned up. |
| American | Ampex ATR-102 type | Electronics have more presence; midrange weight / grip. Slightly stronger electronics colouration than the other two at the same drive. |

### 2.2 Tape (formulation) - 3 types (proposed)
Determines: saturation point (where the knee sits), how distortion
rises above it, compression softness, hiss level relative to signal.

| Tape | Model (internal only) | Character in the model |
|---|---|---|
| 456 | Ampex 456 type (+6 tape) | The studio standard for decades. Reference fluxivity 355 nWb/m at +6 cal, about 10 dB below the 3% THD point, so it stays clean at normal levels and saturates softly and warmly when pushed. Moderate saturation, forgiving. |
| GP9 | Ampex GP9 type (+9 tape) | Higher output formulation. Saturates later than 456 at the same level: cleaner, more headroom, saturation only when driven deliberately. |
| 911 | BASF / RTM SM911 type (+6 tape) | European standard. Similar operating level to 456 but a slightly different distortion rise and HF saturation behaviour; a little leaner / tidier than 456 in this model. |

### 2.3 Speed - 3 settings
Determines: head-bump position, HF response, saturation of high
frequencies, wow/flutter audibility.

| Speed | Character in the model |
|---|---|
| 30 ips | Flattest. Head bump moves down out of the musical range, HF extends, least tape compression. Clean mastering setting. |
| 15 ips | Head bump sits in a musical position (machine-dependent), HF gently rounds off, moderate saturation. The default and most used setting. |
| 7.5 ips | Head bump higher / stronger, HF loss larger, thicker and darker, wow/flutter most audible. Lo-fi / weight setting. |

### 2.4 Calibration (internal, not a user knob in v1.0 - proposed)
Each tape type carries its standard operating level (+6 for 456
and 911, +9 for GP9). Drive (section 5) is defined relative to
that level, so switching tape changes how much headroom the same
Drive value meets. A separate Cal knob is a decision point
(section 8) and is NOT in the v1.0 draft.

## 3. What is NOT modelled
- Print-through, dropouts, edge damage, sticky-shed and other
  degradation / fault behaviour.
- Mechanical transport sounds (reel noise, button clicks).
- Per-track differences of a multitrack headstack (this plugin is
  a stereo / mono bus effect, not a 24-track simulation).
- Full magnetic hysteresis physics. A simplified hysteresis-style
  saturation (stateful soft clip with a short memory) is used;
  it reproduces the soft, level-dependent compression behaviour,
  not the measured B-H loop of a specific tape.
- Dolby / noise reduction systems.

## 4. Signal flow / DSP
```
Audio in
  -> Input gain (Drive)
  -> Record EQ (machine x speed pre-emphasis, inside oversampling)
  -> Tape saturation (simplified hysteresis-style stateful soft
     clip; knee and distortion rise set by tape type x calibration;
     HF saturates earlier than LF, amount set by speed)
  -> Reproduction EQ (head bump + HF loss, machine x speed)
  -> Wow / Flutter (very short modulated delay, machine stability
     x speed; amount is a user knob, default 0)
  -> Hiss (tape-type noise, only when Noise knob is above 0;
     default 0)
  -> Mix (dry/wet, default 100 %)
  -> Output trim -> Audio out
```
- Oversampling: the EQ + saturation section runs at 4x
  oversampling in v1.0 (proposed; 4x/8x switch is a decision
  point). Tape saturation generates strong harmonics, so
  oversampling only the distortion stage at 2x (the ReviComp
  approach) is not sufficient here; the whole tape section is
  oversampled. Latency introduced by the oversampler is reported
  to the host, not hidden.
- Wow/flutter is implemented outside the oversampled section as a
  modulated fractional delay of a few ms maximum. At amount 0 the
  delay is bypassed completely (no comb colouration).
- Hiss is generated outside the audio thread's critical path
  concerns (simple filtered noise generator), is not recorded
  into anything, and stops when the plugin is bypassed... except
  that DSP keeps running during the OFF crossfade per the common
  rule; hiss follows the same crossfade.
- Stereo: stereo in / stereo out, saturation processed per
  channel with the same state model; a small amount of
  inter-channel behaviour is NOT modelled in v1.0 (channels are
  independent, like two tracks of the same machine).
  Mono in is handled as dual-mono through the same path.
- Sample rates: 44.1 kHz to 192 kHz (coefficients / oversampling
  recomputed per rate).
- Denormal protection included.
- ON/OFF: about 40 ms crossfade, DSP keeps running while
  bypassed (common rule for all keiso plugins).
- Parameter smoothing: Drive / Bias / Mix / Output smoothed over
  a few ms so moving them while playing does not click.
  Machine / Tape / Speed switching crossfades briefly (about
  20 ms) to avoid a click when the EQ set changes.

## 5. Parameters
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Machine | Swiss / Japanese / American | Swiss | Switch, see 2.1 |
| Tape | 456 / GP9 / 911 | 456 | Switch, see 2.2 |
| Speed | 7.5 / 15 / 30 ips | 15 ips | Switch, see 2.3 |
| Drive | -12 to +24 dB | 0 dB | Level into the tape relative to the tape's operating level. 0 dB = clean reference; saturation grows above about +6 dB depending on tape type |
| Bias | -50 to +50 (relative) | 0 | Proposed, see decision point 4. Under-bias (negative): more distortion, brighter but rougher. Over-bias (positive): smoother, more HF loss. Affects the saturation stage and HF response together, as on a real machine |
| Wow/Flutter | 0-100 % | 0 % | Amount knob, default OFF in effect. Machine x speed set the rate and base depth; the knob scales it |
| Noise | 0-100 % | 0 % | Tape hiss amount, default OFF in effect. Tape type sets the base level |
| Mix | 0-100 % | 100 % | Parallel tape colour when lowered |
| Output | -24 to +24 dB | 0 dB | Trim. No auto-gain in v1.0 draft (decision point 5) |
| ON/OFF | - | ON | About 40 ms crossfade |

Not in v1.0 (draft): separate Cal level knob, Tone knob (the
machine x tape x speed combination IS the tone control), Dolby,
external sidechain (not applicable to this effect).

### 5.1 Instance linking (added 2026-12-08, user decision)
Added after the original approval, at the user's explicit request
("ReviTape v1.0 にリンク機能を入れて"), before source
implementation finished. Scope of v1.0 linking:
- Link Group parameter: Off / A / B / C, default Off. Per-instance
  parameter, stored in the plugin state, so groups survive DAW
  project save/load. Only instances in the same group link.
- Link Scope parameter: Combination / All / Power Only, default
  Combination. Per-instance parameter, stored in the state.
  - Combination: Machine, Tape, Speed and Bias sync within the
    group, AND the internal ON/OFF syncs within the group.
    Drive, Mix, Output and Wow/Noise stay per-instance.
  - All: every parameter except Link Group / Link Scope syncs
    within the group (including Drive, Mix, Output, Wow, Noise,
    ON/OFF and preset-driven parameter values).
  - Power Only: only the internal ON/OFF syncs within the group.
- Mechanism: process-local shared registry (shared singleton in
  the plugin binary). Each instance registers with a unique ID;
  a parameter change publishes (group, parameter, value, version,
  origin ID) and other instances in the group poll on the message
  thread (timer, about 50-100 ms) and apply changes through the
  normal host-notifying parameter path, so automation display
  and project saving stay correct. Origin ID + version prevent
  feedback loops. No file IO and no network; nothing is shared
  between different plugin types, between separate DAW processes,
  or between projects running in separate processes. This is a
  known and accepted limitation of v1.0 (the user's environment
  is Studio One + VST3, one process); cross-process IPC is out
  of scope.
- The linked ON/OFF is the plugin's internal ON/OFF (about 40 ms
  crossfade), NOT the host's bypass button, which a plugin
  cannot control.
- Factory presets do not change Link Group / Link Scope (same
  rule as Mix/Output handling in other keiso plugins: presets
  set the sound, not the routing/linking setup). Actually
  applying a preset on one instance under Scope=All publishes
  the resulting parameter values, which is the intended way to
  push a preset to the group.
- GUI: a Link row with the Group segmented switch
  (Off / A / B / C) and a Scope selector. Layout budget must be
  re-verified with this row included.
- Tests (in addition to section 11): two processor instances in
  one process, both in group A with Scope=Combination - changing
  Machine/Tape/Speed/Bias and ON/OFF on one appears on the other
  and Drive does NOT change; with Scope=All, Drive/Mix/Output
  also follow; with Scope=Power Only, only ON/OFF follows; an
  instance in group B and an instance with group Off are
  unaffected; no feedback loop (values settle, version stops
  advancing).

## 6. Presets (10 or more from v1.0 - standing user rule)
Factory presets, applied only on selection (Drive values are
starting points to be fixed at implementation):
1. Init - Swiss / 456 / 15 ips, Drive 0 dB, Bias 0, W/F 0, Noise 0
2. Master Glue - Swiss / 456 / 30 ips, Drive +4 dB
3. Warm Bus - Swiss / 456 / 15 ips, Drive +8 dB
4. Hot Print - Swiss / 456 / 15 ips, Drive +14 dB (printed hot on purpose)
5. Clean Master - Japanese / GP9 / 30 ips, Drive +3 dB
6. Bright Pop - Japanese / GP9 / 15 ips, Drive +6 dB
7. Vocal Tape - Japanese / 456 / 15 ips, Drive +7 dB
8. Punchy Drums - American / 456 / 15 ips, Drive +12 dB
9. Bass Weight - American / 911 / 15 ips, Drive +10 dB
10. Acoustic Natural - Japanese / 911 / 30 ips, Drive +3 dB
11. Rock Master - American / GP9 / 15 ips, Drive +9 dB
12. Half Speed Weight - Swiss / 911 / 7.5 ips, Drive +10 dB, Wow/Flutter 15 %
13. Lo-Fi Reel - Swiss / 456 / 7.5 ips, Drive +12 dB, Bias -20, Wow/Flutter 35 %, Noise 20 %
14. Subtle Console Bus - American / GP9 / 30 ips, Drive +2 dB, Mix 70 %

Plus the standard features (standing user rule, 2026-12-03):
- User presets: save current settings under a user-given name,
  shown in the same preset menu below a separator as
  "User: <name>", with save / delete. Stored as one JSON file per
  preset in the user's application data folder under
  keiso/ReviTape/User Presets. No file IO on the audio thread.
- A/B comparison: two snapshots A and B, edits auto-kept in the
  selected side, one-button toggle, A->B copy button, contents
  stored in the plugin state so they survive DAW project
  save/load.

## 7. GUI (draft)
```
        ReviTape                            [ ON/OFF ]
        Preset [________ v]   [A] [->] [B]

        Machine [ Swiss | Japanese | American ]
        Tape    [  456  |   GP9    |   911    ]
        Speed   [ 7.5 | 15 | 30 ] ips

        [ Drive ] [ Bias ] [ Wow/Flutter ] [ Noise ]
        [ Mix ]   [ Output ]
                                            v1.0.0
```
- Title: "ReviTape" only (no developer name, no machine or tape
  brand names).
- Machine / Tape / Speed are segmented switches, not knobs, so
  the combination stays readable at a glance - the combination
  is the identity of this plugin.
- Window size to be fixed at implementation and verified
  arithmetically so nothing overflows (FM Synth lesson).
- A small level meter (in/out) is a candidate; if it does not
  fit the layout budget it is dropped in v1.0 rather than
  crowding the panel (decision point 6 is about oversampling,
  the meter is an implementation-time layout decision and is
  noted here only).

## 8. Decision points for the user (with recommendations)
1. Name and code: "ReviTape" / RTAP?
   ★ Recommended: YES. "Revi" prefix matches ReviVerb / ReviComp,
   "Tape" is generic (no trademark), RTAP does not clash with
   existing codes (RC76 / RC2A / RCDS / RV24 / RVRM / RVQR /
   RV48 / SPlt / Smex / Haas / SFMS / SADS / Trgn / Trsy).
2. Machine set: Swiss / Japanese / American, 3 types?
   ★ Recommended: YES, include American (ATR type) from v1.0.
   Swiss x Japanese alone would cover the user's question, but
   the American type is only a third parameter set on the same
   stages, and it is the natural partner for the 456 tape.
3. Tape set: 456 / GP9 / 911, 3 types?
   ★ Recommended: YES. They separate cleanly by operating level
   (+6 / +9 / +6) and saturation behaviour. Adding more
   formulations (250, 900, etc.) is a v1.1 candidate once these
   three are verified in the DAW.
4. Bias knob in v1.0?
   ★ Recommended: YES, as one relative knob (-50 to +50,
   default 0). Bias is the single most "tape machine" adjustment
   there is, it changes distortion and HF together in a way no
   other knob here does, and it is cheap to implement (it
   offsets the saturation knee and the HF loss together).
5. Auto-gain (level matching when Drive is raised)?
   ★ Recommended: NO auto-gain in v1.0; manual Output only.
   Tape colour is level-dependent, and auto-gain that moves
   with Drive makes the saturation behaviour harder to learn
   and to A/B. The A/B function already covers comparison.
   Auto-gain is a v1.1 candidate if the DAW check asks for it.
6. Oversampling: fixed 4x, or a 4x / 8x HQ switch?
   ★ Recommended: fixed 4x in v1.0. At 4x the aliasing of the
   tape stage is already well suppressed for typical Drive
   levels, CPU stays predictable, and there is no quality
   switch to test in two states. 8x HQ is a v1.1 candidate.

Approving this spec as-is means approving the ★ recommendations
above. Any point can be changed individually.

## 9. Out of scope / future candidates
- PCM-3348-style "early DASH digital" mode: the user asked about
  it on 2026-12-03 and chose the machine x tape x speed spec
  first. It is a different kind of colour (16-bit quantisation,
  steep linear-phase digital filter around 21.7 kHz, hard
  clipping) and does not belong inside the tape signal flow.
  Candidate for a separate plugin or a later separate mode,
  decided when the user asks.
- Additional tape formulations and machines (v1.1 candidates).
- Cal level knob (v1.1 candidate, see 2.4).

## 10. Confirmed / standing rules applied in this draft
1. No trademark names in the product name or GUI; real machines
   and tapes are sonic models only.
2. Standard features from the start: 10+ factory presets, user
   presets, A/B comparison with A->B copy, ON/OFF about 40 ms
   crossfade with DSP running while bypassed, Mix default
   100 %, small version display from the project definition.
3. Build does NOT start on this draft alone; it starts only
   after the user approves the specification. The Mac build may
   still wait for a separate instruction, following the pattern
   of ReviComp 2A / DS.

## 11. Verification before delivery
- Linux local build first (VST3 / Standalone) as a code check only.
- DSP sanity checks: at Drive 0 dB the output is close to
  unity apart from the selected combination's EQ; saturation
  (THD) rises with Drive and rises earlier on 456 / 911 than on
  GP9 at the same Drive; head bump frequency moves down from
  7.5 to 15 to 30 ips and its amount follows the machine table;
  HF loss is largest at 7.5 ips and smallest at 30 ips; Bias
  negative increases THD and Bias positive increases HF loss;
  Wow/Flutter at 0 % is bit-transparent in the delay path;
  Noise at 0 % adds nothing; switching Machine / Tape / Speed
  does not click; bypass is dry-only; no divergence / NaN;
  aliasing check at 4x oversampling with a high Drive setting
  (in-band alias products measurably lower than without
  oversampling).
- GUI layout budget verified arithmetically before the Mac build.
- Mac build on GitHub Actions; vtool minos reported separately
  for Intel and Apple Silicon. An empty result is reported as
  unverified, not passed.
- Artifact confirmed to contain VST3 and AU before delivery.
- DAW check by the user is still required after delivery; do not
  call the plugin finished before that confirmation.
