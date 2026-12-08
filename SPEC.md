# ReviTape - Specification v0.1 (draft)

Status: APPROVED by the user on 2026-12-08 ("おすすめのまま作って" -
proceed as recommended, including all ★ recommendations in section 8:
name ReviTape / code RTAP, machine set Swiss/Japanese/American,
tape set 456/GP9/911, Bias knob in v1.0, no auto-gain, oversampling
fixed at 4x). v1.0.0 source implementation COMPLETED locally on
2026-12-08 (Linux build + DSP tests + UI capture; see PROGRESS.md).
v1.0.0 was then Mac-built (GitHub Actions Run #1, success) and
DAW-confirmed by the user on 2026-12-08. v1.1.0 (section 5.2:
A/B linking + Auto Level option, requested by the user on
2026-12-08) source implementation COMPLETED and verified locally
on 2026-12-08 (Linux build, 68 DSP checks all passing, UI capture;
see PROGRESS.md). The v1.1.0 Mac build and GitHub upload have NOT
been done and wait for a separate user instruction.
v1.2.0 (sections 5.3, 5.4, 5.5 and the 5.6 preset review - the
next build, containing the unreleased v1.1.0 changes) source
implementation COMPLETED and verified locally on 2026-12-08
(Linux build, full DSP test suite, UI capture; see PROGRESS.md).
The v1.2.0 Mac build and GitHub upload have NOT been done and
wait for a separate user instruction.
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

### 5.2 A/B linking and Auto Level (added 2026-12-08, v1.1.0)
Added after the user's DAW check of v1.0.0 (confirmed working on
2026-12-08), at the user's explicit request. Two changes:

