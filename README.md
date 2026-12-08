# ReviTape

<!-- One-paragraph description. No trademark product names in the
     product name or GUI; a hardware model may be mentioned here and
     in the SPEC as "in the style of ..." only. -->
Analog tape saturator in the style of classic studio tape machines, combining recorder, tape formulation and tape speed models.

<!-- Feature bullets: keep the standard ones, add this plugin's. -->
- ON/OFF with a ~40 ms crossfade (DSP keeps running while bypassed)
- Seven recorder models spanning the 1950s to the 1990s, each
  carrying its era with it (no separate era switch - the machine
  IS the era): Swiss MTR, Japanese MTR, American Master,
  American Tube (1950s), Swiss Tube (1960s), American MTR and
  Swiss Modern (1990s). Five tape formulations (456 / GP9 / 911 /
  206 / 111) and three tape speeds (7.5 / 15 / 30 ips), combined
  freely
- Format (Multi / Half / Quarter): the track-width axis. It
  changes only what track width physically changes - hiss level,
  head-bump amount and L/R crosstalk - never the saturation point
- Noise reduction (Off / NR A / NR SR / NR Wide): a structural
  compander pair - encode before the tape stage, decode after it -
  so tape hiss sits between the pair and is reduced, and the
  mistracking colour of a real chain emerges from the saturation
  in between rather than being faked
- Cal (+3 / +6 / +9): the alignment level. Running a tape hotter
  than its standard level (e.g. 456 at +9) saturates it earlier,
  exactly as in a studio alignment
- EQ Std (NAB / IEC): regional reproduction-EQ flavour, most
  audible at 7.5 and 15 ips
- Print-Thru (0-100 %): the post-print ghost - the signal
  reappears once, low-passed, about 0.9 s later (about -70 dB at
  low settings, about -45 dB at full). Post-print only: pre-print
  would need about a second of lookahead latency, so it is not
  modelled
- Azimuth (-50..+50): misalignment colour - opposite HF shelf
  offsets for L and R plus a tiny inter-channel delay; fully
  transparent at 0
- Head (Repro / Sync): Sync plays back from the record head,
  as when overdubbing - duller top end (about -5 dB at 12 kHz
  at 15 ips) and the head bump moves up in frequency
- Mod Noise (0-100 %): modulation noise - the hiss level
  follows the low-frequency weight of the signal itself (up to
  about +6 dB of hiss lift under a loud bass tone at full).
  Only audible while Noise is above 0
- Tape Level meter: shows the level hitting the tape (after
  Drive, before saturation) against the selected tape's own
  alignment reference (0 dB). The green band is the sweet zone
  (up to the tape's recommended peak level), the red band
  starts at the tape's approximate 3 % distortion ceiling
  (111: +5, 206: +8, 456/911: +11, GP9: +13 dB over
  reference). Peaks inside the green band print clean; pushing
  into the red is where the tape audibly saturates
- Deck crosstalk: give instances the same Deck (A-D) and
  different Track numbers (1-24) and neighbouring tracks bleed
  into each other, as on a multitrack deck (adjacent track
  about -48 dB at Xtalk 100 %, second neighbour about
  -70 dB, low-passed). The Xtalk knob scales the amount.
  Limitations: the bleed arrives one processing block late,
  and - like instance linking - it only works between
  instances in the same process (same DAW session)
- Drive, Bias, Wow/Flutter and Noise controls; the tape section
  (EQ + saturation) runs at a fixed 4x oversampling, with the
  latency reported to the host
- Instance linking: instances in the same Link Group (A / B / C)
  sync settings and the internal ON/OFF, with Link Scope
  Combination / All / Power Only. Linking works only between
  instances of this plugin running in the same process (same DAW
  session); it does not extend across separate DAW processes or
  to other plugins.
- A/B comparison joins the link (v1.1.0): with Link Scope
  Combination or All, switching the A/B slot or pressing the
  A->B copy button on one instance performs the same gesture on
  the other instances in the group - each on its OWN snapshots,
  so per-instance differences (e.g. Drive) are preserved.
- Auto Level option (v1.1.0): when ON, a compensation gain after
  the tape stage pulls the output back down by the amount Drive
  raised it. The compensation is measured from the DSP model
  itself (1 kHz sine at -18 dBFS RMS), so it accounts for each
  tape's saturation compression; it is exact for that reference
  signal and approximate for real material (whose level and
  spectrum differ). It only ever pulls down (never boosts).
- 23 factory presets: era/region recommendations (50s American
  Master, 70s US Rock Multitrack, 90s Clean Master and more) plus
  use-case presets (Master Glue, Punchy Drums, Lo-Fi Reel,
  Overdub Sync, 70s Raw Multitrack, Hot Vocal Print...),
  every one an era-coherent combination. User preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in
  the DAW project)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.2.0 source implemented and verified locally on Linux (DSP tests, UI capture). v1.0.0 was Mac-built and DAW-confirmed by the user; v1.1.0 was never released (its changes are included in v1.2.0), and the v1.2.0 Mac build has not been run yet - it waits for a separate instruction. See SPEC.md and PROGRESS.md.

