# ReviChip 89 - Specification v0.1 (draft)

Status: APPROVED by the user on 2026-12-07 ("ソース実装して"),
with all 7 decision points in section 9 approved as recommended.
v1.0.0 source implementation is COMPLETE (2026-12-07): Linux
local build (VST3 + Standalone) succeeds and the DSP tests in
section 11 pass (see PROGRESS.md for measured values and one
interpretation difference in the periodic-noise test). The Mac
build (including any GitHub upload) has NOT started and must
NOT start until the user gives a separate instruction.
Date: 2026-12-07
Basis: Texas Instruments SN76489AN datasheet (Programmable Sound
Generator) and published documentation of the Sega-integrated
PSG variant (Master System / Game Gear / Mega Drive VDP, e.g.
SMS Power development notes). Behavioural model written from
those documents; no third-party emulation code is copied.

## 1. Purpose and position

- An instrument plugin (VSTi) modelling the TI SN76489 family
  PSG: 3 square-wave tone channels + 1 noise channel, each with
  its own 4-bit attenuator. Used in the SG-1000 / SC-3000,
  ColecoVision and BBC Micro as a discrete chip, and integrated
  into the VDP of the Master System, Game Gear and Mega Drive.
- This is the melody / accompaniment counterpart to ReviChip 77:
  the SN76477 is a single-voice gated effects chip, while the
  SN76489 is a real multi-voice music PSG. The two share only
  the series name and the build pipeline; nothing in the DSP is
  shared.
- The chip itself is deliberately primitive, and its limits ARE
  the sound:
  - Tone waveform is a fixed 50 % duty square wave. There is no
    waveform selection, no pulse width, no filter anywhere.
  - Pitch is a 10-bit divider, so pitch is inherently quantized
    (section 3.1). Pitch bend, vibrato and glides move in
    divider steps, audibly stepping in the high register.
  - Volume is a 4-bit attenuator per channel: 15 steps of 2 dB
    plus OFF. The chip has NO envelope generator; on real
    hardware the CPU rewrites the attenuator many times per
    second, so envelopes, fades and tremolo are software
    artefacts made of 2 dB stairs.
  - Output is mono, summed on one pin (the Game Gear variant
    adds per-channel L/R panning - see section 3.5).
- This plugin keeps those limits as the default behaviour and
  adds only the MIDI playability a DAW instrument needs
  (note allocation across the 3 tone channels, ADSR driving the
  attenuators, pitch bend, vibrato). Every addition is labelled
  as an addition and can be switched back to chip behaviour.

## 2. Basic information
- Name (proposed): ReviChip 89
- Series: chip-synth series, alongside ReviChip 77 (SN76477).
- Type: 3-voice polyphonic PSG instrument (3 tone + 1 noise)
- Vendor: keiso (internal metadata only. GUI shows the plugin
  name only)
- Manufacturer code: Keis (unchanged) / Plugin code: RCH9
  (proposed; does not clash with RCH7 / RC76 / RC2A / RCDS /
  RV24 / RVRM / RVQR / RV48 / RVMT / SPlt / Smex / Haas /
  SFMS / SADS / Trgn / Trsy / RTAP)
- Formats: VST3 / AU / Standalone, JUCE 8.0.10, GitHub Actions
  (macos-15-intel; if that runner fails to start, do not
  re-queue the same runner indefinitely)
- Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or
  later, fixed in both CMakeLists.txt (before project()) and
  the workflow; verified with vtool after the build. An
  empty/unparseable vtool result counts as unverified, not
  passed.
- Universal binary (do not switch to Intel-only)
- Bundle ID (proposed): com.keiso.revichip89
- Repository (proposed): keiso2026/revichip-89-plugin (Public,
  needed for free GitHub Actions builds)
- Version display: small version label in the bottom-right
  corner of the GUI, taken from the project version definition
  (no hard-coded copy)
- Licence: AGPLv3 from the start (LICENSE file and README
  licence section, same as all other keiso plugins)
