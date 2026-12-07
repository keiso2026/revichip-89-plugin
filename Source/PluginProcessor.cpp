#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
float logSkew (float min, float max)
{
    const double mid = std::sqrt ((double) min * (double) max);
    return (float) (std::log (0.5) / std::log ((mid - min) / ((double) max - min)));
}
juce::NormalisableRange<float> logRange (float min, float max, float interval = 0.0f)
{
    return juce::NormalisableRange<float> (min, max, interval, logSkew (min, max));
}
juce::AudioParameterFloatAttributes secAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel ("s")
        .withStringFromValueFunction ([] (float v, int)
        {
            if (v < 1.0f) return juce::String ((int) std::lround (v * 1000.0f)) + " ms";
            return juce::String (v, 2) + " s";
        });
}
juce::AudioParameterFloatAttributes dbStepAttributes()
{
    // Channel level in the chip's own attenuator steps, shown as dB.
    return juce::AudioParameterFloatAttributes().withLabel ("dB")
        .withStringFromValueFunction ([] (float v, int)
        {
            const int step = (int) std::lround (v);
            if (step >= 15) return juce::String ("OFF");
            return juce::String (-2 * step) + " dB";
        });
}
juce::AudioParameterFloatAttributes panAttributes()
{
    return juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int)
        {
            if (std::abs (v) < 0.01f) return juce::String ("C");
            if (v < 0.0f) return "L" + juce::String ((int) std::lround (-v * 100.0f));
            return "R" + juce::String ((int) std::lround (v * 100.0f));
        });
}
} // namespace

const juce::StringArray& ReviChip89AudioProcessor::factoryPresetNames()
{
    static const juce::StringArray names { "Init", "SMS Lead", "Chiptune Bass", "Fifth Stack",
        "Detuned Unison", "Three-Part Organ", "Arp Friend", "Noise Hat", "Noise Snare",
        "Buzz Bass", "Pitched Noise Kit", "Explosion", "TI Classic", "Game Gear Wide" };
    return names;
}

ReviChip89AudioProcessor::ReviChip89AudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
}
ReviChip89AudioProcessor::~ReviChip89AudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout ReviChip89AudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = juce::AudioParameterFloatAttributes().withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)) + " %"; });
    auto steps = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)); });

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { playModeParameterID, 1 },
        "Play Mode", rch9::playModeNames(), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { variantParameterID, 1 },
        "Variant", rch9::variantNames(), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { clockParameterID, 1 },
        "Master Clock", rch9::clockNames(), 1));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { divQuantParameterID, 1 }, "Divider Quantize", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { extendedParameterID, 1 }, "Extended Range", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { attackParameterID, 1 },
        "Attack", logRange (0.001f, 2.0f, 0.0001f), 0.002f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { decayParameterID, 1 },
        "Decay", logRange (0.001f, 2.0f, 0.0001f), 0.15f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { sustainParameterID, 1 },
        "Sustain", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 100.0f, pct));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { releaseParameterID, 1 },
        "Release", logRange (0.005f, 2.0f, 0.0001f), 0.05f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { envStepsParameterID, 1 }, "Env Steps", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { glideParameterID, 1 },
        "Glide", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { lfoRateParameterID, 1 },
        "LFO Rate", juce::NormalisableRange<float> (1.0f, 10.0f, 0.1f), 5.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " Hz"; })));

    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { detune2ParameterID, 1 },
        "Tone 2 Detune", -8, 8, 0));
    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { detune3ParameterID, 1 },
        "Tone 3 Detune", -8, 8, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { octave2ParameterID, 1 },
        "Tone 2 Octave", rch9::octaveNames(), 1));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { octave3ParameterID, 1 },
        "Tone 3 Octave", rch9::octaveNames(), 1));

    for (auto [id, name] : { std::pair { level1ParameterID, "Level T1" }, std::pair { level2ParameterID, "Level T2" },
                             std::pair { level3ParameterID, "Level T3" }, std::pair { nLevelParameterID, "Noise Level" } })
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 },
            name, juce::NormalisableRange<float> (0.0f, 15.0f, 1.0f), 0.0f, dbStepAttributes()));
    juce::ignoreUnused (steps);
    for (auto [id, name] : { std::pair { pan1ParameterID, "Pan T1" }, std::pair { pan2ParameterID, "Pan T2" },
                             std::pair { pan3ParameterID, "Pan T3" }, std::pair { nPanParameterID, "Noise Pan" } })
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 },
            name, juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f, panAttributes()));

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { noiseModeParameterID, 1 },
        "Noise Mode", rch9::noiseModeNames(), 0));
    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { trigNoteParameterID, 1 },
        "Trigger Note", 0, 127, 36));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { noiseTypeParameterID, 1 },
        "Noise Type", rch9::noiseTypeNames(), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { noiseRateParameterID, 1 },
        "Noise Rate", rch9::noiseRateNames(), 1));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { t3MuteParameterID, 1 }, "Tone 3 Mute", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { nAttackParameterID, 1 },
        "Noise Attack", logRange (0.001f, 1.0f, 0.0001f), 0.001f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { nDecayParameterID, 1 },
        "Noise Decay", logRange (0.001f, 2.0f, 0.0001f), 0.12f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { nSustainParameterID, 1 },
        "Noise Sustain", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 0.0f, pct));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { nReleaseParameterID, 1 },
        "Noise Release", logRange (0.005f, 1.0f, 0.0001f), 0.03f, secAttributes()));

    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { velocityParameterID, 1 }, "Velocity to Level", true));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { masterParameterID, 1 },
        "Master", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { presetParameterID, 1 },
        "Preset", factoryPresetNames(), 0));
    return layout;
}

