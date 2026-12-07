# ReviChip 89

<!-- One-paragraph description. No trademark product names in the
     product name or GUI; a hardware model may be mentioned here and
     in the SPEC as "in the style of ..." only. -->
A 3-voice polyphonic instrument modelling the SN76489 programmable
sound generator: three 50 % duty square tone channels whose pitch
comes from a 10-bit divider (f = Clock / (32 x N), so pitch bend,
vibrato and glide step through divider values), 4-bit attenuators
(2 dB steps) driven by an added ADSR whose output can keep the
2 dB stair-stepping (Env Steps), and an LFSR noise channel
(Sega / TI variants, White / Periodic, shift rates /512 /1024
/2048 or coupled to Tone 3). Play modes: Poly3 (3-voice
allocation), Stack (3-channel unison with divider-step detune)
and Direct (MIDI channels 1-4 address the chip channels).

<!-- Feature bullets: keep the standard ones, add this plugin's. -->
- ON/OFF with a ~40 ms crossfade (DSP keeps running while bypassed)
- 3 tone channels, 10-bit divider pitch quantization (ON by default), NTSC / PAL / 4 MHz master clock
- ADSR driving the chip attenuators, with Env Steps (2 dB quantization) ON by default; release always computed from the level at note-off
- Noise channel: White / Periodic LFSR, Sega (16-bit, taps 0+3) and TI SN76489A (effective 15-bit, taps at bits 2+3 of a 17-bit register) variants, Tone 3 coupling with Tone 3 Mute
- Extended Range (ON by default) extends the divider to 11 bits so notes below the chip's ~109 Hz floor still sound; OFF restores the exact floor
- Per-channel level (in the chip's 2 dB steps) and Game Gear style pan; pitch bend +/-2 st, CC1 vibrato, glide, velocity-to-attenuator-step
- 14 factory presets, user preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in the
  DAW project)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.0.0 source implemented and verified locally on Linux (VST3 + Standalone build, DSP tests, UI capture). Mac build has NOT been run yet; it waits for a separate instruction. DAW check pending. See SPEC.md and PROGRESS.md.

## 手順

### 1. Actions でビルドを実行する

- ファイルをアップロード（main ブランチへの push）すると自動でビルドが始まります
- 手動実行は、リポジトリの **Actions** タブ →「Build macOS plugin」→「Run workflow」

### 2. 成果物をダウンロードする

1. Actions タブで完了した実行（run）を開きます
2. ページ下部の **Artifacts** から `ReviChip89-macOS` をダウンロードします（要GitHubログイン）
3. zip を展開すると、中に次の2つが入っています
   - `ReviChip 89.vst3`
   - `ReviChip 89.component`

### 3. Mac にインストールする

| ファイル | コピー先 |
|---|---|
| `ReviChip 89.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `ReviChip 89.component` | `~/Library/Audio/Plug-Ins/Components/` |

すでに古い版が入っている場合は、先に古い版を削除してからコピーしてください。

### 4. 隔離属性を外す（未署名ビルドのため必要）

そのままコピー＆ペーストで使えます。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ReviChip 89.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"ReviChip 89.component"
```

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時にスキャンされます）。すでに起動していた場合はプラグインの再スキャンを実行してください
2. 楽器（インストゥルメント）一覧に **ReviChip 89**（keiso 製）が表示されれば成功です
3. MIDIノートで音が出ること。特に Poly3 で3和音が3チャンネルに収まること、Noise Hat / Noise Snare のノイズレイヤー、Pitched Noise Kit の Tone 3 連動、分周量子化されたベンド／ビブラートの階段感が「チップらしく」聞こえるかを確認してください

## Changelog

### v1.0.0

- First release. SN76489 model: 3 square tone channels + LFSR noise, Poly3 / Stack / Direct modes, 14 factory presets.

## Licence

AGPLv3. See LICENSE.