- The product name and GUI do NOT use "Texas Instruments",
  "TI" or "SEGA". "SN76489" appears only in this internal
  specification and in documentation describing what is
  modelled.

## 3. The chip, block by block (what is modelled)

### 3.1 Tone generators (x3)
- Each tone channel is a 10-bit counter decremented at
  clock/16; when it reaches zero it toggles the output flip-flop
  and reloads. Output is therefore a 50 % duty square wave at:

    f = Clock / (32 x N),   N = 1..1023 (10-bit divider)

  N = 0 is treated as 1024 on the discrete TI chip (on the Sega
  variant it behaves as a steady level; that DC behaviour is
  the PCM playback trick and is NOT modelled - section 4).
- With the standard NTSC clock 3,579,545 Hz:
  - A4 (440 Hz) -> N = 254 -> 440.6 Hz (about +2 cents; the
    divider cannot land exactly on 440 Hz, which is part of the
    character and is kept when Divider Quantize is ON)
  - Lowest tone: N = 1023 -> about 109 Hz (just below A2).
    The chip simply cannot play a pitched tone below that at
    this clock. See the Extended Range decision (section 9.5).
  - One divider step is about 1.7 cents at A2 but about
    27 cents at A6, so quantized pitch effects step coarsely
    at the top and smoothly at the bottom. This asymmetry is
    faithful and is a key test target (section 11).
- Attenuation per channel: 4 bits, weights 2 / 4 / 8 / 16 dB,
  i.e. 0 dB down to -28 dB in 2 dB steps, value 15 = OFF.

### 3.2 Noise generator
- A linear feedback shift register (LFSR) with an XOR (Sega) /
  XNOR-family feedback network, an attenuator identical to the
  tone channels, and two feedback modes:
  - White: feedback from the tapped bits - broad-spectrum noise.
  - Periodic: feedback from bit 0 only - the register cycles a
    single pulse, giving a buzzy pitched tone with a 1/16-duty
    character, usable as a bass / metallic voice far below the
    tone channels' pitch floor.
- Shift rate (datasheet Table 3): Clock/512, Clock/1024,
  Clock/2048, or the Tone 3 channel's output frequency. At the
  NTSC clock the fixed rates are about 6,991 / 3,496 / 1,748 Hz.
- Tone 3 coupling is a signature technique: the noise pitch
  follows Tone 3's divider, so drums and pitched noise effects
  track a melody channel. Games usually mute Tone 3's own audio
  while doing this; the plugin exposes that as Tone 3 Mute
  (default ON when the Tone 3 rate is selected, section 5).
- Writing the noise control register resets the LFSR. Modelled:
  changing Noise Type or Noise Rate restarts the sequence, so
  repeated notes give repeatable noise (also what makes the
  DSP tests deterministic).

### 3.3 Chip variants (LFSR differences)
The family differs by host machine, mainly in the noise LFSR:
- Sega PSG (Master System / Game Gear / Mega Drive VDP):
  16-bit LFSR, white-noise taps at bits 0 and 3, reset value
  0x8000.
- Discrete TI SN76489 / SN76489A (SG-1000, ColecoVision, BBC
  Micro etc.): sources differ on the A-revision details; the
  widely documented original form is a 15-bit LFSR with taps at
  bits 0 and 1. The exact A-revision tap set is to be pinned
  down from the datasheet at implementation time and recorded
  in PROGRESS.md before the noise tests are written.
- Modelled as a Variant selector (Sega / TI) switching LFSR
  width, taps, reset value and the N=0 behaviour. Default:
  Sega (decision point 2). The tone generators and attenuators
  are identical between variants.

### 3.4 What the chip does NOT have (additions are labelled)
- No envelope generator -> the plugin's ADSR (section 5) drives
  the attenuator values. With Env Steps ON (default) the ADSR
  output is quantized to the chip's 2 dB attenuation steps and
  updated at audio-block boundaries subdivided to about 1 ms,
  so slow attacks audibly stair-step like CPU-driven fades on
  real hardware; OFF gives a smooth modern envelope.
