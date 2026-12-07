# ReviChip 89 - Progress

## v1.0.0 source implementation (2026-12-07)

Status: COMPLETE. Specification approved by the user on
2026-12-07 with all 7 decision points as recommended
("ソース実装して"). Linux local build succeeds (VST3 +
Standalone). All 63 DSP / state checks pass (test.log).
Mac build and GitHub upload have NOT started and wait for a
separate user instruction. DAW check by the user is pending.

### TI LFSR variant - source and choice (recorded BEFORE the noise tests)
The spec (section 3.3) left the exact TI tap set to be pinned
down at implementation time. Findings:
- The TI datasheet for the SN76489AN describes the noise source
  only as "a shift register with an exclusive OR feedback
  network" - it does NOT publish the tap positions, so the taps
  must come from documented reverse-engineering of the silicon.
- The widely reproduced variant table in libvgm's SN76496 core
  documentation (itself a summary of the MAME core) lists:
  original SN76489 = 15-bit, taps 0x03 (bits 0+1);
  SN76489A = 17-bit register, taps 0x0C (bits 2+3);
  Sega PSG = 16-bit, taps 0x09 (bits 0+3).
- A MAMEDEV forum thread ("SN76489 Series LFSR Confusion")
  explains the apparent contradiction: the SN76489A's "17-bit"
  register is an effectively 15-bit LFSR whose taps sit at bits
  2 and 3 with the feedback entering at bit 16, the two extra
  low bits being clocked-latch latency. The MAME core's own
  header comments agree ("SN76489A uses a 15-bit shift register
  with taps on bits D and E, output on F, XOR function" - i.e.
  the tap pair is offset by two bit positions versus the
  original chip's bits, in a wider register).
Choice: this plugin models the SN76489A (the chip the
datasheet and the product name refer to) for the TI variant:
17-bit register, white-noise taps at bits 2+3 (mask 0x0C),
feedback into bit 16, reset/seed value 0x10000, output = bit 0.
The Sega variant is 16-bit, taps bits 0+3 (mask 0x09), feedback
into bit 15, seed 0x8000 (SMS Power documentation). Periodic
mode on both variants rotates a single pulse in a ring of
16 (Sega) / 15 (TI) steps. No third-party emulation code was
copied; the model is written from the documents above.

### What was built
- Project started from ~/workspace/vst-template/ (placeholders
  all replaced; grep for "__" is clean outside build/). Common
  parts unchanged in behaviour: user presets, A/B comparison
  with the ">" copy button at 28 px, version label from the
  project version, GUI title = plugin name only, AGPLv3,
  README 手順 1-5 with real-path xattr commands, macOS workflow
  with the vtool check that fails on empty values, deployment
  target 10.13 set before project() and in the workflow.
- CMakeLists.txt: JUCE 8.0.10 via FetchContent, vendor keiso,
  manufacturer Keis / plugin code RCH9, bundle ID
  com.keiso.revichip89, formats VST3 / AU / Standalone,
  IS_SYNTH TRUE, NEEDS_MIDI_INPUT TRUE, AU main type
  kAudioUnitType_MusicDevice, VST3 categories Instrument Synth.
- Source/PluginDSP.h: header-only SN76489 model (namespace rch9):
  - 3 tone channels: 50 % duty square, f = Clock/(32 x N),
    N from the note (+ bend +/-2 st, CC1 vibrato max +/-50
    cents, glide) quantized to the divider when Divider
    Quantize is ON (default); max divider 1023, or 2047 with
    Extended Range ON (default). Master Clock PAL / NTSC /
    4 MHz selector scales everything, as re-clocking the chip.
  - Attenuators: published 2 dB-step table (0..-28 dB, step 15
    = OFF) for the per-channel Levels, the velocity mapping
    and the envelope quantization (Env Steps, default ON).
  - ADSR (custom, not JUCE's): release rate is a fixed
    fraction of full level per second, so the tail is
    level-at-note-off x release time and never derives from
    the sustain value; retriggering / stealing resumes the
    envelope from its current level and does not reset the
    oscillator phase of a tailing voice.
  - Noise: LFSR per the variant box above, White / Periodic,
    rates Clock/512, /1024, /2048 or Tone 3 (with Tone 3 Mute,
    default ON); changing variant / type / rate resets the
    LFSR, as a register write does. Own ADSR (sustain 0 % =
    percussion).
  - Play modes: Poly3 (note-order allocation, oldest steal,
    freed-channel reuse), Stack (all 3 channels, detune in
    divider steps -8..+8, octave switches -12/0/+12), Direct
    (MIDI ch 1-3 = Tone 1-3, ch 4 = noise with the keyboard
    thirds selecting the /2048 /1024 /512 band). Noise modes
    Off / Layer / Key (trigger note, default 36).
  - Per-channel Level (2 dB steps) and equal-power Pan
    (Game Gear style addition, default centre), Master
    -24..+12 dB with ~5 ms smoothing, 0 dBFS ceiling, PANIC
    and CC120 / CC123, CC1 vibrato, denormal protection,
    44.1-192 kHz (tests at 48 kHz).
- Source/PluginProcessor.*: APVTS parameters for every SPEC
  section 6 control plus the preset selector; sample-accurate
  MIDI inside the block; 14 factory presets applied only on
  selection. One improvement over the ReviChip 77 pattern:
  lastPreset is initialised from the current preset parameter
  (in prepareToPlay and after a state load) instead of -1, so
  a preset selected before the first block still applies,
  while a state load does not re-apply the preset it names.
- Source/PluginEditor.*: 840 x 520. Title "ReviChip 89" only,
  A / ">" (28 px) / B, PANIC, toggles for Divider Quantize /
  Extended / Velocity to Level / Env Steps / Tone 3 Mute,
  segmented Mode / Variant / Clock selectors, combo boxes with
  explicitly populated items (the ReviChip 77 lesson), channel
  activity lamps T1 / T2 / T3 / N, 21 rotary knobs, Master
  slider, version label bottom-right. Layout budget verified
  arithmetically (comment at the top of PluginEditor.cpp:
  vertical total exactly 492 = inner height; widest row is the
  selector row at 800 <= 812) and by the UI capture below.
- Test/TestMain.cpp: headless harness, 63 checks.
- Tools/CaptureMain.cpp: the template's UI capture tool.
- .github/workflows/build-mac.yml: Mac workflow (from
  ReviChip 77, renamed). NOT run.
- README.md, LICENSE (AGPLv3), SPEC.md status updated to
  APPROVED / implemented.

### Measured test values (48 kHz, test.log - 63 checks, 0 failures)
- Divider pitch: A4 -> divider 254, measured 440.39 Hz
  (zero-crossing measure; nominal 440.6, tolerance +/-0.5 %).
  A2 -> divider 1017, measured 109.99 Hz.
- Pitch floor: A1 with Extended OFF -> divider 1023, 109.35 Hz
  (clamped); Extended ON -> divider 2034, 54.99 Hz (+/-1 %).
- Quantized bend: distinct dividers over a +2 st sweep =
  56 at A3 vs 15 at A5 (steps coarser at the top, as the chip).
  Smooth mode (quantize OFF): A4 +2 st = 493.88 Hz.
- Attenuator: step 0 peak 1.000 (full-left pan), every step
  -2.00 dB from the previous within +/-0.3 dB, step 15 =
  exact digital silence.
- Env Steps ON: a 1 s attack crosses exactly 16 distinct
  amplitudes, every one an attenuator-step gain; OFF: 9,507
  distinct amplitudes (smooth).
- Release rule: tails from level ~0.9 with R = 0.3 s measure
  0.270 s at BOTH sustain 20 % and sustain 100 % (independent
  of sustain); from sustain level 0.2 the tail is 0.059 s
  (~0.2 x 0.3), not the full 0.3 s.
- Periodic noise (Sega): fundamentals 436.96 / 218.48 /
  109.24 Hz for rates /512 / /1024 / /2048 - exactly the shift
  rates 6,991.3 / 3,495.6 / 1,747.8 Hz divided by the 16-step
  ring (see the interpretation note below); the shift-rate
  getter matches the datasheet rates to < 1 Hz.
- Noise determinism: two fresh engines bit-identical; Sega vs
  TI mean absolute difference 0.6266 (clearly different
  sequences); changing the rate away and back restarts the
  sequence aligned with a fresh engine (LFSR reset on write).
- Allocation: Poly3 assigns 60/64/67 to channels 1/2/3, a 4th
  note (72) steals channel 1 (oldest), a released channel is
  reused. Stack: one note on all 3 channels, Tone 2 divider
  254+2 = 256 with detune +2, Tone 3 divider 127 at +12 st.
  Direct: MIDI ch 2 -> Tone 2 only; ch 4 note 30 triggers
  noise and selects the /2048 band (shift rate matches
  Clock/2048 to < 1 Hz).
- Tone 3 coupling: shift clock follows Tone 3 (440.6 Hz at
  A4); coupled periodic fundamental 27.52 Hz (= 440.6/16);
  Tone 3 Mute ON makes Tone 3's square exactly silent, OFF
  restores it (peak > 0.5).
- Vibrato: CC1 full, LFO 2 Hz, smooth pitch: measured swing
  91.6 cents peak-to-peak (nominal 100 = +/-50 cents; the
  windowed zero-crossing measure slightly under-reads the
  extremes).
- Velocity: velocity 0.5 with Velocity to Level ON peaks at
  0.5012 = attenuator step 3 (-6 dB) exactly.
- Extremes: glide 1 s + full bend + full vibrato + minimum
  envelopes + clock switch while notes are held: all samples
  finite and within 0 dBFS.
- Processor: note-on sounds; CC123 and CC120 silence within a
  buffer (exact zeros after the event); PANIC silences within
  one block; factory preset count 14; Pitched Noise Kit sets
  Noise Rate = Tone 3 and Noise Mode = Layer; TI Classic sets
  Variant = TI; state round trip keeps parameters, the active
  A/B slot and slot A's contents; A->B copy equalises the
  slots; user preset save / list / load / delete all pass.

### Interpretation differences (explicit, honest)
1. Periodic-noise fundamental (SPEC section 11 vs 3.2).
   Section 11 lists the shift rates (6,991 / 3,496 / 1,748 Hz)
   as the expected periodic fundamentals, but section 3.2
   defines periodic mode as the chip's single-pulse ring,
   "usable as a bass voice far below the tone channels' pitch
   floor" - which is only true if the fundamental is the shift
   rate divided by the ring length (16 on Sega, 15 on TI),
   and the Buzz Bass preset (Periodic, /2048, "sub-tone bass")
   depends on it: 1,747.8/16 = 109.24 Hz. The implementation
   follows the chip (and section 3.2); the tests measure
   shift/16 within +/-2 % and the shift rates themselves are
   verified separately to < 1 Hz. Section 11's numbers are
   therefore met as shift rates, not as fundamentals.
2. Fifth Stack preset (SPEC section 7). A true +7 semitone
   fifth is not representable with the spec's own Stack
   controls (octave switches are -12/0/+12 and detune is
   +/-8 divider steps, worth only a few cents at musical
   pitches). The preset keeps the name and stacks Tone 3 at
   +12 with a +8-step detune and Tone 2 at +3 steps - an
   octave-stack approximation. If a real fifth is wanted, the
   octave selector needs a +7 position (a spec change for
   v1.1, not something to invent silently in the source).
3. Envelope update granularity (SPEC section 3.4 mentions
   ~1 ms subdivisions for Env Steps). The implementation
   updates the envelope per sample and then quantizes the
   result to the step gains; the audible stair-stepping comes
   from the quantization itself, and the measured attack
   crosses exactly the 15 step gains, so the 1 ms subdivision
   (a CPU-write-rate simulation) was not added.
4. Output polarity. The tone and noise sources are rendered
   as bipolar signals (+/-1 x gains), summed with a 0 dBFS
   ceiling - the natural choice for a playable instrument.
   The chip's pin is a unipolar logic output; all of the
   spec's measured relationships (divider pitches, 2 dB
   attenuator steps, envelope step gains) are amplitude
   relationships and hold exactly as measured above.

### Local build environment note
- Same as ReviChip 77: the Linux VM lacks XRandR / Xinerama /
  Xcursor development headers, so the local configure used
  -DJUCE_USE_XRANDR=0 -DJUCE_USE_XINERAMA=0 -DJUCE_USE_XCURSOR=0
  and the local JUCE source via FETCHCONTENT_SOURCE_DIR_JUCE
  (configure-time only; the shipped CMakeLists.txt is
  unchanged and the Mac workflow does not use these flags).
  Build used -j1 (the VM has ~8 GB RAM; parallel JUCE builds
  have been OOM-killed here before).

## UI capture (2026-12-07)
- ui-capture.png in this folder: 1680 x 1040 px PNG (the
  template capture tool renders at 2x), taken under xvfb-run
  with the editor rendered without a window frame.
- Verified by opening the PNG: title "ReviChip 89", preset box
  ("Init"), A / ">" / B buttons with A highlighted, Divider
  Quantize / Extended / Velocity to Level toggles, PANIC,
  TONE section (Attack 2 ms, Decay 150 ms, Sustain 100 %,
  Release 50 ms, Glide 0 ms, LFO Rate 5.0 Hz, Env Steps
  toggle), NOISE section (Mode "Off", Type "White", Rate
  "/1024", Tone 3 Mute, N Attack 1 ms, N Decay 120 ms,
  N Sustain 0 %, N Release 30 ms), CHANNELS section (lamps
  T1 / T2 / T3 / N, all dark as no notes are held; Levels
  0 dB, Pans C), GLOBAL / STACK section (Mode Poly3
  highlighted, Variant Sega, Clock NTSC, T2 / T3 Detune 0,
  Trig Note 36, T2 / T3 Oct "0"), Master slider with
  "0.0 dB", and the "v1.0.0" version label bottom-right.
  All combo boxes are populated (no repeat of the ReviChip 77
  empty-combo bug). Nothing overflows, overlaps or is clipped;
  the TONE cell's lower-right area and the strip right of the
  Master slider have spare space, as per the layout budget.

## Not done (awaiting separate user instruction)
- Mac build (GitHub Actions) - NOT started; nothing uploaded.
- DAW check by the user.
