# ReviTape

<!-- One-paragraph description. No trademark product names in the
     product name or GUI; a hardware model may be mentioned here and
     in the SPEC as "in the style of ..." only. -->
Analog tape saturator in the style of classic studio tape machines, combining recorder, tape formulation and tape speed models.

<!-- Feature bullets: keep the standard ones, add this plugin's. -->
- ON/OFF with a ~40 ms crossfade (DSP keeps running while bypassed)
- Three recorder models (Swiss / Japanese / American), three tape
  formulations (456 / GP9 / 911) and three tape speeds
  (7.5 / 15 / 30 ips), combined freely
- Drive, Bias, Wow/Flutter and Noise controls; the tape section
  (EQ + saturation) runs at a fixed 4x oversampling, with the
  latency reported to the host
- Instance linking: instances in the same Link Group (A / B / C)
  sync settings and the internal ON/OFF, with Link Scope
  Combination / All / Power Only. Linking works only between
  instances of this plugin running in the same process (same DAW
  session); it does not extend across separate DAW processes or
  to other plugins.
- 14 factory presets, user preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in the
  DAW project)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.0.0 source implemented and verified locally on Linux (DSP tests, UI capture). Mac build not yet run - it waits for a separate instruction. See SPEC.md and PROGRESS.md.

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
3. ReviTape が表示され、音が出ること。Machine / Tape / Speed の組み合わせで音色が変わること、Drive を上げると飽和が増えること、Bias で歪みと高域が連動して変わること、Wow/Flutter と Noise は 0 % で無効なこと、プリセット14種と A/B 比較が使えることを確認してください

## Changelog

### v1.0.0

- First release. Machine (Swiss / Japanese / American) x tape (456 / GP9 / 911) x speed (7.5 / 15 / 30 ips) combination tape saturator with Drive / Bias / Wow-Flutter / Noise, 4x oversampled tape section, 14 factory presets, user presets and A/B comparison.

## Licence

AGPLv3. See LICENSE.