- No pitch bend, portamento, vibrato, velocity or stereo ->
  all are plugin additions (sections 5 and 3.5), each with a
  chip-faithful default or an OFF position.
- No presets, no MIDI at all on the real chip (it is a bus
  peripheral written by a CPU) -> the note allocation in
  section 5 is the plugin's substitute for a game music driver.

### 3.5 Stereo (Game Gear style addition)
- The base chip is mono. The Game Gear variant allows each
  channel to be routed to left, right, both or neither.
- The plugin generalises this to one Pan knob per channel
  (T1 / T2 / T3 / Noise), default centre for all. With all pans
  centred the output is true mono in both speakers, i.e. chip
  behaviour. This is the only stereo feature in v1.0.

## 4. What is NOT modelled
- The PCM / sample-playback trick (divider 0 holding a steady
  level while the CPU streams volume values). It would turn
  the plugin into a sampler; out of scope.
- Register / VGM file playback (playing back a logged register
  dump from a game). This plugin is a playable instrument, not
  a VGM player. Future candidate (section 10).
- The SN76496 / SN76494 / NCR8496 sibling chips and the
  T6W28 dual-chip arrangement; only the two variants in
  section 3.3 are modelled.
- Analog output stage character: the real chip's summed output
  levels per channel are modelled with the standard published
  attenuation table; no attempt is made to model a specific
  console's amplifier, filtering or clipping.
- CPU timing artefacts (register write timing, the attenuator
  write resetting the waveform phase on some variants) beyond
  what sections 3 and 5 state.

## 5. Signal flow / DSP and playing model

```
MIDI notes
  -> voice allocation (Play Mode, below)
  -> Tone 1..3: divider (quantized from note + bend + vibrato
     + glide) -> 50 % square -> per-voice ADSR quantized to
     2 dB attenuator steps (Env Steps ON) -> channel Level/Pan
Noise: LFSR (Variant, White / Periodic, Rate incl. Tone 3)
  -> noise ADSR (own Attack / Decay / Sustain / Release)
  -> Noise Level / Pan
  -> sum -> Master gain -> stereo out
```

Play modes (parameter, decision point 3):
- Poly3 (default): up to 3 notes at once, one per tone channel,
  allocated in note-on order; a 4th note steals the oldest
  voice (its envelope restarts from its current level, per the
  standing retrigger rule - no click, no phase reset to zero
  unless the voice was silent). Releasing a note frees its
  channel. This is how a game driver uses the chip, and it is
  the mode for chords and 3-part writing.
- Stack: one note drives all 3 tone channels at once, with the
  Tone 2 / Tone 3 Detune offsets (in divider steps, -8..+8,
  default 0 / 0) and the per-channel Levels making unison,
  octave (via the Octave switches, 0 / +12 / -12 semitones per
  channel) and fifth stacks. Monophonic, last-note priority.
  For fat leads and basses.
- Direct: MIDI channel 1..3 plays Tone 1..3 independently
  (each monophonic), MIDI channel 4 notes trigger the noise
  channel (note number selects the noise rate band when Rate
  is not Tone 3: low / mid / high third of the keyboard maps
  to /2048 / /1024 / /512). For DAW tracks that want to
  sequence the chip like hardware. Omni otherwise.

Noise triggering (Poly3 / Stack modes):
- Noise Mode: Off / Layer / Key. Layer (default in drum-like
  presets, Off in Init) runs the noise envelope on every
  note-on, as one shared channel (a new note-on restarts the
  noise envelope from its current level). Key reserves the
  lowest MIDI note of a dedicated Trigger Note (learned /
  set, default C1 / note 36, not sounding a tone) to fire the
  noise channel alone.
