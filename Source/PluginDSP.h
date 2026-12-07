#pragma once
#include <JuceHeader.h>
#include <cmath>

//==============================================================================
// ReviChip 89 - header-only model of the SN76489 family PSG, written from
// the TI SN76489AN datasheet and published variant documentation (see
// SPEC.md sections 3-6 and PROGRESS.md for the LFSR variant sources).
// No third-party emulation code is used.
//
// Chip traits kept on purpose:
//  - Tone channels: 50 % duty square only, pitch from a 10-bit divider
//    f = Clock / (32 x N). With Divider Quantize ON, bend / vibrato /
//    glide move through divider steps (coarse at the top, fine at the
//    bottom), exactly as the hardware does.
//  - Volume: 4-bit attenuator per channel, 2 dB steps (0..-28 dB) plus
//    OFF (step 15). The chip has no envelope generator, so the plugin's
//    ADSR drives the attenuator; with Env Steps ON the envelope output
//    is quantized to those same 2 dB steps.
//  - Noise: LFSR (Sega 16-bit taps 0+3 / TI SN76489A effective 15-bit
//    with taps at bits 2+3 of a 17-bit register - see PROGRESS.md),
//    White or Periodic, shift rate Clock/512, /1024, /2048 or Tone 3.
//    Changing the noise control resets the LFSR, as a register write
//    does on the chip.
// Additions (labelled in the SPEC): ADSR, pitch bend, glide, vibrato,
// velocity, per-channel pan (Game Gear style), Extended Range (11-bit
// divider below the 109 Hz floor), Stack / Direct playing modes.
namespace rch9
{

enum PlayMode   { playPoly3 = 0, playStack, playDirect };
enum Variant    { variantSega = 0, variantTI };
enum NoiseMode  { noiseOff = 0, noiseLayer, noiseKey };
enum NoiseRate  { rate512 = 0, rate1024, rate2048, rateTone3 };

inline juce::StringArray playModeNames() { return { "Poly3", "Stack", "Direct" }; }
inline juce::StringArray variantNames()  { return { "Sega", "TI" }; }
inline juce::StringArray clockNames()    { return { "PAL", "NTSC", "4 MHz" }; }
inline juce::StringArray noiseModeNames(){ return { "Off", "Layer", "Key" }; }
inline juce::StringArray noiseTypeNames(){ return { "White", "Periodic" }; }
inline juce::StringArray noiseRateNames(){ return { "/512", "/1024", "/2048", "Tone 3" }; }
inline juce::StringArray octaveNames()   { return { "-12", "0", "+12" }; }

// Master clocks (Hz) for the Clock selector: PAL / NTSC / BBC-style.
inline double clockHzForIndex (int idx) noexcept
{
    static const double clocks[3] = { 3546895.0, 3579545.0, 4000000.0 };
    return clocks[juce::jlimit (0, 2, idx)];
}

// Attenuator gain for a 4-bit step: 0..14 -> 0..-28 dB in 2 dB steps,
// 15 -> OFF (silence). This is the published SN76489 attenuation table.
inline double attenGain (int step) noexcept
{
    step = juce::jlimit (0, 15, step);
    if (step >= 15) return 0.0;
    return std::pow (10.0, -2.0 * (double) step / 20.0);
}

// Quantize a linear level (0..1) to the nearest attenuator step gain.
inline double quantizeToStep (double level) noexcept
{
    if (level <= 0.0001) return 0.0;
    const int step = juce::jlimit (0, 15, (int) std::lround (-10.0 * std::log10 (level)));
    return attenGain (step);
}

//==============================================================================
// ADSR that works in normalised level (0..1). The release rate is a fixed
// fraction of full level per second (1 / releaseTime), so the tail length
// is levelAtNoteOff x releaseTime: the release is always computed from the
// actual level at note-off, never derived from the sustain value (the
// standing rule from TrialSynth - a stock ADSR stretches the tail when
// sustain is lowered). Retriggering resumes from the current level.
struct Adsr
{
    enum class State { idle, attack, decay, sustain, release };
    State state = State::idle;
    float level = 0.0f;

    void noteOn() noexcept { state = State::attack; } // level unchanged: resume
    void noteOff (float releaseSeconds) noexcept
    {
        if (state != State::idle)
        {
            state = State::release;
            releaseRate = 1.0f / juce::jmax (0.005f, releaseSeconds); // per second, of full level
        }
    }
    void kill() noexcept { state = State::idle; level = 0.0f; }
    bool isIdle() const noexcept { return state == State::idle || (state == State::release && level <= 0.0f); }

