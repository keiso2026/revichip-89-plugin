// Headless DSP tests for ReviChip 89 (SPEC section 11).
// Direct PsgEngine tests plus processor-level MIDI / preset / state tests.
//
// Note on the periodic-noise test: SPEC section 11 lists the shift rates
// (6991 / 3496 / 1748 Hz) as the expected fundamentals, but on the chip
// the periodic mode rotates a single pulse in a 16-step (Sega) ring, so
// the fundamental is shiftRate / 16 (SPEC section 3.2: periodic noise is
// the way to play far BELOW the tone floor, and the Buzz Bass preset
// relies on it). The tests below measure shiftRate / 16 within +/-2 %
// and PROGRESS.md records this interpretation difference explicitly.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/ParameterSnapshot.h"
#include "../Source/PluginDSP.h"
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

namespace
{
constexpr double SR = 48000.0;
int failures = 0;
int totalChecks = 0;
void check (bool ok, const char* what)
{
    ++totalChecks;
    std::printf ("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++failures;
}

using namespace rch9;

PsgParams baseParams()
{
    PsgParams cp; // defaults = Init
    cp.velocityToLevel = false; // deterministic levels unless a test says otherwise
    return cp;
}

struct StereoBuf { std::vector<float> l, r; };

StereoBuf renderEngine (PsgEngine& e, double seconds)
{
    const int n = (int) std::lround (seconds * SR);
    StereoBuf out; out.l.resize ((size_t) n); out.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) e.processSample (out.l[(size_t) i], out.r[(size_t) i]);
    return out;
}

// Frequency from upward zero crossings.
double measureFreq (const std::vector<float>& x, int from, int to)
{
    int crossings = 0, first = -1, last = -1;
    for (int i = juce::jmax (1, from); i < juce::jmin (to, (int) x.size()); ++i)
    {
        if (x[(size_t) i - 1] < 0.0f && x[(size_t) i] >= 0.0f)
        {
            ++crossings;
            if (first < 0) first = i;
            last = i;
        }
    }
    if (crossings < 2 || last <= first) return 0.0;
    return (double) (crossings - 1) * SR / (double) (last - first);
}

double peakOf (const std::vector<float>& x, int from, int to)
{
    double p = 0.0;
    for (int i = from; i < juce::jmin (to, (int) x.size()); ++i)
        p = juce::jmax (p, (double) std::abs (x[(size_t) i]));
    return p;
}

double rmsOf (const std::vector<float>& x, int from, int to)
{
    double s = 0; int n = 0;
    for (int i = from; i < juce::jmin (to, (int) x.size()); ++i) { s += (double) x[(size_t) i] * x[(size_t) i]; ++n; }
    return std::sqrt (s / juce::jmax (1, n));
}

bool allFinite (const StereoBuf& b)
{
    for (auto s : b.l) if (! std::isfinite (s)) return false;
    for (auto s : b.r) if (! std::isfinite (s)) return false;
    return true;
}

// Last index where |x| exceeds the threshold (for release tails).
int lastAbove (const std::vector<float>& x, float thr, int from)
{
    int idx = -1;
    for (int i = from; i < (int) x.size(); ++i)
        if (std::abs (x[(size_t) i]) > thr) idx = i;
    return idx;
}

void setParam (ReviChip89AudioProcessor& p, const char* id, float v)
{
    if (auto* pr = p.getValueTreeState().getParameter (id))
        pr->setValueNotifyingHost (pr->convertTo0to1 (v));
}
float getParam (ReviChip89AudioProcessor& p, const char* id)
{
    return p.getValueTreeState().getRawParameterValue (id)->load();
}

std::vector<float> renderProcessor (ReviChip89AudioProcessor& proc, double seconds,
                                    const std::vector<std::pair<int, juce::MidiMessage>>& events)
{
    const int block = 512;
    const int total = (int) std::lround (seconds * SR);
    std::vector<float> out;
    out.reserve ((size_t) total);
    juce::AudioBuffer<float> buf (2, block);
    int done = 0;
    while (done < total)
    {
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.first >= done && e.first < done + block)
                midi.addEvent (e.second, e.first - done);
        buf.clear();
        proc.processBlock (buf, midi);
        for (int i = 0; i < block && done + i < total; ++i)
            out.push_back (buf.getSample (0, i));
        done += block;
    }
    return out;
}
} // namespace