(a) A/B comparison joins the link. In v1.0.0 the A/B buttons did
not follow the link because snapshots are not APVTS parameters.
From v1.1.0, when Link Group is not Off and Link Scope is
Combination or All (not Power Only):
- Switching the active slot (A <-> B) on one instance switches
  the active slot on the other instances in the group. Each
  receiver loads its OWN snapshot for that slot, applying its
  parameter values through the scope filter (under Combination,
  only Machine/Tape/Speed/Bias are taken from the snapshot for
  the audio parameters, exactly as with live parameter sync;
  non-synced parameters keep the receiver's own snapshot values).
  This preserves per-instance differences (e.g. Drive) while the
  A/B gesture itself is shared.
- The A->B copy button on one instance performs the A->B copy on
  the other instances in the group as well, again on each
  receiver's OWN snapshots.
- Mechanism: the shared registry carries A/B events (slot switch
  / copy) with their own version counter and origin ID, separate
  from the parameter versions. Applying a linked A/B event must
  not re-publish it (same origin/guard rule as parameters), and
  parameter changes caused by loading a snapshot on a receiver
  must not be re-published as new linked parameter changes.
- Tests: two instances in group A, Scope=Combination, with
  different Drive values stored in their A and B snapshots -
  switching slot on one switches the other, the receiver's
  Machine follows its own B snapshot and its Drive follows its
  own B snapshot (not the sender's); A->B copy on one copies on
  the other (receiver's B then equals receiver's A for the
  synced parameters); Scope=Power Only instances do NOT follow
  A/B events; no event loop (versions settle).

(b) Auto Level (drive compensation), as an option.
The user noted that raising Drive raises the output level, and
asked for an optional function that lowers the output by the
amount Drive raised it, acknowledging the increase is not purely
proportional because tape saturation compresses.
- New parameter: Auto Level ON/OFF, default OFF. It is a normal
  parameter (stored in state, included in A/B snapshots and in
  user presets; under link Scope=All it syncs like other
  parameters, under Combination it does NOT sync, like Drive).
- When ON, a compensation gain is applied after the tape stage
  (before Mix/Output; Output remains a manual trim on top).
  The compensation is MODEL-BASED and static per setting, not a
  dynamic loudness follower: no pumping, no dependence on the
  actual programme material.
- Derivation: the compensation (dB) is measured from the DSP
  model itself. At prepare time and whenever Machine / Tape /
  Speed / Bias / Drive changes, run a reference signal (1 kHz
  sine at -18 dBFS RMS) through a scratch copy of the tape stage
  at the current settings and at Drive = 0 dB with the same
  other settings, measure the output RMS ratio, and set
  compensation = -(that ratio in dB). This automatically
  accounts for the saturation compression of each tape type
  (e.g. at Drive +12 the level rise is well below +12 dB, and
  GP9 rises less than 456). The scratch measurement runs off the
  audio thread (or in prepareToPlay / a background update), and
  the compensation gain is smoothed over about 50 ms when it
  changes so toggling or Drive moves do not click.
- Reference level is fixed at -18 dBFS RMS, 1 kHz. Compensation
  is therefore exact for that reference and approximate for
  real material (level- and spectrum-dependent); this limitation
  is stated in the README. Clamp compensation to [-24, 0] dB.
- GUI: an Auto Level toggle placed near the Drive / Output
  controls. Layout budget re-verified.
- Tests: with Auto Level ON, a 1 kHz sine at -18 dBFS RMS
  measures an output RMS within +/-0.5 dB of the Drive = 0 dB
  output for Drive +6 and +12 on 456 / 15 ips and for Drive +12
  on GP9 / 15 ips (GP9 compensation smaller than 456 at the same
  Drive); with Auto Level OFF the same signals rise as in
  v1.0.0; compensation is 0 dB at Drive 0; toggling Auto Level
  while a signal plays produces no click (max sample step
  within the usual threshold); Drive below 0 dB is NOT boosted
  (compensation clamps at 0 dB - Auto Level only pulls down).

Version for these changes: 1.1.0.

### 5.3 Era / Format / NR expansion and curated presets (added 2026-12-08, v1.2.0)
Added at the user's request on 2026-12-08, before v1.1.0 was ever
built. The next build is therefore v1.2.0 and contains 5.1, 5.2
and 5.3 together (v1.1.0 is an unreleased internal step).
User's requirements: (1) factory presets must be historically
coherent combinations (no anachronisms), organised as
recommendations by use, era and region; (2) if machines are
better distinguished by era and use (multitrack vs mastering),
add machines; (3) if tapes are better expanded era-aligned, add
tapes; (4) hidden/internal parameters that would add realism to
the presets should be surfaced as adjustable parameters.

Design decisions taken (documented here, user delegated the
judgement):
(a) There is NO separate Era selector. Era is carried by the
machine identity instead: an independent Era axis would create
incoherent combinations by design (e.g. "50s electronics" on a
90s transport), while era-specific machines keep every axis
meaningful. The era of each machine is stated in its table row.
(b) Machines expand from 3 to 7. STATE COMPATIBILITY: the v1.0.0
enum values keep their meaning - 0 Swiss (= Swiss MTR below),
1 Japanese (= Japanese MTR), 2 American (= American Master).
New machines are appended as 3-6.
  0 Swiss MTR - Studer A80/A800 type, 1970s-80s, multitrack.
    (v1.0.0 "Swiss", parameter values unchanged.)
  1 Japanese MTR - Otari MTR-90 type, 1980s, multitrack.
    (v1.0.0 "Japanese", unchanged.)
  2 American Master - Ampex ATR-102 type, late 1970s, mastering.
    (v1.0.0 "American", unchanged - the ATR-102 is a mastering
    deck, so this also corrects the v1.0 labelling.)
  3 American Tube - Ampex 300/350 type, 1950s, tube electronics:
    highest asymmetry colour, most electronics noise, softest HF,
    least stable transport of the set.
  4 Swiss Tube - Studer J37/C37 type, 1960s, tube: strong colour
    but tidier than American Tube, moderate noise and HF.
  5 American MTR - Ampex MM1200 type, 1970s, multitrack:
    electronics presence like American Master, stability and
    noise of a 70s multitrack transport.
  6 Swiss Modern - Studer A827 type, 1990s: cleanest electronics,
    lowest noise, most extended HF, tightest transport.
  Each machine is a row in the existing tables (asym, noise,
  wow stability, bump freq/gain factors, rec emphasis, net HF
  loss factors), extrapolated consistently from the v1.0.0 rows:
  tube rows raise asym/noise/HF loss, the modern row lowers them.
  GUI: Machine becomes a dropdown (7 entries no longer fit a
  segmented switch).
(c) Tapes expand from 3 to 5, appended for state compatibility
  (0=456, 1=GP9, 2=911 unchanged):
  3 Tape 206 - Scotch 206 type, late 1960s-70s, +3 operating
    level: saturates earlier than 456, a little more hiss.
  4 Tape 111 - Scotch 111 type, 1950s, +0 operating level:
    saturates earliest, most hiss, HF saturates much earlier.
  Knee values follow the operating levels (111 lowest, then 206,
  then 456/911, then GP9 highest). GUI: Tape becomes a dropdown.
(d) Format parameter (new): Multi (2-inch multitrack) /
  Half (1/2-inch 2-track) / Quarter (1/4-inch 2-track),
  default Half. Affects ONLY what track width physically
  affects: hiss level (relative noise multiplier: Multi 1.6,
  Quarter 1.25, Half 0.55), head-bump gain factor (Multi 1.15,
  Half 1.0, Quarter 0.9), and L/R crosstalk on the wet path
  (low-passed bleed: Multi about -52 dB, Quarter about -60 dB,
  Half about -70 dB). It does NOT change the saturation knee
  (flux density is width-independent). Format is part of the
  link Combination scope.
(e) NR parameter (new): Off / Dolby A type / Dolby SR type /
  dbx type, default Off. Structural compander modelling:
  encode runs on the input BEFORE the tape stage, decode runs
  AFTER the tape stage (after wow/hiss), so tape saturation and
  hiss sit between encode and decode exactly as on a real chain.
  - Dolby A type: 4-band compander (bands split approx.
    80 Hz / 3 kHz / 9 kHz), gentle low-level lift on encode and
    the inverse on decode, action limited to low-level signals
    (approx. 10 dB of hiss reduction in silence).
  - Dolby SR type: same framework, wider action range and an
    additional sliding HF band behaviour approximated by a
    level-dependent HF shelf in the encode/decode pair
    (approx. 20 dB of hiss reduction in silence, cleaner).
  - dbx type: wideband 2:1 RMS compander with HF pre-emphasis
    on encode and de-emphasis on decode (approx. 25+ dB hiss
    reduction in silence, strongest breathing/mistracking).
  At the reference level (-18 dBFS RMS, 1 kHz) encode/decode
  must cancel to within +/-0.5 dB with NR on and Drive 0.
  Mistracking artefacts are expected to EMERGE from saturation
  between encode and decode; do not add fake artefacts.
  NR is part of the link Combination scope. Trademark note:
  "Dolby" and "dbx" are trademarks - the GUI labels use
  "NR A", "NR SR" and "NR Wide" instead (A = the 1966 4-band
  professional system type, SR = the 1986 spectral system type,
  Wide = the wideband compander type). The internal spec keeps
  the real names for clarity only.
(f) Surfaced hidden parameters (new, all default to neutral):
  - Cal: +3 / +6 / +9 selector, default +6. Operating level:
    offset = Cal - tape's standard level, applied as extra
    drive into the saturation stage only (not overall gain).
    Running a tape hotter than its standard (e.g. 456 at +9)
    saturates earlier, exactly as in a studio alignment.
  - EQ Std: NAB / IEC switch, default IEC. Regional repro-EQ
    flavour: small documented offsets to the repro shelf and
    bump per speed (largest at 7.5 and 15 ips, minimal at 30).
  - Print-Thru: knob 0-100 %, default 0. Post-print ghost: the
    wet signal reappears once, low-passed, about 0.9 s later,
    at a level from about -70 dB (low settings) to about
    -45 dB (100 %). Post-print only: pre-print would need about
    a second of lookahead latency and is out of scope (stated
    in README). At 0 the path is bypassed completely.
  - Azimuth: knob -50 to +50, default 0. Misalignment: opposite
    HF shelf offsets for L and R plus a tiny inter-channel
    delay (max about 15 microseconds). At 0, fully transparent.
  All four are stored in state, included in A/B snapshots and
  user presets. Cal and EQ Std belong to the link Combination
  scope; Print-Thru and Azimuth do NOT (per-instance tweaks,
  like Wow/Noise).
(g) Signal flow becomes:
  in -> NR encode (if NR on) -> [existing tape chain: record EQ
  -> saturation (Cal offset applied to its drive) -> repro EQ
  (EQ Std offsets, Format bump factor) -> wow/flutter -> hiss
  (Format noise factor)] -> crosstalk (Format) -> print-through
  add -> azimuth (in the tape chain's output path) -> NR decode
  (if NR on) -> Auto Level compensation -> Mix -> Output.
  (Azimuth sits on the wet path before decode; if implementation
  order needs a small deviation, document it in PROGRESS.md.)
(h) Factory presets are REPLACED by the curated list below
  (section 6 list is superseded for v1.2.0). 20 presets:
  era/region recommendations first, then use-case presets.
  Every combination is era-coherent: tape existed by the
  machine's era, NR existed by then, format matches the use.
  Fields: Machine / Tape / Format / Speed / NR / EQ / Cal /
  Drive and notable extras (defaults unless stated: Bias 0,
  Wow 0, Noise 0, Print 0, Azimuth 0, Mix 100, Auto Level off).
  1. Init - Swiss MTR / 456 / Half / 15 / Off / IEC / +6 / Drive 0
  2. 50s American Master - American Tube / 111 / Quarter / 15 /
     Off / NAB / +3 / Drive +6
  3. 60s British Tube - Swiss Tube / 206 / Multi / 15 / Off /
     IEC / +3 / Drive +7
  4. 70s US Rock Multitrack - American MTR / 456 / Multi / 15 /
     NR A / NAB / +6 / Drive +10
  5. 70s Euro Multitrack - Swiss MTR / 911 / Multi / 15 /
     NR A / IEC / +6 / Drive +9
  6. 70s US Master - American Master / 456 / Half / 15 / Off /
     NAB / +6 / Drive +7
  7. 80s Japanese Pop Multitrack - Japanese MTR / 456 / Multi /
     15 / NR A / NAB / +6 / Drive +8
  8. 80s dbx Multitrack - Japanese MTR / 456 / Multi / 15 /
     NR Wide / NAB / +6 / Drive +9
  9. Late 80s Master SR - Swiss MTR / 456 / Half / 30 /
     NR SR / IEC / +6 / Drive +5
  10. 90s Clean Master - Swiss Modern / GP9 / Half / 30 /
      NR SR / IEC / +9 / Drive +4
  11. 90s Hot Multitrack - Swiss Modern / GP9 / Multi / 15 /
      NR SR / NAB / +9 / Drive +13
  12. Euro Modern Master - Swiss Modern / 911 / Half / 30 /
      Off / IEC / +6 / Drive +5
  13. Master Glue - Swiss MTR / 456 / Half / 30 / Off / IEC /
      +6 / Drive +4
  14. Warm Bus - Swiss MTR / 456 / Half / 15 / Off / IEC / +6 /
      Drive +8
  15. Hot Print - American Master / 456 / Half / 15 / Off /
      NAB / +9 / Drive +12 (Cal +9 on a +6 tape = printed hot
      by alignment, the studio way)
  16. Punchy Drums - American MTR / 456 / Multi / 15 / NR A /
      NAB / +6 / Drive +12
  17. Bass Weight - American Master / 911 / Half / 15 / Off /
      IEC / +6 / Drive +10
  18. Acoustic Natural - Japanese MTR / 911 / Half / 30 / Off /
      IEC / +6 / Drive +3
  19. Vintage Cassette-era Demo - Swiss Tube / 206 / Quarter /
      7.5 / NR Wide / IEC / +3 / Drive +9, Wow 20, Noise 25
      (a home-demo feel on open reel, dbx-era colour)
  20. Lo-Fi Reel - Swiss MTR / 456 / Quarter / 7.5 / Off /
      IEC / +6 / Drive +12, Bias -20, Wow 35, Noise 20,
      Print-Thru 15
  Factory presets set the new axes (Machine/Tape/Format/NR/EQ/
  Cal) and, as before, do not touch Link Group/Scope. As in
  v1.0.0, presets reset Bias/Wow/Noise to the listed values and
  leave Mix/Output alone except where listed.
(i) Tests (in addition to all previous): v1.0.0 state still
  loads (machine/tape indices unchanged in meaning); hiss RMS
  ordering Half < Quarter < Multi at the same settings; NR on
  reduces silence hiss RMS by at least 4 dB (A), 8 dB (SR),
  10 dB (Wide) with Noise at 50, and passes the -18 dBFS
  reference within +/-0.5 dB at Drive 0; Cal +9 on 456 raises
  THD vs Cal +6 at the same Drive, Cal +3 lowers it; EQ Std
  changes the 12 kHz gain measurably at 15 ips and less at
  30 ips; Print-Thru at 100 produces a measurable ghost after
  a burst (energy in the 0.7-1.1 s window after a short burst
  ends, absent at Print 0); Azimuth at +50 reduces one
  channel's 12 kHz gain relative to the other and Azimuth 0 is
  transparent; crosstalk: a signal in L only appears in R at a
  lower level in Multi than in Half; all 20 presets apply
  without NaN and produce finite output; link Combination now
  also syncs Format/NR/Cal/EQ Std and does not sync
  Print-Thru/Azimuth.
(j) GUI: Machine and Tape become dropdowns; new rows for
  Format (segmented), NR (dropdown or segmented Off/A/SR/Wide
  labelled NR A / NR SR / NR Wide), Cal (segmented +3/+6/+9),
  EQ Std (NAB/IEC switch), and knobs Print-Thru and Azimuth.
  Window will grow; choose the size by the layout budget and
  verify arithmetically and by capture, as before.

Version for these changes: 1.2.0 (includes the unreleased
1.1.0 changes of sections 5.1/5.2).

### 5.4 Tape level meter and inter-track (deck) crosstalk (added 2026-12-08, v1.2.0)
Added at the user's request on 2026-12-08, while 5.3 was being
implemented. Both features belong to v1.2.0.

(a) Tape Level meter (GUI only, no audio parameter):
- Shows the level actually hitting the tape: post-Drive (and
  post NR encode when NR is on), pre-saturation, max of L/R,
  with VU-like ballistics (fast attack, slow release) plus a
  peak-hold tick.
- Calibration: 0 on the meter = the selected Cal reference
  level for the selected tape (i.e. the level that writes the
  tape's standard flux). Scale approx. -30 to +12 dB.
- Guide (drawn on the meter, values from the tape table):
  a "sweet zone" band from -6 to the tape's recommended peak
  ceiling, and a ceiling marker at the tape's approx. 3% THD
  (MOL) point above reference: 111 about +5 dB, 206 about +8,
  456/911 about +11, GP9 about +13 (guide values for the
  model, documented as such in README). Above the ceiling the
  bar turns red; inside the sweet zone green; between, amber.
  A short text hint under the meter states the recommended
  practice for the selected tape (e.g. "peaks to +3, ceiling
  +11").
- CPU: the meter is peak/RMS bookkeeping on samples that are
  already computed, plus a ~12 Hz GUI repaint. Negligible
  (well under 1% of the tape stage cost). No extra audio
  processing.
(b) Deck crosstalk (inter-instance, multitrack):
- New routing parameters (like Link Group, these are routing
  identity: stored in state, NOT in A/B snapshots, NOT changed
  by any preset):
  - Deck: Off / A / B / C / D, default Off. Identifies which
    multitrack machine the instance belongs to (two MTRs =
    two deck letters).
  - Track: Off / 1-24, default Off. The track number this
    instance represents on that deck.
- New character parameter Xtalk: knob 0-100 %, default 0.
  100 % = the realistic worst-case limit for adjacent-track
  crosstalk: about -48 dB for the immediate neighbours
  (Track +/-1) and about -70 dB for Track +/-2, low-passed
  (crosstalk is band-limited; use approx. 6 kHz LP). The
  amount maps linearly in dB from off (0 %) through about
  -96 dB (1 %) to the limit values at 100 %. Base levels are
  scaled by Format: Multi x1.0 (the values above), Quarter
  x0.7, Half x0.5 (2-track formats have wider guard bands).
  Xtalk IS included in A/B snapshots and user presets (it is
  a character setting, like Print-Thru); factory presets do
  not change it.
- Mechanism: the shared process-local registry (same pattern
  as the link feature) carries, per (deck, track), a rolling
  copy of each active instance's post-tape-stage stereo signal
  (post saturation/EQ/wow/hiss, pre Mix/Output - the signal
  that is "on the tape"). A receiver sums the contributions of
  its neighbour tracks (same deck only), scales and low-passes
  them, and adds the result to its own wet path (before NR
  decode, alongside the Format L/R crosstalk). Exchange is
  block-based: a receiver uses the neighbours' previous block,
  so the bleed is delayed by up to one audio block - inaudible
  at these levels and documented in README. If two instances
  claim the same (deck, track), the later-registered one wins
  the slot (documented; no error).
- Same accepted limitations as the link feature: same plugin,
  same DAW process only. When Deck or Track is Off, or Xtalk
  is 0, the instance neither sends nor receives (zero cost
  beyond a flag check).
- Tests: two instances on Deck A tracks 5 and 6, Xtalk 100,
  Format Multi: a signal present only in track 5's instance
  appears in track 6's output at roughly -48 dB (accept
  -42 to -56 dB given the LP and measurement method); with
  Xtalk 0 or Deck Off it is absent (below -90 dB); an instance
  on Deck B track 6 receives nothing from Deck A; track 7
  receives track 5 at a lower level than track 6 does
  (second-neighbour falloff); mono compatibility: the test
  harness may run instances in one process sequentially per
  block to emulate the shared registry.
- GUI: a Deck row with Deck dropdown (Off/A/B/C/D), Track
  dropdown (Off/1-24) and the Xtalk knob; the Tape Level meter
  sits near the Drive knob. Window grows again per the layout
  budget.

### 5.5 Sync head mode and modulation noise (added 2026-12-08, v1.2.0)
Approved by the user on 2026-12-08 (assistant's realism
suggestions, accepted for v1.2.0).

(a) Head parameter: Repro / Sync switch, default Repro.
  Sync = playback from the record head, as during multitrack
  overdubbing: noticeably duller. Modelled as documented
  offsets on the repro path: additional HF loss (shelf,
  approx. -5 dB at 12 kHz at 15 ips, -7 dB at 7.5, -3 dB at
  30), head-bump gain x0.8 and bump frequency x1.4 (wider
  record-head gap), applied on top of the machine/speed
  tables. Head is part of the link Combination scope, stored
  in state, in A/B snapshots and user presets. All factory
  presets stay on Repro (final playback); Sync is a working
  state the user selects manually.
(b) Mod Noise knob: 0-100 %, default 0. Modulation noise:
  the hiss is no longer constant - its level is modulated by
  the wet signal's low-frequency-weighted envelope, so noise
  audibly clings to loud material (up to about +6 dB of hiss
  lift at 100 % under a loud low-frequency tone). Effective
  only when Noise > 0 (it modulates the hiss; with Noise at 0
  there is nothing to modulate). Implementation: envelope
  follower on the post-saturation signal (low-passed approx.
  200 Hz), hiss gain = base x (1 + depth x env). Per-instance
  (like Noise), NOT in Combination scope; in A/B snapshots and
  user presets. Factory presets: Lo-Fi Reel sets Mod Noise 25,
  all others 0.
(c) Tests: Sync at 15 ips reduces 12 kHz gain by at least
  3 dB vs Repro at identical settings and shifts the measured
  bump peak upward; Mod Noise 100 with Noise 50 raises the
  hiss RMS during a loud 100 Hz tone by at least 2 dB vs the
  same tone with Mod Noise 0, and changes nothing when
  Noise is 0 (silence stays silent apart from the tone itself:
  compare hiss-band energy, or simply verify output equals
  the Mod Noise 0 output when Noise = 0).
(d) GUI: Head as a small Repro/Sync switch near Format;
  Mod Noise as a knob next to Noise.

### 5.6 Factory preset review for the 5.4/5.5 additions (2026-12-08, v1.2.0)
The user asked for the preset list to be reviewed in light of
the added elements, and for new presets where they earn their
place. Deck/Track and the meter do not affect presets (routing
and display). Sync and Mod Noise do:
(a) Revisions to the 5.3 list (all other fields unchanged):
  - Preset 2 (50s American Master): Noise 12 - the hiss of a
    +0 tape is part of the era sound.
  - Preset 3 (60s British Tube): Noise 8.
  - Presets 4, 5, 7, 16 (NR A multitrack era presets):
    Noise 10, Mod Noise 30 - with NR the hiss sits low but is
    still alive and breathes with the material.
  - Preset 8 (NR Wide multitrack): Noise 6, Mod Noise 20
    (wideband NR leaves the floor quieter still).
  - Preset 11 (90s Hot Multitrack): Noise 6, Mod Noise 20.
  - Preset 19 (Vintage Demo): Mod Noise 30 (Noise already 25).
  - Preset 20 (Lo-Fi Reel): Mod Noise 25 as set in 5.5.
  - Mastering presets (6, 9, 10, 12-15, 17, 18) keep Noise 0:
    a quiet floor is the point of a master preset.
(b) New presets (factory list becomes 23):
  21. Overdub Sync - Japanese MTR / 456 / Multi / 15 / NR A /
      NAB / +6 / Drive +8, Head Sync, Noise 10, Mod Noise 30.
      The one preset that showcases Sync: how the already
      recorded tracks sound while you overdub against them.
  22. 70s Raw Multitrack - American MTR / 206 / Multi / 15 /
      Off / NAB / +3 / Drive +9, Noise 30, Mod Noise 60.
      Pre-NR multitrack: prominent hiss that clings to loud
      material - the modulation-noise showcase, and an
      era-coherent combination (206 at +3, no NR, 1970s).
  23. Hot Vocal Print - American Master / 456 / Half / 15 /
      Off / NAB / +9 / Drive +14. A use-case preset: a vocal
      printed hot by alignment and drive together.
(c) The preset test in 5.3(i) now covers all 23 presets.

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