    float process (double dt, float attackS, float decayS, float sustainLevel) noexcept
    {
        switch (state)
        {
            case State::attack:
                level += (float) (dt / juce::jmax (0.001f, attackS));
                if (level >= 1.0f) { level = 1.0f; state = State::decay; }
                break;
            case State::decay:
                level -= (1.0f - sustainLevel) * (float) (dt / juce::jmax (0.001f, decayS));
                if (level <= sustainLevel) { level = sustainLevel; state = State::sustain; }
                break;
            case State::sustain:
                level = sustainLevel;
                break;
            case State::release:
                level -= releaseRate * (float) dt;
                if (level <= 0.0f) { level = 0.0f; state = State::idle; }
                break;
            case State::idle:
                level = 0.0f;
                break;
        }
        return level;
    }
private:
    float releaseRate = 20.0f;
};

//==============================================================================
struct PsgParams
{
    int   playMode = playPoly3;
    int   variant = variantSega;
    int   clockSel = 1;              // NTSC
    bool  dividerQuantize = true;
    bool  extendedRange = true;
    float attack = 0.002f, decay = 0.15f, sustain = 100.0f, release = 0.05f; // tone ADSR (s, s, %, s)
    bool  envSteps = true;
    float glide = 0.0f;              // s, 0 = off
    float lfoRate = 5.0f;            // Hz (vibrato)
    int   detune2 = 0, detune3 = 0;  // divider steps (Stack)
    int   octave2 = 0, octave3 = 0;  // -12 / 0 / +12 semitones (Stack), stored as semitones
    int   levelStep[3] = { 0, 0, 0 };
    float pan[3] = { 0.0f, 0.0f, 0.0f };
    int   noiseMode = noiseOff;
    int   triggerNote = 36;
    int   noiseType = 0;             // 0 = White, 1 = Periodic
    int   noiseRate = rate1024;
    bool  tone3Mute = true;
    float nAttack = 0.001f, nDecay = 0.12f, nSustain = 0.0f, nRelease = 0.03f;
    int   noiseLevelStep = 0;
    float noisePan = 0.0f;
    bool  velocityToLevel = true;
    float masterDb = 0.0f;
};

//==============================================================================
class PsgEngine
{
public:
    void prepare (double sr) noexcept
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices) v = Voice();
        noiseEnv.kill();
        noiseGate = false;
        heldNotes.clear();
        stackHeld.clear();
        directNoiseHeld = false;
        directRateOverride = -1;
        pitchBendSemitones = 0.0;
        modWheel = 0.0f;
        lfoPhase = 0.0;
        smoothedMaster = 1.0;
        resetLfsr();
        lastNoiseControl = currentNoiseControlKey();
    }

    void setParams (const PsgParams& newParams) noexcept
    {
        params = newParams;
        // A noise control register write resets the LFSR on the chip.
        const int key = currentNoiseControlKey();
        if (key != lastNoiseControl)
        {
            lastNoiseControl = key;
            resetLfsr();
        }
    }

    const PsgParams& getParams() const noexcept { return params; }

    // --- MIDI-side control ---------------------------------------------------
    void noteOn (int midiNote, float velocity, int midiChannel = 1) noexcept
    {
        const float vel = juce::jlimit (0.0f, 1.0f, velocity);
        if (params.playMode == playDirect)
        {
            if (midiChannel >= 1 && midiChannel <= 3)
            {
                startVoice (voices[midiChannel - 1], midiNote, vel, true);
            }
            else if (midiChannel == 4)
            {
                // Keyboard thirds select the rate band (unless Tone 3 rate).
                if (params.noiseRate != rateTone3)
                    directRateOverride = midiNote < 43 ? rate2048 : (midiNote < 86 ? rate1024 : rate512);
                noiseGate = true;
                directNoiseHeld = true;
                noiseEnv.noteOn();
                noisePeak = peakForVelocity (vel);
            }
            return;
        }

        if (params.noiseMode == noiseKey && midiNote == params.triggerNote)
        {
            noiseGate = true;
            noiseEnv.noteOn();
            noisePeak = peakForVelocity (vel);
            return;
        }

        if (params.playMode == playStack)
        {
            stackHeld.erase (std::remove (stackHeld.begin(), stackHeld.end(), midiNote), stackHeld.end());
            stackHeld.push_back (midiNote);
            for (auto& v : voices)
                startVoice (v, midiNote, vel, ! v.env.isIdle() || v.active);
        }
        else // Poly3
        {
            Voice* target = nullptr;
            for (auto& v : voices)
                if (v.active && v.note == midiNote) { target = &v; break; }
            if (target == nullptr)
                for (auto& v : voices)
                    if (! v.active || v.env.isIdle()) { target = &v; break; }
            if (target == nullptr) // steal the oldest
            {
                target = &voices[0];
                for (auto& v : voices)
                    if (v.age < target->age) target = &v;
            }
            startVoice (*target, midiNote, vel, ! target->env.isIdle());
        }

        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), midiNote), heldNotes.end());
        heldNotes.push_back (midiNote);

        if (params.noiseMode == noiseLayer)
        {
            noiseGate = true;
            noiseEnv.noteOn();
            noisePeak = peakForVelocity (vel);
        }
    }

    void noteOff (int midiNote, int midiChannel = 1) noexcept
    {
        if (params.playMode == playDirect)
        {
            if (midiChannel >= 1 && midiChannel <= 3)
            {
                auto& v = voices[midiChannel - 1];
                if (v.active && v.note == midiNote)
                {
                    v.env.noteOff (params.release);
                    v.active = false;
                }
            }
            else if (midiChannel == 4 && directNoiseHeld)
            {
                directNoiseHeld = false;
                noiseGate = false;
                noiseEnv.noteOff (params.nRelease);
            }
            return;
        }

        if (params.noiseMode == noiseKey && midiNote == params.triggerNote)
        {
            noiseGate = false;
            noiseEnv.noteOff (params.nRelease);
            return;
        }

        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), midiNote), heldNotes.end());

        if (params.playMode == playStack)
        {
            stackHeld.erase (std::remove (stackHeld.begin(), stackHeld.end(), midiNote), stackHeld.end());
            if (stackHeld.empty())
            {
                for (auto& v : voices)
                    if (v.active) { v.env.noteOff (params.release); v.active = false; }
            }
            else
            {
                for (auto& v : voices)
                    if (v.active) v.targetNote = (float) stackHeld.back();
            }
        }
        else
        {
            for (auto& v : voices)
                if (v.active && v.note == midiNote)
                {
                    v.env.noteOff (params.release);
                    v.active = false;
                }
        }

        if (params.noiseMode == noiseLayer && heldNotes.empty() && noiseGate)
        {
            noiseGate = false;
            noiseEnv.noteOff (params.nRelease);
        }
    }

    void setPitchBend (int wheelValue) noexcept
    {
        pitchBendSemitones = ((double) wheelValue - 8192.0) / 8192.0 * 2.0; // +/-2 st
    }
    void setPitchBendSemitones (double st) noexcept { pitchBendSemitones = juce::jlimit (-2.0, 2.0, st); }
    void setModWheel (float v) noexcept { modWheel = juce::jlimit (0.0f, 1.0f, v); }

    void panic() noexcept
    {
        for (auto& v : voices) { v.env.kill(); v.active = false; }
        noiseEnv.kill();
        noiseGate = false;
        heldNotes.clear();
        stackHeld.clear();
        directNoiseHeld = false;
    }
    void allNotesOff() noexcept { panic(); }

    // --- Test / editor introspection ------------------------------------------
    int getVoiceNote (int ch) const noexcept { return voices[juce::jlimit (0, 2, ch)].note; }
    bool isVoiceActive (int ch) const noexcept
    {
        const auto& v = voices[juce::jlimit (0, 2, ch)];
        return v.active || ! v.env.isIdle();
    }
    bool isNoiseActive() const noexcept { return ! noiseEnv.isIdle(); }
    double getChannelFreq (int ch) const noexcept { return voices[juce::jlimit (0, 2, ch)].currentFreq; }
    int getChannelDivider (int ch) const noexcept { return voices[juce::jlimit (0, 2, ch)].currentDivider; }
    double getNoiseShiftRateHz() const noexcept { return lastNoiseShiftRate; }
    float getNoiseLevel() const noexcept { return noiseEnv.level; }

    // --- Audio ------------------------------------------------------------------
    void processSample (float& outL, float& outR) noexcept
    {
        const double dt = 1.0 / sampleRate;
        const double clockHz = clockHzForIndex (params.clockSel);

        smoothedMaster += (std::pow (10.0, (double) params.masterDb / 20.0) - smoothedMaster)
                          * (1.0 - std::exp (-dt / 0.005));

        // Vibrato LFO (CC1 depth, max +/-50 cents before quantization).
        lfoPhase += (double) params.lfoRate * dt;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        const double vibratoSt = (double) modWheel * 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * lfoPhase);

        double sumL = 0.0, sumR = 0.0;

        // Tone 3 frequency first: the noise channel may be clocked from it.
        double toneFreq[3] = { 0.0, 0.0, 0.0 };
        for (int ch = 0; ch < 3; ++ch)
            toneFreq[ch] = updateVoicePitch (voices[ch], ch, clockHz, vibratoSt, dt);

        const bool tone3Muted = params.noiseRate == rateTone3 && params.tone3Mute;

        for (int ch = 0; ch < 3; ++ch)
        {
            auto& v = voices[ch];
            const float shape = v.env.process (dt, params.attack, params.decay, params.sustain * 0.01f);
            v.currentFreq = toneFreq[ch];
            if (v.env.isIdle()) continue;
            v.phase += toneFreq[ch] * dt;
            if (v.phase >= 1.0) v.phase -= std::floor (v.phase);
            const double square = v.phase < 0.5 ? 1.0 : -1.0;
            double gain = (double) shape * v.peakLevel;
            if (params.envSteps) gain = quantizeToStep (gain);
            gain *= attenGain (params.levelStep[ch]);
            if (ch == 2 && tone3Muted) gain = 0.0;
            double gl = 1.0, gr = 1.0;
            equalPowerPan (params.pan[ch], gl, gr);
            sumL += square * gain * gl;
            sumR += square * gain * gr;
        }

        // Noise channel.
        {
            const float shape = noiseEnv.process (dt, params.nAttack, params.nDecay, params.nSustain * 0.01f);
            double shiftRate;
            const int rateSel = (params.playMode == playDirect && directRateOverride >= 0)
                                    ? directRateOverride : params.noiseRate;
            switch (rateSel)
            {
                case rate512:  shiftRate = clockHz / 512.0; break;
                case rate1024: shiftRate = clockHz / 1024.0; break;
                case rate2048: shiftRate = clockHz / 2048.0; break;
                default:       shiftRate = toneFreq[2] > 0.0 ? toneFreq[2] : clockHz / 1024.0; break;
            }
            lastNoiseShiftRate = shiftRate;
            noisePhase += shiftRate * dt;
            while (noisePhase >= 1.0)
            {
                noisePhase -= 1.0;
                stepNoise();
            }
            if (! noiseEnv.isIdle() && shape > 0.0f)
            {
                double gain = (double) shape * noisePeak;
                if (params.envSteps) gain = quantizeToStep (gain);
                gain *= attenGain (params.noiseLevelStep);
                const double n = noiseBitValue;
                double gl = 1.0, gr = 1.0;
                equalPowerPan (params.noisePan, gl, gr);
                sumL += n * gain * gl;
                sumR += n * gain * gr;
            }
        }

        double l = sumL * smoothedMaster, r = sumR * smoothedMaster;
        l = juce::jlimit (-1.0, 1.0, l);
        r = juce::jlimit (-1.0, 1.0, r);
        if (std::abs (l) < 1.0e-20) l = 0.0;
        if (std::abs (r) < 1.0e-20) r = 0.0;
        outL = (float) l;
        outR = (float) r;
    }