- When Noise Rate = Tone 3, the noise shift clock follows the
  divider of whatever note Tone 3 is currently playing (in
  Direct mode, Tone 3's own note). Tone 3 Mute (default ON)
  silences Tone 3's square output in that case, as games do.

Common playing behaviour:
- Pitch bend +/-2 semitones (addition). With Divider Quantize
  ON (default) bend / vibrato / glide move through divider
  steps; OFF gives smooth pitch (modern, unfaithful, available
  for comparison).
- Glide (portamento) 0..1 s, default 0 = OFF, shared by the
  tone channels; per the standing rule the glide time back to
  a released note is governed by the released note's velocity
  handling used in the other keiso synths (Porta Vel is NOT
  included in v1.0; see section 10).
- Vibrato: CC1 (mod wheel) depth, LFO Rate knob 1..10 Hz
  (default 5 Hz), maximum depth +/-50 cents before divider
  quantization - same scheme as TrialSynth / Simple FM Synth.
- Velocity: Velocity to Level ON (default) maps velocity to
  the voice's peak attenuation step (velocity 127 = 0 dB,
  lower velocities land on coarser steps as velocity falls -
  a side effect of the 4-bit attenuator, kept deliberately);
  OFF = every note at full level.
- All Notes Off / All Sound Off (CC123 / CC120) and a GUI
  PANIC button silence all channels including the noise
  envelope immediately.
- Internal rendering: the tone counters and LFSR are stepped
  at a sub-sample resolution derived from the chip clock and
  accumulated against the host sample rate (44.1-192 kHz), so
  divider frequencies and noise rates do not depend on the
  host rate. No oversampling in v1.0: the square edges alias
  as a period chip's would through a modern converter; if the
  DAW check finds this objectionable, a gentle output softening
  is the v1.1 candidate (same stance as ReviChip 77).
- Parameter changes are smoothed over a few ms where a zipper
  or click would otherwise occur, except attenuator steps,
  which are supposed to step when Env Steps is ON.
- Denormal protection included. With no notes held and the
  noise envelope closed, output is digital silence: the LFSR
  never leaks through a closed attenuator.

## 6. Parameters (automatable unless noted)

Global / chip:
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Play Mode | Poly3 / Stack / Direct | Poly3 | Section 5 |
| Variant | Sega / TI | Sega | Section 3.3, LFSR set |
| Master Clock | 3.546895 / 3.579545 / 4.000 MHz (3 positions) | 3.579545 (NTSC) | PAL / NTSC / BBC-style clocks; scales all pitches and noise rates together, exactly as re-clocking the real chip |
| Divider Quantize | ON / OFF | ON | OFF = smooth pitch (addition) |
| Extended Range | ON / OFF | ON | Addition (decision 9.5): ON extends the divider to 11 bits so notes below A2 still sound (down to about 55 Hz); OFF clamps at the chip's 109 Hz floor |

Tone (shared by the 3 voices unless noted):
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Attack | 0.001 - 2 s, log | 0.002 s | Drives the attenuator (addition) |
| Decay | 0.001 - 2 s, log | 0.15 s | |
| Sustain | 0 - 100 % | 100 % | Mapped onto attenuation steps when Env Steps ON |
| Release | 0.005 - 2 s, log | 0.05 s | Release is computed from the level at note-off, never from the sustain value (standing rule) |
| Env Steps | ON / OFF | ON | ON = envelope quantized to 2 dB steps (chip character) |
| Glide | 0 - 1 s | 0 s | 0 = OFF; quantized glide when Divider Quantize ON |
| LFO Rate | 1 - 10 Hz | 5 Hz | Vibrato rate; depth is CC1 |
| Tone 2 Detune | -8..+8 divider steps | 0 | Stack mode only |
| Tone 3 Detune | -8..+8 divider steps | 0 | Stack mode only |
| Tone 2 Octave | -12 / 0 / +12 st | 0 | Stack mode only |
| Tone 3 Octave | -12 / 0 / +12 st | 0 | Stack mode only |
| Level T1 / T2 / T3 | 0..15 steps (shown as dB) | 0 dB each | Per-channel attenuator offset, in the chip's own 2 dB steps |
| Pan T1 / T2 / T3 | L..R | Centre | Game Gear style addition |

