#pragma once
#include <JuceHeader.h>
#include "ParameterSnapshot.h"
#include "PluginDSP.h"

// ReviChip 89 processor. Common parts (APVTS, user presets, A/B slots
// persisted in the DAW state) follow the shared template / ReviChip 77
// instrument adaptation; the plugin-specific parts are the parameter
// layout, the factory presets and the sample-accurate MIDI handling.
class ReviChip89AudioProcessor final : public juce::AudioProcessor
{
public:
    ReviChip89AudioProcessor();
    ~ReviChip89AudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }

    // Editor hooks.
    void requestPanic() { panicRequested.store (true); }
    bool isChannelActive (int ch) const { return ch >= 0 && ch < 4 && channelActive[ch].load(); }
    rch9::PsgEngine& getEngineForTest() { return engine; }

    keisoplug::ParameterSnapshot captureParameterSnapshot();
    void applyParameterSnapshot (const keisoplug::ParameterSnapshot& snapshot);
    int getActiveABSlot() const { return activeABSlot; }
    void setActiveABSlot (int slot);
    void copyABSlotAToB();
    const keisoplug::ParameterSnapshot& getABSlot (int slot) const { return slot == 1 ? abSlotB : abSlotA; }
    juce::StringArray getUserPresetNames() const { return keisoplug::listUserPresetNames(); }
    bool userPresetExists (const juce::String& name) const { return keisoplug::userPresetExists (name); }
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name) { return keisoplug::deleteUserPreset (name); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    static constexpr const char* playModeParameterID   = "playMode";
    static constexpr const char* variantParameterID    = "variant";
    static constexpr const char* clockParameterID      = "clockSel";
    static constexpr const char* divQuantParameterID   = "dividerQuantize";
    static constexpr const char* extendedParameterID   = "extendedRange";
    static constexpr const char* attackParameterID     = "attack";
    static constexpr const char* decayParameterID      = "decay";
    static constexpr const char* sustainParameterID    = "sustain";
    static constexpr const char* releaseParameterID    = "release";
    static constexpr const char* envStepsParameterID   = "envSteps";
    static constexpr const char* glideParameterID      = "glide";
    static constexpr const char* lfoRateParameterID    = "lfoRate";
    static constexpr const char* detune2ParameterID    = "detune2";
    static constexpr const char* detune3ParameterID    = "detune3";
    static constexpr const char* octave2ParameterID    = "octave2";
    static constexpr const char* octave3ParameterID    = "octave3";
    static constexpr const char* level1ParameterID     = "level1";
    static constexpr const char* level2ParameterID     = "level2";
    static constexpr const char* level3ParameterID     = "level3";
    static constexpr const char* pan1ParameterID       = "pan1";
    static constexpr const char* pan2ParameterID       = "pan2";
    static constexpr const char* pan3ParameterID       = "pan3";
    static constexpr const char* noiseModeParameterID  = "noiseMode";
    static constexpr const char* trigNoteParameterID   = "triggerNote";
    static constexpr const char* noiseTypeParameterID  = "noiseType";
    static constexpr const char* noiseRateParameterID  = "noiseRate";
    static constexpr const char* t3MuteParameterID     = "tone3Mute";
    static constexpr const char* nAttackParameterID    = "nAttack";
    static constexpr const char* nDecayParameterID     = "nDecay";
    static constexpr const char* nSustainParameterID   = "nSustain";
    static constexpr const char* nReleaseParameterID   = "nRelease";
    static constexpr const char* nLevelParameterID     = "noiseLevel";
    static constexpr const char* nPanParameterID       = "noisePan";
    static constexpr const char* velocityParameterID   = "velocityToLevel";
    static constexpr const char* masterParameterID     = "master";
    static constexpr const char* presetParameterID     = "preset";

    static const juce::StringArray& factoryPresetNames();

private:
    void applyPresetIfChanged();
    void setParameterValue (const char* parameterID, float plainValue);
    rch9::PsgParams readPsgParams();

    juce::AudioProcessorValueTreeState apvts;
    rch9::PsgEngine engine;
    double currentSampleRate = 44100.0;
    int lastPreset = -1;
    std::atomic<bool> panicRequested { false };
    std::atomic<bool> channelActive[4] {};

    keisoplug::ParameterSnapshot abSlotA, abSlotB;
    int activeABSlot = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviChip89AudioProcessor)
};