private:
    struct Voice
    {
        bool active = false;
        int note = -1;
        float noteFloat = 69.0f, targetNote = 69.0f;
        double phase = 0.0;
        double peakLevel = 1.0;
        double currentFreq = 0.0;
        int currentDivider = 0;
        unsigned long long age = 0;
        Adsr env;
    };

    double peakForVelocity (float vel) const noexcept
    {
        if (! params.velocityToLevel) return 1.0;
        if (vel <= 0.01f) return 0.0;
        if (params.envSteps)
        {
            const int step = juce::jlimit (0, 15, (int) std::lround (-10.0 * std::log10 ((double) vel)));
            return attenGain (step);
        }
        return (double) vel;
    }

    void startVoice (Voice& v, int midiNote, float vel, bool retrigger) noexcept
    {
        if (! retrigger || v.note < 0)
        {
            v.noteFloat = (float) midiNote; // fresh voice: no glide from a stale note
            v.phase = 0.0;
        }
        v.note = midiNote;
        v.targetNote = (float) midiNote;
        v.peakLevel = peakForVelocity (vel);
        v.active = true;
        v.age = ++ageCounter;
        v.env.noteOn(); // resumes from the current level (standing rule)
    }

    // Computes (and stores) the channel frequency for this sample, applying
    // glide, bend, vibrato, Stack offsets and divider quantization.
    double updateVoicePitch (Voice& v, int ch, double clockHz, double vibratoSt, double dt) noexcept
    {
        if (v.note < 0) { v.currentDivider = 0; return 0.0; }
        // Glide: exponential approach, ~98 % of the way in `glide` seconds.
        if (params.glide > 0.001f && (v.active || ! v.env.isIdle()))
        {
            const double coeff = 1.0 - std::exp (-dt / ((double) params.glide * 0.25));
            v.noteFloat += (float) (((double) v.targetNote - (double) v.noteFloat) * coeff);
        }
        else
        {
            v.noteFloat = v.targetNote;
        }

        double noteF = (double) v.noteFloat + pitchBendSemitones + vibratoSt;
        if (params.playMode == playStack)
        {
            if (ch == 1) noteF += (double) params.octave2;
            if (ch == 2) noteF += (double) params.octave3;
        }
        const double targetFreq = 440.0 * std::pow (2.0, (noteF - 69.0) / 12.0);

        const int maxDivider = params.extendedRange ? 2047 : 1023;
        long n = std::lround (clockHz / (32.0 * targetFreq));
        if (params.playMode == playStack)
        {
            if (ch == 1) n += params.detune2;
            if (ch == 2) n += params.detune3;
        }
        n = juce::jlimit (1L, (long) maxDivider, n);
        v.currentDivider = (int) n;
        if (params.dividerQuantize)
            return clockHz / (32.0 * (double) n);
        // Smooth pitch: sound the exact frequency, clamped to the same
        // floor the divider range imposes.
        const double floorFreq = clockHz / (32.0 * (double) maxDivider);
        return juce::jmax (floorFreq, targetFreq);
    }

    static void equalPowerPan (float pan, double& gl, double& gr) noexcept
    {
        const double p = juce::jlimit (-1.0, 1.0, (double) pan);
        const double angle = (p + 1.0) * juce::MathConstants<double>::pi * 0.25;
        gl = std::cos (angle);
        gr = std::sin (angle);
    }

    int currentNoiseControlKey() const noexcept
    {
        return (params.variant << 8) | (params.noiseType << 4) | params.noiseRate;
    }

    void resetLfsr() noexcept
    {
        lfsr = params.variant == variantSega ? 0x8000u : 0x10000u;
        noisePhase = 0.0;
        periodicCounter = 0;
        noiseBitValue = -1.0;
    }

    void stepNoise() noexcept
    {
        if (params.noiseType == 1)
        {
            // Periodic: a single pulse rotates in a ring of 16 (Sega) or
            // 15 (TI) steps, so the fundamental is shiftRate / ring length.
            const int ring = params.variant == variantSega ? 16 : 15;
            periodicCounter = (periodicCounter + 1) % ring;
            noiseBitValue = periodicCounter == 0 ? 1.0 : -1.0;
            return;
        }
        // White: Fibonacci LFSR, output = bit 0, feedback = parity of taps.
        const unsigned taps = params.variant == variantSega ? 0x09u : 0x0Cu;
        const unsigned topBit = params.variant == variantSega ? 15u : 16u;
        unsigned x = lfsr & taps;
        x ^= x >> 8; x ^= x >> 4; x ^= x >> 2; x ^= x >> 1;
        const unsigned fb = x & 1u;
        noiseBitValue = (lfsr & 1u) ? 1.0 : -1.0;
        lfsr >>= 1;
        if (fb) lfsr |= (1u << topBit);
        if (lfsr == 0) resetLfsr();
    }

    PsgParams params;
    double sampleRate = 44100.0;
    Voice voices[3];
    Adsr noiseEnv;
    float noisePeak = 1.0f;
    bool noiseGate = false, directNoiseHeld = false;
    int directRateOverride = -1;
    std::vector<int> heldNotes, stackHeld;
    double pitchBendSemitones = 0.0;
    float modWheel = 0.0f;
    double lfoPhase = 0.0;
    double smoothedMaster = 1.0;
    unsigned long long ageCounter = 0;

    unsigned lfsr = 0x8000u;
    double noisePhase = 0.0;
    int periodicCounter = 0;
    double noiseBitValue = -1.0;
    double lastNoiseShiftRate = 0.0;
    int lastNoiseControl = -1;
};

} // namespace rch9