Noise:
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Noise Mode | Off / Layer / Key | Off | Section 5 |
| Trigger Note | MIDI 0..127 | 36 (C1) | Key mode only |
| Noise Type | White / Periodic | White | LFSR feedback mode |
| Noise Rate | /512 / /1024 / /2048 / Tone 3 | /1024 | Changing it resets the LFSR |
| Tone 3 Mute | ON / OFF | ON | Only meaningful when Rate = Tone 3 |
| Noise Attack | 0.001 - 1 s, log | 0.001 s | Own envelope |
| Noise Decay | 0.001 - 2 s, log | 0.12 s | Falls to Noise Sustain |
| Noise Sustain | 0 - 100 % | 0 % | 0 % = percussion (one-shot decay) |
| Noise Release | 0.005 - 1 s, log | 0.03 s | |
| Noise Level | 0..15 steps (shown as dB) | 0 dB | |
| Noise Pan | L..R | Centre | |

Master:
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Velocity to Level | ON / OFF | ON | Section 5 |
| Master | -24 to +12 dB | 0 dB | |
| PANIC | button (not automatable) | - | Silences everything |

## 7. Presets (10 or more from v1.0 - standing user rule)

Factory presets, applied only on selection. Values are starting
points to be fixed at implementation.

1. Init - Poly3, Sega, plain gated squares, Env Steps ON,
   Noise Off
2. SMS Lead - Poly3, slight release, vibrato-ready, Noise Off
3. Chiptune Bass - Stack, Tone 2 at -12 st, short decay;
   playable below A2 thanks to Extended Range
4. Fifth Stack - Stack, Tone 3 at +7 st via octave/detune
   approximation (divider steps), full sustain
5. Detuned Unison - Stack, detune +1 / +2 steps, slow attack
6. Three-Part Organ - Poly3, sustain 100 %, long release,
   levels balanced
7. Arp Friend - Poly3, very short decay / release for fast
   DAW arpeggios (the chip-era substitute for more voices)
8. Noise Hat - Layer, White /512, noise decay 0.05 s
9. Noise Snare - Layer, White /1024, noise decay 0.12 s,
   tone sustain short
10. Buzz Bass - Periodic noise as the voice: Noise Mode Key,
    Rate /2048, sustain 80 %, for sub-tone bass lines
11. Pitched Noise Kit - Rate = Tone 3, Tone 3 Mute ON, White;
    noise pitch tracks the third voice
12. Explosion - Key mode, White /2048, noise decay 1.2 s,
    sustain 0 %
13. TI Classic - Variant TI, Poly3, plain settings, to hear
    the other LFSR family on the noise presets
14. Game Gear Wide - Poly3, pans T1 left / T2 centre /
    T3 right / Noise centre (the GG-style addition)

Plus the standard features (standing user rule, 2026-12-03):
- User presets: save current settings under a user-given name,
  shown in the same preset menu below a separator as
  "User: <name>", with save / delete. Stored as one JSON file
  per preset in the user's application data folder under
  keiso/ReviChip 89/User Presets. No file IO on the audio
  thread.
- A/B comparison: two snapshots A and B, edits auto-kept in
  the selected side, one-button toggle, A->B copy button
  (label ">", width 28 px, per the ReviComp 2A v1.0.1 fix),
  contents stored in the plugin state so they survive DAW
  project save/load.

## 8. GUI (draft)

```
        ReviChip 89                  [ PANIC ]
        Preset [________ v]   [A] [>] [B]
        Mode [ Poly3 v ]  Variant [ Sega v ]
        Clock [ NTSC v ]  [x] Divider Quantize  [x] Extended

        TONE (ADSR)                CHANNELS
        Attack ( 2 ms )            T1 Level ( 0 dB )  Pan ( C )
        Decay  ( 150 ms )          T2 Level ( 0 dB )  Pan ( C )
        Sustain( 100 % )           T3 Level ( 0 dB )  Pan ( C )
        Release( 50 ms )           [x] Env Steps
        Glide  ( 0 s )   LFO ( 5 Hz )

        NOISE                      STACK (Stack mode)
        Mode [ Off v ] Type [ White v ]   T2 Det ( 0 ) Oct [ 0 v ]
        Rate [ /1024 v ] [ ] T3 Mute    T3 Det ( 0 ) Oct [ 0 v ]
        A ( 1 ms ) D ( 120 ms )
        S ( 0 % )  R ( 30 ms )     OUTPUT
        Level ( 0 dB ) Pan ( C )   Master ( 0 dB )
                                            v1.0.0
```

