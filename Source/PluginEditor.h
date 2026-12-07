#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class ReviChip89AudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReviChip89AudioProcessorEditor (ReviChip89AudioProcessor& processor);
    ~ReviChip89AudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    // Knob indices (order matches knobParamIDs in the .cpp).
    enum KnobIndex
    {
        kAttack = 0, kDecay, kSustain, kRelease, kGlide, kLfoRate,
        kLvl1, kLvl2, kLvl3, kNLevel,
        kPan1, kPan2, kPan3, kNPan,
        kDet2, kDet3, kTrigNote,
        kNAttack, kNDecay, kNSustain, kNRelease,
        kNumKnobs
    };
    enum ComboIndex { cNoiseMode = 0, cNoiseType, cNoiseRate, cOct2, cOct3, cNumCombos };

    void timerCallback() override;
    void setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name);
    void setupSegmented (juce::TextButton* buttons, int count, const char* const* names, int radioGroup);
    void setChoiceParam (const char* parameterID, int index);
    int getChoiceParam (const char* parameterID);
    void updateSegmentedButtons();
    void rebuildPresetMenu();
    void refreshPresetSelectionDisplay();
    void handlePresetSelection();
    void saveUserPresetFlow();
    void deleteUserPresetFlow();
    void updateABButtons();

    ReviChip89AudioProcessor& audioProcessor;

    juce::Label titleLabel, presetLabel, versionLabel;
    juce::Label sectionLabels[4];
    juce::Label comboLabels[5], segLabels[3], masterLabel, lampLabels[4];
    juce::Component lamps[4];
    juce::TextButton panicButton { "PANIC" };
    juce::ComboBox presetBox;
    juce::TextButton abButtonA { "A" }, abCopyButton, abButtonB { "B" };
    juce::ToggleButton divQuantToggle { "Divider Quantize" }, extendedToggle { "Extended" },
                       envStepsToggle { "Env Steps" }, velocityToggle { "Velocity to Level" },
                       t3MuteToggle { "Tone 3 Mute" };

    juce::TextButton modeButtons[3], variantButtons[2], clockButtons[3];

    struct SliderWithLabel { juce::Slider slider; juce::Label label; };
    SliderWithLabel knobs[kNumKnobs];
    juce::Slider masterSlider;
    juce::ComboBox combos[cNumCombos];

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> knobAtt[kNumKnobs], masterAtt;
    std::unique_ptr<ComboBoxAttachment> comboAtt[cNumCombos];
    std::unique_ptr<ButtonAttachment> divQuantAtt, extendedAtt, envStepsAtt, velocityAtt, t3MuteAtt;

    juce::StringArray userPresetNames;
    juce::String currentUserPresetName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviChip89AudioProcessorEditor)
};