void ReviChip89AudioProcessor::setParameterValue (const char* id, float v)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

namespace
{
const char* const snapIDs[] = {
    ReviChip89AudioProcessor::playModeParameterID, ReviChip89AudioProcessor::variantParameterID,
    ReviChip89AudioProcessor::clockParameterID, ReviChip89AudioProcessor::divQuantParameterID,
    ReviChip89AudioProcessor::extendedParameterID, ReviChip89AudioProcessor::attackParameterID,
    ReviChip89AudioProcessor::decayParameterID, ReviChip89AudioProcessor::sustainParameterID,
    ReviChip89AudioProcessor::releaseParameterID, ReviChip89AudioProcessor::envStepsParameterID,
    ReviChip89AudioProcessor::glideParameterID, ReviChip89AudioProcessor::lfoRateParameterID,
    ReviChip89AudioProcessor::detune2ParameterID, ReviChip89AudioProcessor::detune3ParameterID,
    ReviChip89AudioProcessor::octave2ParameterID, ReviChip89AudioProcessor::octave3ParameterID,
    ReviChip89AudioProcessor::level1ParameterID, ReviChip89AudioProcessor::level2ParameterID,
    ReviChip89AudioProcessor::level3ParameterID, ReviChip89AudioProcessor::pan1ParameterID,
    ReviChip89AudioProcessor::pan2ParameterID, ReviChip89AudioProcessor::pan3ParameterID,
    ReviChip89AudioProcessor::noiseModeParameterID, ReviChip89AudioProcessor::trigNoteParameterID,
    ReviChip89AudioProcessor::noiseTypeParameterID, ReviChip89AudioProcessor::noiseRateParameterID,
    ReviChip89AudioProcessor::t3MuteParameterID, ReviChip89AudioProcessor::nAttackParameterID,
    ReviChip89AudioProcessor::nDecayParameterID, ReviChip89AudioProcessor::nSustainParameterID,
    ReviChip89AudioProcessor::nReleaseParameterID, ReviChip89AudioProcessor::nLevelParameterID,
    ReviChip89AudioProcessor::nPanParameterID, ReviChip89AudioProcessor::velocityParameterID,
    ReviChip89AudioProcessor::masterParameterID
};
} // namespace

keisoplug::ParameterSnapshot ReviChip89AudioProcessor::captureParameterSnapshot()
{
    keisoplug::ParameterSnapshot s; s.initialised = true;
    for (auto* id : snapIDs)
        if (auto* r = apvts.getRawParameterValue (id))
            s.values[id] = r->load();
    return s;
}

void ReviChip89AudioProcessor::applyParameterSnapshot (const keisoplug::ParameterSnapshot& s)
{
    if (! s.initialised) return;
    for (auto* id : snapIDs)
    {
        auto it = s.values.find (id);
        if (it != s.values.end())
            setParameterValue (id, it->second);
    }
}

void ReviChip89AudioProcessor::setActiveABSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeABSlot) return;
    auto cur = captureParameterSnapshot();
    (activeABSlot == 0 ? abSlotA : abSlotB) = cur;
    activeABSlot = slot;
    auto& incoming = (slot == 0 ? abSlotA : abSlotB);
    if (! incoming.initialised) incoming = cur;
    else applyParameterSnapshot (incoming);
}