- Title: "ReviChip 89" only (no developer name).
- Voice activity lamps for T1 / T2 / T3 / Noise (plain
  indicators, not controls) so the allocation in Poly3 and
  the Tone 3 coupling are visible; placed in the CHANNELS
  block if the layout budget allows.
- Window size to be fixed at implementation and verified
  arithmetically so nothing overflows (FM Synth lesson).
  Draft target: about 840 x 520.

## 9. Decision points for the user (with recommendations)

1. Name and code: "ReviChip 89" / RCH9?
   ★ Recommended: YES. Pairs with ReviChip 77, points at the
   modelled chip without a company name, RCH9 is free.
2. Variant: include both Sega and TI LFSR sets, default Sega?
   ★ Recommended: YES. The tone side is identical; only the
   noise character differs, and the switch is cheap. Default
   Sega because that is the version most users (and this
   user's stated interest) associate with the chip. The TI
   tap set is pinned from the datasheet at implementation.
3. Play modes: Poly3 + Stack + Direct, default Poly3?
   ★ Recommended: YES. Poly3 is the chip's natural musical
   form; Stack covers fat mono leads without new DSP; Direct
   serves tracker-style sequencing from separate DAW tracks.
   If scope must shrink, Direct is the one to drop to v1.1.
4. Envelope: ADSR driving the attenuators, with Env Steps ON
   by default (2 dB stair-stepping kept as character)?
   ★ Recommended: YES. The chip has no envelope at all, so any
   playable instrument must add one; quantizing it to the
   chip's own attenuation steps keeps the addition honest,
   and OFF is there for smooth modern envelopes.
5. Low notes: Extended Range default ON (11-bit divider
   extension below the chip's 109 Hz floor)?
   ★ Recommended: YES. Faithful clamping makes every note
   below A2 come out as the same 109 Hz pitch, which reads as
   a bug in a DAW even though it is what the hardware does.
   ON is labelled an addition; OFF restores the exact floor
   for comparison, and periodic noise remains the faithful
   way to play below the floor.
6. Duty cycle: fixed 50 % only, no pulse-width control?
   ★ Recommended: YES for v1.0. The chip has no other duty;
   a width knob would make it a different (generic) square
   synth. Brightness changes come from the divider steps,
   stacking and noise layering, as on hardware.
7. Noise triggering in Poly3 / Stack: Off / Layer / Key modes
   as in section 5, default Off (presets turn it on)?
   ★ Recommended: YES. One shared noise channel cannot be
   truly per-voice; Layer matches game drum practice, Key
   keeps it independently playable without a second track,
   and Direct mode covers the fully separate case.

Approving this spec as-is means approving the ★ recommendations
above. Any point can be changed individually.

## 10. Out of scope / future candidates
- VGM / register-dump playback mode (play a logged game
  soundtrack file through the chip model).
- Porta Vel (glide time scaled by velocity, as added to
  TrialSynth) and per-channel ADSR (one shared tone ADSR in
  v1.0; hardware drivers often run different envelopes per
  channel, at the cost of a much larger GUI).
- An arpeggiator (rapid channel-cycling chords, the classic
  one-channel workaround). DAW arpeggiators cover this; a
  built-in one is a v1.1 candidate if the DAW check wants it.
- PCM sample playback via the divider-0 trick (section 4).
- Output softening / oversampling, gated on the DAW check
  (section 5).
- A second chip instance (dual PSG, stereo detune pairs) -
  the two-chip arrangement some hardware uses; v1.0 stays at
  one chip = one plugin instance.

## 11. Verification before delivery
- Linux local build first (VST3 / Standalone) as a code check
  only.
- DSP tests against the chip behaviour (tolerances are part
  of the spec, not loosened later):
  - Divider pitch: NTSC clock, A4 -> N = 254, measured pitch
    within +/-0.5 % of 440.6 Hz; A2 -> N = 1017, about
    110.0 Hz. Divider Quantize ON: a slow pitch bend shows
    discrete steps, measurably coarser at A5 than at A3.
  - Pitch floor: Extended OFF, a note at A1 (55 Hz) measures
    about 109 Hz (clamped); Extended ON, the same note
    measures 55 Hz within +/-1 %.
  - Attenuation table: each of the 15 steps measures within
    +/-0.3 dB of its nominal -2 dB increment; step 15 is
    digital silence.
  - Envelope steps: Env Steps ON, a 1 s linear attack crosses
    only attenuator-step levels (no intermediate levels in
    the recorded envelope); OFF, the same attack is smooth.
  - Release rule: release time measured from the level at
    note-off, independent of the Sustain setting (standing
    rule from TrialSynth).
  - Noise rates: Periodic mode fundamental measures near
    6,991 / 3,496 / 1,748 Hz for /512 / /1024 / /2048 within
    +/-2 %; Rate = Tone 3 follows Tone 3's measured pitch.
  - Noise determinism and variants: two fresh instances
    produce identical noise output for identical settings;
    Sega and TI variants produce measurably different
    sequences; changing Noise Rate resets the sequence to
    its start.
  - Voice allocation: 3 simultaneous notes occupy 3 different
    channels; a 4th steals the oldest; releasing and
    re-pressing reuses a free channel; Stack mode sounds all
    3 channels on one note; Direct mode routes MIDI channels
    1-4 as specified.
  - Tone 3 coupling: with Rate = Tone 3 and Tone 3 Mute ON,
    the noise pitch tracks Tone 3 while Tone 3's square is
    silent; Mute OFF restores it.
  - MIDI: pitch bend range, CC1 vibrato depth (about
    +/-50 cents at full wheel before quantization), CC120 /
    CC123 and PANIC silence everything within one buffer.
  - State: all parameters, A/B snapshots and preset behaviour
    survive a save / load round trip; user presets save /
    list / delete.
  - No NaN / divergence at extremes (Glide + bend + vibrato
    together, Clock switched while notes are held, all
    envelopes at minimum).
- GUI layout budget verified arithmetically before the Mac
  build; UI capture rendered at the Linux check and inspected
  for overflow / overlap / clipped labels (standing rule).
- Mac build on GitHub Actions; vtool minos reported separately
  for Intel and Apple Silicon. An empty result is reported as
  unverified, not passed.
- Artifact confirmed to contain VST3 and AU before delivery.
- DAW check by the user is still required after delivery; do
  not call the plugin finished before that confirmation. The
  most useful DAW check is 3-part playing in Poly3 (chords
  stay within 3 voices), the noise presets, and whether the
  quantized bend / vibrato stepping sounds like the chip or
  like a fault.

## 12. Confirmed / standing rules applied in this draft
1. Datasheet-first modelling: the chip's limits (50 % duty,
   10-bit divider steps, 2 dB attenuation steps, Tone 3 noise
   coupling, LFSR reset on control writes) are kept even
   where a generic synth would behave differently; every
   deliberate addition (ADSR, bend, glide, vibrato, velocity,
   pans, Extended Range, Stack / Direct conveniences) is
   labelled as an addition and defaults to chip behaviour
   where the chip has an opinion.
2. Standard features from the start: 10+ factory presets,
   user presets, A/B comparison with A->B copy (">" label,
   28 px), PANIC, small version display from the project
   definition, GUI shows the plugin name only.
3. Build does NOT start on this draft alone; source
   implementation starts only after the user approves the
   specification contents. The Mac build (including any
   GitHub upload) still waits for a separate instruction,
   following the pattern of ReviComp 2A / DS, ReviMeter and
   ReviChip 77.