## 手順

### 1. Actions でビルドを実行する

- ファイルをアップロード（main ブランチへの push）すると自動でビルドが始まります
- 手動実行は、リポジトリの **Actions** タブ →「Build macOS plugin」→「Run workflow」

### 2. 成果物をダウンロードする

1. Actions タブで完了した実行（run）を開きます
2. ページ下部の **Artifacts** から `ReviTape-macOS` をダウンロードします（要GitHubログイン）
3. zip を展開すると、中に次の2つが入っています
   - `ReviTape.vst3`
   - `ReviTape.component`

### 3. Mac にインストールする

| ファイル | コピー先 |
|---|---|
| `ReviTape.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `ReviTape.component` | `~/Library/Audio/Plug-Ins/Components/` |

すでに古い版が入っている場合は、先に古い版を削除してからコピーしてください。

### 4. 隔離属性を外す（未署名ビルドのため必要）

そのままコピー＆ペーストで使えます。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ReviTape.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"ReviTape.component"
```

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時にスキャンされます）。すでに起動していた場合はプラグインの再スキャンを実行してください
2. エフェクト一覧に **ReviTape**（keiso 製）が表示されれば成功です
3. ReviTape が表示され、音が出ること。Machine / Tape / Speed の組み合わせで音色が変わること、Drive を上げると飽和が増えること、Bias で歪みと高域が連動して変わること、Wow/Flutter と Noise は 0 % で無効なこと、プリセット23種と A/B 比較が使えることを確認してください
4. v1.2.0 の追加分：Machine（7種）と Tape（5種）のドロップダウン、Format / NR / Cal / EQ Std の各軸、Print-Thru と Azimuth のノブが効くこと。NR を入れると Noise のヒスが下がること、Cal +9 で 456 が早く飽和すること。Head を Sync にすると高域が鈍ること、Mod Noise は Noise を上げた状態で低音の大きい素材にかけるとヒスが連動すること、Tape Level メーターが Drive に追従し、テープごとの推奨ゾーン（緑）と天井（赤）が切り替わること。Deck / Track を揃えた2つのインスタンスで Xtalk を上げると隣接トラックの漏れが聞こえること。あわせて v1.1.0 分：Auto Level を ON にすると Drive を上げても出力レベルがほぼ戻ること（基準信号で実測したモデル補償なので、素材によっては近似になります）。リンクした2つのインスタンスで、片方の A/B 切替と A→B コピーがもう片方にも（各自のスナップショットに対して）効くことも確認してください

## Changelog

### v1.2.0

- Machines expanded 3 -> 7 (Swiss MTR / Japanese MTR / American Master keep their v1.0.0 indices and values; American Tube, Swiss Tube, American MTR and Swiss Modern appended - the machine carries its era, there is no separate era switch) and tapes 3 -> 5 (206 and 111 appended). Machine and Tape are now dropdowns.
- New Format axis (Multi / Half / Quarter): hiss level, head-bump amount and L/R crosstalk follow the track width; the saturation point does not change.
- New NR axis (Off / NR A / NR SR / NR Wide): structural encode/decode compander pair around the tape stage; hiss reduction and mistracking emerge from the model.
- New surfaced parameters: Cal (+3/+6/+9 alignment), EQ Std (NAB/IEC), Print-Thru (post-print ghost only) and Azimuth (misalignment colour), all stored in presets / A/B snapshots; Format / NR / Cal / EQ Std join the link Combination scope.
- New Head switch (Repro / Sync): Sync playback from the record head - extra HF loss and a shifted head bump. New Mod Noise knob: the hiss level is modulated by the signal's low-frequency envelope.
- New Tape Level meter: post-Drive / pre-saturation level against the selected tape's alignment reference, with a per-tape sweet zone and 3 % distortion ceiling guide.
- New Deck crosstalk (Deck A-D / Track 1-24 / Xtalk knob): neighbouring-track bleed between instances in the same process, one block late, about -48 dB (adjacent) / -70 dB (second neighbour) at full.
- Factory presets replaced by 23 curated, era-coherent presets organised by era, region and use (including Overdub Sync, 70s Raw Multitrack and Hot Vocal Print).
- Includes the unreleased v1.1.0 changes below.

### v1.1.0 (unreleased, included in v1.2.0)

- A/B comparison now follows instance linking (Link Scope Combination / All): slot switches and A->B copies propagate within the group, applied to each instance's own snapshots.
- New Auto Level option: model-measured Drive compensation (1 kHz / -18 dBFS RMS reference, pull-down only, clamped to -24..0 dB), applied after the tape stage with ~50 ms smoothing.

### v1.0.0

- First release. Machine (Swiss / Japanese / American) x tape (456 / GP9 / 911) x speed (7.5 / 15 / 30 ips) combination tape saturator with Drive / Bias / Wow-Flutter / Noise, 4x oversampled tape section, 14 factory presets, user presets and A/B comparison.

## Licence

AGPLv3. See LICENSE.