int main()
{
    //==================================================================
    // Divider pitch: A4 -> N=254 -> 440.6 Hz, A2 -> N=1017 -> 110.0 Hz
    {
        PsgEngine e; e.prepare (SR); e.setParams (baseParams());
        e.noteOn (69, 1.0f);
        auto b = renderEngine (e, 0.5);
        const double f = measureFreq (b.l, 4800, 24000);
        std::printf ("  A4 freq = %.2f Hz, divider = %d\n", f, e.getChannelDivider (0));
        check (e.getChannelDivider (0) == 254, "A4 divider is 254");
        check (std::abs (f - 440.6) / 440.6 < 0.005, "A4 pitch within 0.5% of 440.6 Hz");
    }
    {
        PsgEngine e; e.prepare (SR); e.setParams (baseParams());
        e.noteOn (45, 1.0f);
        auto b = renderEngine (e, 0.5);
        const double f = measureFreq (b.l, 4800, 24000);
        std::printf ("  A2 freq = %.2f Hz, divider = %d\n", f, e.getChannelDivider (0));
        check (e.getChannelDivider (0) == 1017, "A2 divider is 1017");
        check (std::abs (f - 110.0) / 110.0 < 0.005, "A2 pitch within 0.5% of 110.0 Hz");
    }

    // Pitch floor: Extended OFF clamps A1 to ~109 Hz; ON reaches 55 Hz.
    {
        auto cp = baseParams(); cp.extendedRange = false;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (33, 1.0f);
        auto b = renderEngine (e, 0.5);
        const double f = measureFreq (b.l, 4800, 24000);
        std::printf ("  A1 extended OFF freq = %.2f Hz (divider %d)\n", f, e.getChannelDivider (0));
        check (e.getChannelDivider (0) == 1023, "Extended OFF: divider clamped at 1023");
        check (std::abs (f - 109.35) / 109.35 < 0.01, "Extended OFF: A1 clamps to ~109 Hz");
    }
    {
        PsgEngine e; e.prepare (SR); e.setParams (baseParams()); // extended ON
        e.noteOn (33, 1.0f);
        auto b = renderEngine (e, 0.5);
        const double f = measureFreq (b.l, 4800, 24000);
        std::printf ("  A1 extended ON freq = %.2f Hz (divider %d)\n", f, e.getChannelDivider (0));
        check (std::abs (f - 55.0) / 55.0 < 0.01, "Extended ON: A1 within 1% of 55 Hz");
    }

    // Divider-quantized bend: steps are coarser at A5 than at A3.
    {
        auto countDividers = [] (int note)
        {
            PsgEngine e; e.prepare (SR); e.setParams (baseParams());
            e.noteOn (note, 1.0f);
            std::set<int> dividers;
            for (int i = 0; i <= 200; ++i)
            {
                e.setPitchBendSemitones (2.0 * i / 200.0);
                float l, r; e.processSample (l, r);
                dividers.insert (e.getChannelDivider (0));
            }
            return (int) dividers.size();
        };
        const int atA3 = countDividers (57), atA5 = countDividers (81);
        std::printf ("  distinct dividers over a +2 st bend: A3 = %d, A5 = %d\n", atA3, atA5);
        check (atA3 > 30 && atA3 < 200, "Bend at A3 moves in discrete divider steps");
        check (atA5 > 3 && atA5 < atA3, "Bend steps are coarser at A5 than at A3");
    }

    // Smooth pitch with Divider Quantize OFF: bend +2 st at A4.
    {
        auto cp = baseParams(); cp.dividerQuantize = false;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 1.0f);
        e.setPitchBendSemitones (2.0);
        auto b = renderEngine (e, 0.5);
        const double f = measureFreq (b.l, 4800, 24000);
        std::printf ("  A4 +2 st smooth freq = %.2f Hz\n", f);
        check (std::abs (f - 493.88) / 493.88 < 0.01, "Smooth bend +2 st reaches ~493.9 Hz");
    }

    // Attenuation table: each step is -2 dB from the previous, step 15 silent.
    {
        bool okSteps = true;
        double prev = 0.0;
        for (int step = 0; step <= 15; ++step)
        {
            auto cp = baseParams();
            cp.levelStep[0] = step;
            cp.pan[0] = -1.0f; // full left so the pan law does not scale the measurement
            PsgEngine e; e.prepare (SR); e.setParams (cp);
            e.noteOn (69, 1.0f);
            auto b = renderEngine (e, 0.3);
            const double peak = peakOf (b.l, 4800, 14400);
            if (step == 15)
            {
                check (peak == 0.0, "Attenuator step 15 is digital silence");
                break;
            }
            if (step > 0)
            {
                const double db = 20.0 * std::log10 (peak / prev);
                if (std::abs (db - (-2.0)) > 0.3) okSteps = false;
            }
            if (step == 0)
                check (std::abs (peak - 1.0) < 0.01, "Attenuator step 0 peak is 1.0 (full left)");
            prev = peak;
        }
        check (okSteps, "Attenuator steps are -2 dB each within 0.3 dB");
    }

    // Envelope steps: ON crosses only attenuator-step gains; OFF is smooth.
    {
        auto collectAmplitudes = [] (bool stepsOn)
        {
            auto cp = baseParams();
            cp.envSteps = stepsOn;
            cp.attack = 1.0f; cp.decay = 1.0f; cp.sustain = 100.0f;
            cp.pan[0] = -1.0f;
            PsgEngine e; e.prepare (SR); e.setParams (cp);
            e.noteOn (69, 1.0f);
            auto b = renderEngine (e, 0.95);
            std::set<int> rounded;
            for (auto s : b.l) rounded.insert ((int) std::lround (std::abs (s) * 10000.0));
            return rounded;
        };
        const auto stepped = collectAmplitudes (true);
        bool allOnSteps = true;
        for (int v : stepped)
        {
            const double amp = v / 10000.0;
            bool onStep = amp < 0.0001;
            for (int s = 0; s < 15 && ! onStep; ++s)
                if (std::abs (amp - attenGain (s)) < 0.002) onStep = true;
            if (! onStep) allOnSteps = false;
        }
        std::printf ("  distinct attack amplitudes: steps ON = %d values\n", (int) stepped.size());
        check (allOnSteps, "Env Steps ON: attack crosses only attenuator-step levels");
        check (stepped.size() >= 10 && stepped.size() <= 16, "Env Steps ON: about 15 step levels");
        const auto smooth = collectAmplitudes (false);
        std::printf ("  distinct attack amplitudes: steps OFF = %d values\n", (int) smooth.size());
        check (smooth.size() > 100, "Env Steps OFF: attack is smooth (many levels)");
    }

    // Release rule: tail length = level at note-off x release time,
    // independent of the Sustain setting.
    {
        auto tailSeconds = [] (float sustainPct, double offAtSeconds)
        {
            auto cp = baseParams();
            cp.attack = 1.0f; cp.decay = 0.5f; cp.sustain = sustainPct; cp.release = 0.3f;
            cp.envSteps = false; cp.pan[0] = -1.0f;
            PsgEngine e; e.prepare (SR); e.setParams (cp);
            e.noteOn (69, 1.0f);
            auto b1 = renderEngine (e, offAtSeconds); // attack reaches ~0.9 at 0.9 s
            e.noteOff (69);
            auto b2 = renderEngine (e, 0.6);
            const int last = lastAbove (b2.l, 0.002f, 0);
            return last < 0 ? 0.0 : (last + 1) / SR;
        };
        const double tSus20 = tailSeconds (20.0f, 0.9);
        const double tSus100 = tailSeconds (100.0f, 0.9);
        std::printf ("  release tails from level ~0.9 (R=0.3): sustain 20%% = %.3f s, sustain 100%% = %.3f s\n", tSus20, tSus100);
        check (std::abs (tSus20 - 0.27) < 0.06, "Release tail = level at note-off x release time");
        check (std::abs (tSus100 - tSus20) < 0.04, "Release tail is independent of the Sustain setting");
        // Note-off from sustain level 0.2: tail ~0.2 x 0.3 = 0.06 s.
        auto cp = baseParams();
        cp.attack = 0.01f; cp.decay = 0.05f; cp.sustain = 20.0f; cp.release = 0.3f;
        cp.envSteps = false; cp.pan[0] = -1.0f;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 1.0f);
        renderEngine (e, 0.3); // settled at sustain 0.2
        e.noteOff (69);
        auto b = renderEngine (e, 0.4);
        const int last = lastAbove (b.l, 0.002f, 0);
        const double tail = last < 0 ? 0.0 : (last + 1) / SR;
        std::printf ("  release tail from sustain 0.2 = %.3f s\n", tail);
        check (std::abs (tail - 0.06) < 0.03, "Release from sustain 0.2 lasts ~0.06 s, not the full 0.3 s");
    }

    // Periodic noise rates: fundamental = shift rate / 16 (Sega ring).
    for (int rateIdx = 0; rateIdx < 3; ++rateIdx)
    {
        auto cp = baseParams();
        cp.noiseMode = noiseLayer; cp.noiseType = 1; cp.noiseRate = rateIdx;
        cp.nAttack = 0.001f; cp.nDecay = 0.05f; cp.nSustain = 100.0f;
        cp.levelStep[0] = 15; // tone silent, noise only
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 1.0f);
        auto b = renderEngine (e, 1.0);
        const double f = measureFreq (b.l, 4800, 48000);
        const double expected = clockHzForIndex (1) / (512.0 * std::pow (2.0, rateIdx)) / 16.0;
        std::printf ("  periodic noise rate idx %d: measured %.2f Hz, expected %.2f Hz (shift %.1f Hz / 16)\n",
                     rateIdx, f, expected, clockHzForIndex (1) / (512.0 * std::pow (2.0, rateIdx)));
        check (std::abs (f - expected) / expected < 0.02, "Periodic noise fundamental = shift rate / 16 within 2%");
        check (std::abs (e.getNoiseShiftRateHz() - clockHzForIndex (1) / (512.0 * std::pow (2.0, rateIdx))) < 1.0,
               "Noise shift rate getter matches the datasheet rate");
    }

    // Noise determinism, variant difference, and reset on rate change.
    {
        auto renderNoise = [] (int variant)
        {
            auto cp = baseParams();
            cp.variant = variant; cp.noiseMode = noiseLayer; cp.noiseType = 0; cp.noiseRate = rate1024;
            cp.nAttack = 0.001f; cp.nDecay = 0.05f; cp.nSustain = 100.0f;
            cp.levelStep[0] = 15;
            PsgEngine e; e.prepare (SR); e.setParams (cp);
            e.noteOn (69, 1.0f);
            return renderEngine (e, 0.25);
        };
        const auto a = renderNoise (variantSega), b2 = renderNoise (variantSega), c = renderNoise (variantTI);
        check (a.l == b2.l, "White noise is deterministic (two fresh engines bit-identical)");
        double diff = 0.0;
        for (size_t i = 0; i < a.l.size(); ++i) diff += std::abs ((double) a.l[i] - (double) c.l[i]);
        std::printf ("  Sega vs TI white noise mean abs diff = %.4f\n", diff / (double) a.l.size());
        check (diff / (double) a.l.size() > 0.1, "Sega and TI variants produce different noise sequences");
    }
    {
        // Render, change rate away and back (register write resets the LFSR),
        // then the sequence must restart aligned with a fresh engine.
        auto cp = baseParams();
        cp.noiseMode = noiseLayer; cp.noiseType = 0; cp.noiseRate = rate1024;
        cp.nAttack = 0.001f; cp.nDecay = 0.05f; cp.nSustain = 100.0f;
        cp.levelStep[0] = 15;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 1.0f);
        renderEngine (e, 0.2);
        auto cp2 = cp; cp2.noiseRate = rate512; e.setParams (cp2);
        e.setParams (cp); // back to /1024: reset happened on each write
        auto after = renderEngine (e, 0.1);
        PsgEngine fresh; fresh.prepare (SR); fresh.setParams (cp);
        fresh.noteOn (69, 1.0f);
        auto freshBuf = renderEngine (fresh, 0.1);
        bool aligned = true;
        for (int i = 480; i < 4800; ++i) // skip the attack/settle head
            if (after.l[(size_t) i] != freshBuf.l[(size_t) i]) { aligned = false; break; }
        check (aligned, "Changing the noise rate resets the LFSR sequence to its start");
    }

    // Voice allocation: Poly3 assignment, oldest steal, reuse after release.
    {
        PsgEngine e; e.prepare (SR); e.setParams (baseParams());
        e.noteOn (60, 1.0f); e.noteOn (64, 1.0f); e.noteOn (67, 1.0f);
        check (e.getVoiceNote (0) == 60 && e.getVoiceNote (1) == 64 && e.getVoiceNote (2) == 67,
               "Poly3: 3 notes occupy channels 1/2/3 in order");
        e.noteOn (72, 1.0f);
        check (e.getVoiceNote (0) == 72, "Poly3: 4th note steals the oldest channel");
        e.noteOff (64);
        e.noteOn (69, 1.0f);
        check (e.getVoiceNote (1) == 69, "Poly3: released channel is reused");
    }

    // Stack: one note sounds all 3 channels; detune shifts the divider.
    {
        auto cp = baseParams(); cp.playMode = playStack; cp.detune2 = 2; cp.octave3 = 12;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 1.0f);
        renderEngine (e, 0.05);
        check (e.getVoiceNote (0) == 69 && e.getVoiceNote (1) == 69 && e.getVoiceNote (2) == 69,
               "Stack: all 3 channels play the note");
        check (e.getChannelDivider (1) == 256, "Stack: Tone 2 divider = base + detune steps (254+2)");
        check (e.getChannelDivider (2) == 127, "Stack: Tone 3 at +12 st has divider 127");
        check (rmsOf (renderEngine (e, 0.2).l, 0, 9600) > 0.1, "Stack: output is sounding");
    }

    // Direct: MIDI channels 1-3 -> tones, channel 4 -> noise.
    {
        auto cp = baseParams(); cp.playMode = playDirect;
        cp.nAttack = 0.001f; cp.nSustain = 100.0f; cp.nDecay = 0.05f;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (60, 1.0f, 2);
        check (e.getVoiceNote (1) == 60 && e.getVoiceNote (0) == -1 && e.getVoiceNote (2) == -1,
               "Direct: MIDI ch 2 plays Tone 2 only");
        e.noteOn (30, 1.0f, 4);
        renderEngine (e, 0.05);
        check (e.isNoiseActive(), "Direct: MIDI ch 4 triggers the noise channel");
        check (std::abs (e.getNoiseShiftRateHz() - clockHzForIndex (1) / 2048.0) < 1.0,
               "Direct: low-third note on ch 4 selects the /2048 noise band");
    }

    // Tone 3 coupling and mute.
    {
        auto cp = baseParams(); cp.playMode = playStack;
        cp.noiseMode = noiseLayer; cp.noiseType = 1; cp.noiseRate = rateTone3; cp.tone3Mute = true;
        cp.nAttack = 0.001f; cp.nDecay = 0.05f; cp.nSustain = 100.0f;
        cp.levelStep[0] = 15; cp.levelStep[1] = 15; cp.levelStep[2] = 0; // only Tone 3 could sound
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 1.0f);
        auto b = renderEngine (e, 1.0);
        const double f = measureFreq (b.l, 4800, 48000);
        std::printf ("  Tone3-coupled periodic noise fundamental = %.2f Hz (expect ~27.5)\n", f);
        check (std::abs (e.getNoiseShiftRateHz() - 440.6) < 2.0, "Tone 3 rate: noise shift clock follows Tone 3 pitch");
        check (std::abs (f - 440.6 / 16.0) / (440.6 / 16.0) < 0.02, "Tone 3-coupled periodic noise tracks Tone 3");
        // Tone 3's own square must be muted: with noise off, output is silent.
        auto cp2 = cp; cp2.noiseMode = noiseOff;
        PsgEngine e2; e2.prepare (SR); e2.setParams (cp2);
        e2.noteOn (69, 1.0f);
        auto b2 = renderEngine (e2, 0.2);
        check (peakOf (b2.l, 0, 9600) == 0.0, "Tone 3 Mute ON: Tone 3 square is silent");
        auto cp3 = cp2; cp3.tone3Mute = false;
        PsgEngine e3; e3.prepare (SR); e3.setParams (cp3);
        e3.noteOn (69, 1.0f);
        auto b3 = renderEngine (e3, 0.2);
        check (peakOf (b3.l, 4800, 9600) > 0.5, "Tone 3 Mute OFF: Tone 3 square sounds again");
    }

    // Vibrato: CC1 at full depth swings pitch by about +/-50 cents (smooth mode).
    {
        auto cp = baseParams(); cp.dividerQuantize = false; cp.lfoRate = 2.0f;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 1.0f);
        e.setModWheel (1.0f);
        double fmin = 1e9, fmax = 0.0;
        for (int w = 0; w < 8; ++w)
        {
            auto b = renderEngine (e, 0.0625);
            const double f = measureFreq (b.l, 200, 3000);
            if (f > 0) { fmin = juce::jmin (fmin, f); fmax = juce::jmax (fmax, f); }
        }
        const double cents = 1200.0 * std::log2 (fmax / fmin);
        std::printf ("  vibrato swing = %.1f cents peak-to-peak (expect ~100)\n", cents);
        check (cents > 70.0 && cents < 130.0, "CC1 vibrato depth is about +/-50 cents at full wheel");
    }

    // Velocity to level: velocity 0.5 lands on an attenuator step (~-6 dB).
    {
        auto cp = baseParams(); cp.velocityToLevel = true; cp.pan[0] = -1.0f;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (69, 0.5f);
        auto b = renderEngine (e, 0.2);
        const double peak = peakOf (b.l, 4800, 9600);
        std::printf ("  velocity 0.5 peak = %.4f (step gain %.4f)\n", peak, attenGain (3));
        check (std::abs (peak - attenGain (3)) < 0.01, "Velocity 0.5 maps to attenuator step 3 (-6 dB)");
    }

    // Extremes: no NaN / divergence.
    {
        auto cp = baseParams();
        cp.attack = 0.001f; cp.decay = 0.001f; cp.sustain = 0.0f; cp.release = 0.005f;
        cp.glide = 1.0f; cp.noiseMode = noiseLayer; cp.noiseType = 0; cp.noiseRate = rate512;
        cp.nAttack = 0.001f; cp.nDecay = 0.001f; cp.nSustain = 100.0f;
        PsgEngine e; e.prepare (SR); e.setParams (cp);
        e.noteOn (108, 1.0f); e.noteOn (24, 1.0f); e.noteOn (60, 1.0f);
        e.setPitchBend (16383); e.setModWheel (1.0f);
        auto b1 = renderEngine (e, 0.5);
        auto cp2 = cp; cp2.clockSel = 0; e.setParams (cp2); // clock switch while held
        auto b2 = renderEngine (e, 0.5);
        check (allFinite (b1) && allFinite (b2), "No NaN at parameter extremes / clock switch while held");
        check (peakOf (b1.l, 0, (int) b1.l.size()) <= 1.0 && peakOf (b2.l, 0, (int) b2.l.size()) <= 1.0,
               "Output stays within 0 dBFS at extremes");
    }

    //==================================================================
    // Processor level: MIDI path, CC120/123, PANIC, presets, state.
    {
        ReviChip89AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        auto out = renderProcessor (proc, 0.5, {
            { 0, juce::MidiMessage::noteOn (1, 69, 0.9f) },
            { 12000, juce::MidiMessage::controllerEvent (1, 123, 0) } });
        check (rmsOf (out, 2000, 11000) > 0.05, "Processor: MIDI note-on produces sound");
        check (peakOf (out, 13000, 24000) == 0.0, "Processor: CC123 silences within a buffer (no tail)");
    }
    {
        ReviChip89AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        auto out = renderProcessor (proc, 0.5, {
            { 0, juce::MidiMessage::noteOn (1, 69, 0.9f) },
            { 12000, juce::MidiMessage::controllerEvent (1, 120, 0) } });
        check (peakOf (out, 13000, 24000) == 0.0, "Processor: CC120 silences everything");
    }
    {
        ReviChip89AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 69, 0.9f), 0);
        proc.processBlock (buf, midi);
        proc.requestPanic();
        juce::MidiBuffer empty;
        buf.clear();
        proc.processBlock (buf, empty);
        double peak = 0.0;
        for (int i = 0; i < 512; ++i) peak = juce::jmax (peak, (double) std::abs (buf.getSample (0, i)));
        check (peak == 0.0, "Processor: PANIC silences everything within one block");
    }
    {
        check (ReviChip89AudioProcessor::factoryPresetNames().size() == 14, "14 factory presets");
        ReviChip89AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        setParam (proc, ReviChip89AudioProcessor::presetParameterID, 10.0f); // Pitched Noise Kit
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi); // applies the preset
        check ((int) getParam (proc, ReviChip89AudioProcessor::noiseRateParameterID) == 3,
               "Preset Pitched Noise Kit sets Noise Rate = Tone 3");
        check ((int) getParam (proc, ReviChip89AudioProcessor::noiseModeParameterID) == 1,
               "Preset Pitched Noise Kit sets Noise Mode = Layer");
        setParam (proc, ReviChip89AudioProcessor::presetParameterID, 12.0f); // TI Classic
        proc.processBlock (buf, midi);
        check ((int) getParam (proc, ReviChip89AudioProcessor::variantParameterID) == 1,
               "Preset TI Classic sets Variant = TI");
    }
    {
        // State round trip including A/B slots, and user presets.
        ReviChip89AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        setParam (proc, ReviChip89AudioProcessor::attackParameterID, 0.5f);
        setParam (proc, ReviChip89AudioProcessor::playModeParameterID, 1.0f);
        proc.setActiveABSlot (1);
        setParam (proc, ReviChip89AudioProcessor::attackParameterID, 0.25f);
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        ReviChip89AudioProcessor proc2;
        proc2.prepareToPlay (SR, 512);
        proc2.setStateInformation (state.getData(), (int) state.getSize());
        check (proc2.getActiveABSlot() == 1, "State round trip keeps the active A/B slot");
        check (std::abs (getParam (proc2, ReviChip89AudioProcessor::attackParameterID) - 0.25f) < 0.01f,
               "State round trip keeps parameter values");
        {
            const auto& slotAValues = proc2.getABSlot (0).values;
            const auto itA = slotAValues.find (ReviChip89AudioProcessor::attackParameterID);
            check (itA != slotAValues.end() && std::abs (itA->second - 0.5f) < 0.01f,
                   "State round trip keeps A/B slot A contents");
        }
        proc2.copyABSlotAToB();
        check (proc2.getABSlot (1) == proc2.getABSlot (0), "A->B copy makes slot B equal slot A");

        const juce::String testName = "TestPreset89";
        if (proc2.userPresetExists (testName)) proc2.deleteUserPreset (testName);
        check (proc2.saveUserPreset (testName), "User preset saves");
        check (proc2.getUserPresetNames().contains (testName), "User preset is listed");
        setParam (proc2, ReviChip89AudioProcessor::attackParameterID, 0.9f);
        check (proc2.loadUserPreset (testName), "User preset loads");
        check (std::abs (getParam (proc2, ReviChip89AudioProcessor::attackParameterID) - 0.25f) < 0.01f,
               "User preset restores its values");
        check (proc2.deleteUserPreset (testName), "User preset deletes");
    }

    std::printf ("\n%d checks, %d failures\n", totalChecks, failures);
    return failures == 0 ? 0 : 1;
}