void ReviChip89AudioProcessor::copyABSlotAToB()
{
    if (activeABSlot == 0 || ! abSlotA.initialised)
        abSlotA = captureParameterSnapshot();
    abSlotB = abSlotA;
}

bool ReviChip89AudioProcessor::saveUserPreset (const juce::String& n)
{
    return keisoplug::saveUserPreset (n, captureParameterSnapshot());
}

bool ReviChip89AudioProcessor::loadUserPreset (const juce::String& n)
{
    keisoplug::ParameterSnapshot s;
    if (! keisoplug::loadUserPreset (n, s)) return false;
    applyParameterSnapshot (s);
    return true;
}

//==============================================================================
// Factory presets (SPEC section 7). Applied only on selection. Every field
// is set, so switching presets is deterministic. octave fields store the
// choice index (0 = -12, 1 = 0, 2 = +12).
namespace
{
struct PresetDef
{
    int playMode, variant, clockSel; bool divQuant, extended;
    float attack, decay, sustain, release; bool envSteps; float glide, lfoRate;
    int det2, det3, oct2, oct3;
    float lvl1, lvl2, lvl3, pan1, pan2, pan3;
    int noiseMode, trigNote, noiseType, noiseRate; bool t3Mute;
    float nAttack, nDecay, nSustain, nRelease, nLevel, nPan;
    bool velToLevel;
};
const PresetDef factoryPresets[14] = {
    // Init
    { 0, 0, 1, true, true,  0.002f, 0.15f, 100.0f, 0.05f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // SMS Lead
    { 0, 0, 1, true, true,  0.003f, 0.20f, 90.0f, 0.12f, true, 0.0f, 6.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // Chiptune Bass (Stack, Tone 2 one octave down)
    { 1, 0, 1, true, true,  0.001f, 0.08f, 70.0f, 0.04f, true, 0.0f, 5.0f,  0, 0, 0, 1,  0,1,3, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // Fifth Stack (see PROGRESS.md: a true +7 st fifth is not representable
    // with the spec's -12/0/+12 octave switches; Tone 3 is stacked +12 with
    // a +8-step detune and Tone 2 detuned +3 steps as the approximation)
    { 1, 0, 1, true, true,  0.002f, 0.15f, 100.0f, 0.06f, true, 0.0f, 5.0f,  3, 8, 1, 2,  0,1,1, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // Detuned Unison
    { 1, 0, 1, true, true,  0.080f, 0.20f, 100.0f, 0.10f, true, 0.0f, 5.0f,  1, 2, 1, 1,  0,0,0, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // Three-Part Organ
    { 0, 0, 1, true, true,  0.005f, 0.30f, 100.0f, 0.30f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // Arp Friend
    { 0, 0, 1, true, true,  0.001f, 0.03f, 20.0f, 0.02f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // Noise Hat
    { 0, 0, 1, true, true,  0.001f, 0.10f, 60.0f, 0.04f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  1, 36, 0, 0, true,  0.001f, 0.05f, 0.0f, 0.02f, 2, 0.0f,  true },
    // Noise Snare
    { 0, 0, 1, true, true,  0.001f, 0.08f, 30.0f, 0.04f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  1, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 1, 0.0f,  true },
    // Buzz Bass (periodic noise as a voice, Key mode)
    { 0, 0, 1, true, true,  0.002f, 0.15f, 100.0f, 0.05f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  2, 36, 1, 2, true,  0.002f, 0.30f, 80.0f, 0.08f, 0, 0.0f,  true },
    // Pitched Noise Kit (noise clocked from Tone 3, Tone 3 muted)
    { 0, 0, 1, true, true,  0.001f, 0.10f, 80.0f, 0.04f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  1, 36, 0, 3, true,  0.001f, 0.10f, 0.0f, 0.03f, 1, 0.0f,  true },
    // Explosion (Key mode, long white-noise decay)
    { 0, 0, 1, true, true,  0.002f, 0.15f, 100.0f, 0.05f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  2, 36, 0, 2, true,  0.003f, 1.20f, 0.0f, 0.30f, 0, 0.0f,  true },
    // TI Classic
    { 0, 1, 1, true, true,  0.002f, 0.15f, 100.0f, 0.05f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, 0,0,0,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
    // Game Gear Wide
    { 0, 0, 1, true, true,  0.002f, 0.15f, 90.0f, 0.15f, true, 0.0f, 5.0f,  0, 0, 1, 1,  0,0,0, -0.7f, 0.0f, 0.7f,  0, 36, 0, 1, true,  0.001f, 0.12f, 0.0f, 0.03f, 0, 0.0f,  true },
};
} // namespace

void ReviChip89AudioProcessor::applyPresetIfChanged()
{
    auto* presetParam = apvts.getRawParameterValue (presetParameterID);
    const int p = (int) presetParam->load();
    if (lastPreset < 0) { lastPreset = p; return; }
    if (p == lastPreset) return;
    lastPreset = p;
    const auto& pr = factoryPresets[juce::jlimit (0, 13, p)];
    setParameterValue (playModeParameterID, (float) pr.playMode);
    setParameterValue (variantParameterID, (float) pr.variant);
    setParameterValue (clockParameterID, (float) pr.clockSel);
    setParameterValue (divQuantParameterID, pr.divQuant ? 1.0f : 0.0f);
    setParameterValue (extendedParameterID, pr.extended ? 1.0f : 0.0f);
    setParameterValue (attackParameterID, pr.attack);
    setParameterValue (decayParameterID, pr.decay);
    setParameterValue (sustainParameterID, pr.sustain);
    setParameterValue (releaseParameterID, pr.release);
    setParameterValue (envStepsParameterID, pr.envSteps ? 1.0f : 0.0f);
    setParameterValue (glideParameterID, pr.glide);
    setParameterValue (lfoRateParameterID, pr.lfoRate);
    setParameterValue (detune2ParameterID, (float) pr.det2);
    setParameterValue (detune3ParameterID, (float) pr.det3);
    setParameterValue (octave2ParameterID, (float) pr.oct2);
    setParameterValue (octave3ParameterID, (float) pr.oct3);
    setParameterValue (level1ParameterID, pr.lvl1);
    setParameterValue (level2ParameterID, pr.lvl2);
    setParameterValue (level3ParameterID, pr.lvl3);
    setParameterValue (pan1ParameterID, pr.pan1);
    setParameterValue (pan2ParameterID, pr.pan2);
    setParameterValue (pan3ParameterID, pr.pan3);
    setParameterValue (noiseModeParameterID, (float) pr.noiseMode);
    setParameterValue (trigNoteParameterID, (float) pr.trigNote);
    setParameterValue (noiseTypeParameterID, (float) pr.noiseType);
    setParameterValue (noiseRateParameterID, (float) pr.noiseRate);
    setParameterValue (t3MuteParameterID, pr.t3Mute ? 1.0f : 0.0f);
    setParameterValue (nAttackParameterID, pr.nAttack);
    setParameterValue (nDecayParameterID, pr.nDecay);
    setParameterValue (nSustainParameterID, pr.nSustain);
    setParameterValue (nReleaseParameterID, pr.nRelease);
    setParameterValue (nLevelParameterID, pr.nLevel);
    setParameterValue (nPanParameterID, pr.nPan);
    setParameterValue (velocityParameterID, pr.velToLevel ? 1.0f : 0.0f);
    setParameterValue (masterParameterID, 0.0f);
}

rch9::PsgParams ReviChip89AudioProcessor::readPsgParams()
{
    rch9::PsgParams cp;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    cp.playMode = (int) get (playModeParameterID);
    cp.variant = (int) get (variantParameterID);
    cp.clockSel = (int) get (clockParameterID);
    cp.dividerQuantize = get (divQuantParameterID) > 0.5f;
    cp.extendedRange = get (extendedParameterID) > 0.5f;
    cp.attack = get (attackParameterID);
    cp.decay = get (decayParameterID);
    cp.sustain = get (sustainParameterID);
    cp.release = get (releaseParameterID);
    cp.envSteps = get (envStepsParameterID) > 0.5f;
    cp.glide = get (glideParameterID);
    cp.lfoRate = get (lfoRateParameterID);
    cp.detune2 = (int) get (detune2ParameterID);
    cp.detune3 = (int) get (detune3ParameterID);
    static const int octSemis[3] = { -12, 0, 12 };
    cp.octave2 = octSemis[juce::jlimit (0, 2, (int) get (octave2ParameterID))];
    cp.octave3 = octSemis[juce::jlimit (0, 2, (int) get (octave3ParameterID))];
    cp.levelStep[0] = (int) std::lround (get (level1ParameterID));
    cp.levelStep[1] = (int) std::lround (get (level2ParameterID));
    cp.levelStep[2] = (int) std::lround (get (level3ParameterID));
    cp.pan[0] = get (pan1ParameterID);
    cp.pan[1] = get (pan2ParameterID);
    cp.pan[2] = get (pan3ParameterID);
    cp.noiseMode = (int) get (noiseModeParameterID);
    cp.triggerNote = (int) get (trigNoteParameterID);
    cp.noiseType = (int) get (noiseTypeParameterID);
    cp.noiseRate = (int) get (noiseRateParameterID);
    cp.tone3Mute = get (t3MuteParameterID) > 0.5f;
    cp.nAttack = get (nAttackParameterID);
    cp.nDecay = get (nDecayParameterID);
    cp.nSustain = get (nSustainParameterID);
    cp.nRelease = get (nReleaseParameterID);
    cp.noiseLevelStep = (int) std::lround (get (nLevelParameterID));
    cp.noisePan = get (nPanParameterID);
    cp.velocityToLevel = get (velocityParameterID) > 0.5f;
    cp.masterDb = get (masterParameterID);
    return cp;
}

void ReviChip89AudioProcessor::prepareToPlay (double sr, int)
{
    currentSampleRate = sr;
    engine.prepare (sr);
    // Remember the current preset index so a selection made before the
    // first block still applies, while an unchanged one does not.
    lastPreset = (int) apvts.getRawParameterValue (presetParameterID)->load();
}

void ReviChip89AudioProcessor::releaseResources() {}

bool ReviChip89AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ReviChip89AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    applyPresetIfChanged();
    engine.setParams (readPsgParams());

    if (panicRequested.exchange (false))
        engine.panic();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples == 0 || numChannels == 0) return;

    int pos = 0;
    auto renderRange = [&] (int from, int to)
    {
        for (int n = from; n < to; ++n)
        {
            float l = 0.0f, r = 0.0f;
            engine.processSample (l, r);
            buffer.setSample (0, n, l);
            if (numChannels > 1) buffer.setSample (1, n, r);
        }
    };

    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        const int at = juce::jlimit (0, numSamples, metadata.samplePosition);
        if (at > pos) { renderRange (pos, at); pos = at; }

        if (msg.isNoteOn())
            engine.noteOn (msg.getNoteNumber(), msg.getFloatVelocity(), msg.getChannel());
        else if (msg.isNoteOff())
            engine.noteOff (msg.getNoteNumber(), msg.getChannel());
        else if (msg.isPitchWheel())
            engine.setPitchBend (msg.getPitchWheelValue());
        else if (msg.isController())
        {
            if (msg.getControllerNumber() == 1)
                engine.setModWheel (msg.getControllerValue() / 127.0f);
            else if (msg.getControllerNumber() == 120 || msg.getControllerNumber() == 123)
                engine.allNotesOff();
        }
    }
    renderRange (pos, numSamples);

    for (int ch = 0; ch < 3; ++ch)
        channelActive[ch].store (engine.isVoiceActive (ch));
    channelActive[3].store (engine.isNoiseActive());
}

juce::AudioProcessorEditor* ReviChip89AudioProcessor::createEditor()
{
    return new ReviChip89AudioProcessorEditor (*this);
}

void ReviChip89AudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto state = apvts.copyState(); state.isValid())
    {
        juce::ValueTree ab ("ABState");
        ab.setProperty ("activeSlot", activeABSlot, nullptr);
        ab.setProperty ("slotA", keisoplug::snapshotToJSONString (abSlotA), nullptr);
        ab.setProperty ("slotB", keisoplug::snapshotToJSONString (abSlotB), nullptr);
        state.addChild (ab, -1, nullptr);
        std::unique_ptr<juce::XmlElement> xml (state.createXml());
        copyXmlToBinary (*xml, dest);
    }
}

void ReviChip89AudioProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        auto ab = tree.getChildWithName ("ABState");
        abSlotA = {}; abSlotB = {}; activeABSlot = 0;
        if (ab.isValid())
        {
            abSlotA = keisoplug::snapshotFromJSONString (ab.getProperty ("slotA", "").toString());
            abSlotB = keisoplug::snapshotFromJSONString (ab.getProperty ("slotB", "").toString());
            activeABSlot = juce::jlimit (0, 1, (int) ab.getProperty ("activeSlot", 0));
        }
        apvts.replaceState (tree);
        // The restored state already carries its parameter values; do not
        // re-apply the factory preset it names on the next block.
        lastPreset = (int) apvts.getRawParameterValue (presetParameterID)->load();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReviChip89AudioProcessor();
}
