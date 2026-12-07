#include "PluginProcessor.h"
#include "PluginEditor.h"

// Layout budget (window 840 x 520, padding 14 -> inner 812 x 492):
//  Vertical: title 28 + gap 6 + selector 28 + gap 8 + row1 176
//  + gap 8 + row2 176 + gap 8 + output strip 54 = 492 exactly.
//  Title row: title 400 + PANIC 90 at the right <= 812.
//  Selector row: Preset label 50 + combo 250 + gap 10 + A 26 + gap 4
//  + copy 28 + gap 4 + B 26 (=88) + gap 10 + Divider Quantize 120
//  + gap 6 + Extended 110 + gap 6 + Velocity to Level 150 = 800 <= 812.
//  Rows are two cells of 402 with an 8 px gap: 402 + 8 + 402 = 812.
//  TONE cell (176): header 18 (with Env Steps toggle at the right)
//  + knob row 80 (4 knobs x 100: label 16 + slider 64)
//  + knob row 72 (2 knobs x 100) = 170 <= 176.
//  NOISE cell (176): header 18 + combo row 26 + combo row 26
//  + knob row 80 (4 x 100) = 150 <= 176.
//  CHANNELS cell (176): header 18 + lamp row 16 + level knob row 70
//  (label 14 + slider 56) + pan knob row 70 = 174 <= 176.
//  GLOBAL/STACK cell (176): header 18 + Mode segmented row 26
//  + Variant/Clock segmented row 26 + knob row 70 (3 x 133)
//  + octave combo row 26 = 166 <= 176.
//  Output strip (54): Master label 60 + slider 560 + version 120
//  at the right = 740 <= 812.
ReviChip89AudioProcessorEditor::ReviChip89AudioProcessorEditor (ReviChip89AudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    auto& apvts = audioProcessor.getValueTreeState();

    titleLabel.setText ("ReviChip 89", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::whitesmoke);
    addAndMakeVisible (titleLabel);

    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    addAndMakeVisible (panicButton);
    panicButton.onClick = [this] { audioProcessor.requestPanic(); };

    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    presetLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (presetBox);
    rebuildPresetMenu();
    presetBox.onChange = [this] { handlePresetSelection(); };

    for (auto* b : { &abButtonA, &abButtonB })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (*b);
    }
    abButtonA.onClick = [this] { audioProcessor.setActiveABSlot (0); updateABButtons(); };
    abButtonB.onClick = [this] { audioProcessor.setActiveABSlot (1); updateABButtons(); };
    abCopyButton.setButtonText (">");
    abCopyButton.setTitle ("Copy A to B");
    abCopyButton.setTooltip ("Copy A to B");
    abCopyButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    abCopyButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    abCopyButton.onClick = [this] { audioProcessor.copyABSlotAToB(); updateABButtons(); };
    addAndMakeVisible (abCopyButton);
    updateABButtons();

    for (auto* t : { &divQuantToggle, &extendedToggle, &envStepsToggle, &velocityToggle, &t3MuteToggle })
    {
        t->setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
        t->setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
        addAndMakeVisible (*t);
    }
    divQuantAtt = std::make_unique<ButtonAttachment> (apvts, ReviChip89AudioProcessor::divQuantParameterID, divQuantToggle);
    extendedAtt = std::make_unique<ButtonAttachment> (apvts, ReviChip89AudioProcessor::extendedParameterID, extendedToggle);
    envStepsAtt = std::make_unique<ButtonAttachment> (apvts, ReviChip89AudioProcessor::envStepsParameterID, envStepsToggle);
    velocityAtt = std::make_unique<ButtonAttachment> (apvts, ReviChip89AudioProcessor::velocityParameterID, velocityToggle);
    t3MuteAtt = std::make_unique<ButtonAttachment> (apvts, ReviChip89AudioProcessor::t3MuteParameterID, t3MuteToggle);

    static const char* sectionNames[4] = { "TONE", "NOISE", "CHANNELS", "GLOBAL / STACK" };
    for (int i = 0; i < 4; ++i)
    {
        sectionLabels[i].setText (sectionNames[i], juce::dontSendNotification);
        sectionLabels[i].setFont (juce::FontOptions (13.0f, juce::Font::bold));
        sectionLabels[i].setColour (juce::Label::textColourId, juce::Colour (0xff4da3ff));
        addAndMakeVisible (sectionLabels[i]);
    }

    // Segmented selectors: Play Mode / Variant / Clock.
    {
        static const char* modeNames[3] = { "Poly3", "Stack", "Direct" };
        setupSegmented (modeButtons, 3, modeNames, 3001);
        for (int i = 0; i < 3; ++i)
            modeButtons[i].onClick = [this, i] { setChoiceParam (ReviChip89AudioProcessor::playModeParameterID, i); };
        static const char* variantNames[2] = { "Sega", "TI" };
        setupSegmented (variantButtons, 2, variantNames, 3002);
        for (int i = 0; i < 2; ++i)
            variantButtons[i].onClick = [this, i] { setChoiceParam (ReviChip89AudioProcessor::variantParameterID, i); };
        static const char* clockNames[3] = { "PAL", "NTSC", "4 MHz" };
        setupSegmented (clockButtons, 3, clockNames, 3003);
        for (int i = 0; i < 3; ++i)
            clockButtons[i].onClick = [this, i] { setChoiceParam (ReviChip89AudioProcessor::clockParameterID, i); };
    }
    static const char* segNames[3] = { "Mode", "Variant", "Clock" };
    for (int i = 0; i < 3; ++i)
    {
        segLabels[i].setText (segNames[i], juce::dontSendNotification);
        segLabels[i].setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        segLabels[i].setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (segLabels[i]);
    }

    // Knobs.
    static const char* knobNames[kNumKnobs] = {
        "Attack", "Decay", "Sustain", "Release", "Glide", "LFO Rate",
        "Level T1", "Level T2", "Level T3", "Noise Level",
        "Pan T1", "Pan T2", "Pan T3", "Noise Pan",
        "T2 Detune", "T3 Detune", "Trig Note",
        "N Attack", "N Decay", "N Sustain", "N Release"
    };
    static const char* knobIDs[kNumKnobs] = {
        ReviChip89AudioProcessor::attackParameterID, ReviChip89AudioProcessor::decayParameterID,
        ReviChip89AudioProcessor::sustainParameterID, ReviChip89AudioProcessor::releaseParameterID,
        ReviChip89AudioProcessor::glideParameterID, ReviChip89AudioProcessor::lfoRateParameterID,
        ReviChip89AudioProcessor::level1ParameterID, ReviChip89AudioProcessor::level2ParameterID,
        ReviChip89AudioProcessor::level3ParameterID, ReviChip89AudioProcessor::nLevelParameterID,
        ReviChip89AudioProcessor::pan1ParameterID, ReviChip89AudioProcessor::pan2ParameterID,
        ReviChip89AudioProcessor::pan3ParameterID, ReviChip89AudioProcessor::nPanParameterID,
        ReviChip89AudioProcessor::detune2ParameterID, ReviChip89AudioProcessor::detune3ParameterID,
        ReviChip89AudioProcessor::trigNoteParameterID,
        ReviChip89AudioProcessor::nAttackParameterID, ReviChip89AudioProcessor::nDecayParameterID,
        ReviChip89AudioProcessor::nSustainParameterID, ReviChip89AudioProcessor::nReleaseParameterID
    };
    for (int i = 0; i < kNumKnobs; ++i)
    {
        setupRotarySlider (knobs[i].slider, knobs[i].label, knobNames[i]);
        knobAtt[i] = std::make_unique<SliderAttachment> (apvts, knobIDs[i], knobs[i].slider);
    }

    // Combo boxes. Items are added explicitly: a ComboBoxAttachment does
    // NOT populate the item list (the ReviChip 77 empty-combo bug).
    static const char* comboNames[cNumCombos] = { "Mode", "Type", "Rate", "T2 Oct", "T3 Oct" };
    combos[cNoiseMode].addItemList (rch9::noiseModeNames(), 1);
    combos[cNoiseType].addItemList (rch9::noiseTypeNames(), 1);
    combos[cNoiseRate].addItemList (rch9::noiseRateNames(), 1);
    combos[cOct2].addItemList (rch9::octaveNames(), 1);
    combos[cOct3].addItemList (rch9::octaveNames(), 1);
    static const char* comboIDs[cNumCombos] = {
        ReviChip89AudioProcessor::noiseModeParameterID, ReviChip89AudioProcessor::noiseTypeParameterID,
        ReviChip89AudioProcessor::noiseRateParameterID, ReviChip89AudioProcessor::octave2ParameterID,
        ReviChip89AudioProcessor::octave3ParameterID
    };
    for (int i = 0; i < cNumCombos; ++i)
    {
        comboLabels[i].setText (comboNames[i], juce::dontSendNotification);
        comboLabels[i].setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        comboLabels[i].setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (comboLabels[i]);
        addAndMakeVisible (combos[i]);
        comboAtt[i] = std::make_unique<ComboBoxAttachment> (apvts, comboIDs[i], combos[i]);
    }

    // Channel activity lamps.
    static const char* lampNames[4] = { "T1", "T2", "T3", "N" };
    for (int i = 0; i < 4; ++i)
    {
        lampLabels[i].setText (lampNames[i], juce::dontSendNotification);
        lampLabels[i].setFont (juce::FontOptions (11.0f));
        lampLabels[i].setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        lampLabels[i].setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (lampLabels[i]);
        addAndMakeVisible (lamps[i]);
    }

    masterLabel.setText ("Master", juce::dontSendNotification);
    masterLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    masterLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (masterLabel);
    masterSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    masterSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 20);
    masterSlider.setColour (juce::Slider::trackColourId, juce::Colour (0xff4da3ff));
    masterSlider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (masterSlider);
    masterAtt = std::make_unique<SliderAttachment> (apvts, ReviChip89AudioProcessor::masterParameterID, masterSlider);

    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);

    setSize (840, 520);
    startTimerHz (15);
}

ReviChip89AudioProcessorEditor::~ReviChip89AudioProcessorEditor() { stopTimer(); }

void ReviChip89AudioProcessorEditor::setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 16);
    slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xff4da3ff));
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3a3a));
    slider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (slider);
    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}

void ReviChip89AudioProcessorEditor::setupSegmented (juce::TextButton* buttons, int count, const char* const* names, int radioGroup)
{
    for (int i = 0; i < count; ++i)
    {
        buttons[i].setButtonText (names[i]);
        buttons[i].setClickingTogglesState (true);
        buttons[i].setRadioGroupId (radioGroup);
        buttons[i].setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        buttons[i].setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        buttons[i].setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        buttons[i].setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (buttons[i]);
    }
    updateSegmentedButtons();
}

void ReviChip89AudioProcessorEditor::setChoiceParam (const char* parameterID, int index)
{
    if (auto* param = audioProcessor.getValueTreeState().getParameter (parameterID))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
        param->endChangeGesture();
    }
}

int ReviChip89AudioProcessorEditor::getChoiceParam (const char* parameterID)
{
    return (int) audioProcessor.getValueTreeState().getRawParameterValue (parameterID)->load();
}

void ReviChip89AudioProcessorEditor::updateSegmentedButtons()
{
    const int mode = getChoiceParam (ReviChip89AudioProcessor::playModeParameterID);
    for (int i = 0; i < 3; ++i)
        if (modeButtons[i].getToggleState() != (i == mode))
            modeButtons[i].setToggleState (i == mode, juce::dontSendNotification);
    const int var = getChoiceParam (ReviChip89AudioProcessor::variantParameterID);
    for (int i = 0; i < 2; ++i)
        if (variantButtons[i].getToggleState() != (i == var))
            variantButtons[i].setToggleState (i == var, juce::dontSendNotification);
    const int clk = getChoiceParam (ReviChip89AudioProcessor::clockParameterID);
    for (int i = 0; i < 3; ++i)
        if (clockButtons[i].getToggleState() != (i == clk))
            clockButtons[i].setToggleState (i == clk, juce::dontSendNotification);
}

void ReviChip89AudioProcessorEditor::timerCallback()
{
    updateSegmentedButtons();
    updateABButtons();
    if (currentUserPresetName.isEmpty())
        refreshPresetSelectionDisplay();
    repaint();
}

void ReviChip89AudioProcessorEditor::updateABButtons()
{
    const bool aActive = audioProcessor.getActiveABSlot() == 0;
    if (abButtonA.getToggleState() != aActive) abButtonA.setToggleState (aActive, juce::dontSendNotification);
    if (abButtonB.getToggleState() == aActive) abButtonB.setToggleState (! aActive, juce::dontSendNotification);
}

namespace
{
constexpr int userPresetIdBase = 1000;
constexpr int saveActionId = 9001;
constexpr int deleteActionId = 9002;
} // namespace

void ReviChip89AudioProcessorEditor::rebuildPresetMenu()
{
    userPresetNames = audioProcessor.getUserPresetNames();
    const auto& factory = ReviChip89AudioProcessor::factoryPresetNames();
    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < factory.size(); ++i)
        presetBox.addItem (factory[i], i + 1);
    if (! userPresetNames.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("User Presets");
        for (int i = 0; i < userPresetNames.size(); ++i)
            presetBox.addItem ("User: " + userPresetNames[i], userPresetIdBase + i);
    }
    presetBox.addSeparator();
    presetBox.addItem ("Save Current as User Preset...", saveActionId);
    presetBox.addItem ("Delete User Preset...", deleteActionId);
    refreshPresetSelectionDisplay();
}

void ReviChip89AudioProcessorEditor::refreshPresetSelectionDisplay()
{
    const auto& factory = ReviChip89AudioProcessor::factoryPresetNames();
    int wantedId = 0;
    if (currentUserPresetName.isNotEmpty())
    {
        const int idx = userPresetNames.indexOf (currentUserPresetName);
        if (idx >= 0) wantedId = userPresetIdBase + idx;
        else currentUserPresetName.clear();
    }
    if (wantedId == 0)
    {
        const int fi = (int) audioProcessor.getValueTreeState().getRawParameterValue (ReviChip89AudioProcessor::presetParameterID)->load();
        wantedId = juce::jlimit (0, factory.size() - 1, fi) + 1;
    }
    if (presetBox.getSelectedId() != wantedId)
        presetBox.setSelectedId (wantedId, juce::dontSendNotification);
}

void ReviChip89AudioProcessorEditor::handlePresetSelection()
{
    const auto& factory = ReviChip89AudioProcessor::factoryPresetNames();
    const int id = presetBox.getSelectedId();
    if (id >= 1 && id <= factory.size())
    {
        currentUserPresetName.clear();
        setChoiceParam (ReviChip89AudioProcessor::presetParameterID, id - 1);
        return;
    }
    if (id >= userPresetIdBase && id < userPresetIdBase + userPresetNames.size())
    {
        const auto name = userPresetNames[id - userPresetIdBase];
        if (audioProcessor.loadUserPreset (name))
            currentUserPresetName = name;
        refreshPresetSelectionDisplay();
        return;
    }
    if (id == saveActionId) { saveUserPresetFlow(); return; }
    if (id == deleteActionId) { deleteUserPresetFlow(); return; }
}

void ReviChip89AudioProcessorEditor::saveUserPresetFlow()
{
    auto* window = new juce::AlertWindow ("Save User Preset", "Enter a name for the current settings:", juce::AlertWindow::NoIcon);
    window->addTextEditor ("name", currentUserPresetName);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        const auto name = keisoplug::sanitiseUserPresetName (window->getTextEditorContents ("name"));
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        auto doSave = [this, name] { if (audioProcessor.saveUserPreset (name)) currentUserPresetName = name; rebuildPresetMenu(); };
        if (audioProcessor.userPresetExists (name) && name != currentUserPresetName)
            juce::AlertWindow::showOkCancelBox (juce::AlertWindow::QuestionIcon, "Overwrite User Preset?",
                "A user preset named \"" + name + "\" already exists. Overwrite it?", "Overwrite", "Cancel", nullptr,
                juce::ModalCallbackFunction::create ([this, doSave] (int c) { if (c == 1) doSave(); else refreshPresetSelectionDisplay(); }));
        else doSave();
    }), true);
}

void ReviChip89AudioProcessorEditor::deleteUserPresetFlow()
{
    if (userPresetNames.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::InfoIcon, "Delete User Preset", "There are no user presets to delete.");
        refreshPresetSelectionDisplay();
        return;
    }
    auto* window = new juce::AlertWindow ("Delete User Preset", "Choose the user preset to delete:", juce::AlertWindow::NoIcon);
    window->addComboBox ("presetList", userPresetNames);
    if (currentUserPresetName.isNotEmpty())
        if (auto* box = window->getComboBoxComponent ("presetList"))
            box->setSelectedItemIndex (userPresetNames.indexOf (currentUserPresetName), juce::dontSendNotification);
    window->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        juce::String name;
        if (auto* box = window->getComboBoxComponent ("presetList"))
        {
            const int idx = box->getSelectedItemIndex();
            if (idx >= 0 && idx < userPresetNames.size()) name = userPresetNames[idx];
        }
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        juce::AlertWindow::showOkCancelBox (juce::AlertWindow::WarningIcon, "Delete User Preset?",
            "Delete the user preset \"" + name + "\"? This cannot be undone.", "Delete", "Cancel", nullptr,
            juce::ModalCallbackFunction::create ([this, name] (int c)
            {
                if (c == 1)
                {
                    audioProcessor.deleteUserPreset (name);
                    if (currentUserPresetName == name) currentUserPresetName.clear();
                }
                rebuildPresetMenu();
            }));
    }), true);
}

void ReviChip89AudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff202024));
    // Channel activity lamps.
    for (int i = 0; i < 4; ++i)
    {
        const auto b = lamps[i].getBounds().toFloat().reduced (2.0f);
        g.setColour (audioProcessor.isChannelActive (i) ? juce::Colour (0xff69f0ae) : juce::Colour (0xff3a3a40));
        g.fillEllipse (b);
    }
}

void ReviChip89AudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (14); // 812 x 492

    // Title row (28)
    auto titleRow = area.removeFromTop (28);
    panicButton.setBounds (titleRow.removeFromRight (90));
    titleLabel.setBounds (titleRow.removeFromLeft (400));
    area.removeFromTop (6);

    // Selector row (28)
    auto sel = area.removeFromTop (28);
    velocityToggle.setBounds (sel.removeFromRight (150)); sel.removeFromRight (6);
    extendedToggle.setBounds (sel.removeFromRight (110)); sel.removeFromRight (6);
    divQuantToggle.setBounds (sel.removeFromRight (130)); sel.removeFromRight (10);
    abButtonB.setBounds (sel.removeFromRight (26)); sel.removeFromRight (4);
    abCopyButton.setBounds (sel.removeFromRight (28)); sel.removeFromRight (4);
    abButtonA.setBounds (sel.removeFromRight (26)); sel.removeFromRight (10);
    presetLabel.setBounds (sel.removeFromLeft (50));
    presetBox.setBounds (sel.removeFromLeft (250));
    area.removeFromTop (8);

    auto placeKnobs = [] (juce::Rectangle<int> row, SliderWithLabel* first, int count, int cellW, int labelH, int sliderH)
    {
        for (int i = 0; i < count; ++i)
        {
            auto c = row.removeFromLeft (cellW);
            first[i].label.setBounds (c.removeFromTop (labelH));
            first[i].slider.setBounds (c.removeFromTop (sliderH));
        }
    };

    // Row 1 (176): TONE | NOISE
    auto row1 = area.removeFromTop (176);
    auto toneCell = row1.removeFromLeft (402);
    row1.removeFromLeft (8);
    auto noiseCell = row1;
    {
        auto head = toneCell.removeFromTop (18);
        envStepsToggle.setBounds (head.removeFromRight (110));
        sectionLabels[0].setBounds (head);
        auto kr = toneCell.removeFromTop (80);
        placeKnobs (kr, &knobs[kAttack], 4, 100, 16, 64);
        auto kr2 = toneCell.removeFromTop (72);
        placeKnobs (kr2, &knobs[kGlide], 2, 100, 16, 56);
    }
    {
        sectionLabels[1].setBounds (noiseCell.removeFromTop (18));
        auto r1 = noiseCell.removeFromTop (26);
        comboLabels[cNoiseMode].setBounds (r1.removeFromLeft (50));
        combos[cNoiseMode].setBounds (r1.removeFromLeft (130)); r1.removeFromLeft (10);
        comboLabels[cNoiseType].setBounds (r1.removeFromLeft (50));
        combos[cNoiseType].setBounds (r1.removeFromLeft (140));
        auto r2 = noiseCell.removeFromTop (26);
        comboLabels[cNoiseRate].setBounds (r2.removeFromLeft (50));
        combos[cNoiseRate].setBounds (r2.removeFromLeft (130)); r2.removeFromLeft (10);
        t3MuteToggle.setBounds (r2.removeFromLeft (130));
        auto kr = noiseCell.removeFromTop (80);
        placeKnobs (kr, &knobs[kNAttack], 4, 100, 16, 64);
    }
    area.removeFromTop (8);

    // Row 2 (176): CHANNELS | GLOBAL / STACK
    auto row2 = area.removeFromTop (176);
    auto chCell = row2.removeFromLeft (402);
    row2.removeFromLeft (8);
    auto glCell = row2;
    {
        sectionLabels[2].setBounds (chCell.removeFromTop (18));
        auto lampRow = chCell.removeFromTop (16);
        for (int i = 0; i < 4; ++i)
        {
            auto seg = lampRow.removeFromLeft (100);
            lamps[i].setBounds (seg.removeFromRight (16).withSizeKeepingCentre (14, 14));
            lampLabels[i].setBounds (seg.removeFromRight (30));
        }
        auto kr = chCell.removeFromTop (70);
        placeKnobs (kr, &knobs[kLvl1], 4, 100, 14, 56);
        auto kr2 = chCell.removeFromTop (70);
        placeKnobs (kr2, &knobs[kPan1], 4, 100, 14, 56);
    }
    {
        sectionLabels[3].setBounds (glCell.removeFromTop (18));
        auto r1 = glCell.removeFromTop (26);
        segLabels[0].setBounds (r1.removeFromLeft (60));
        for (int i = 0; i < 3; ++i) { modeButtons[i].setBounds (r1.removeFromLeft (80)); r1.removeFromLeft (4); }
        auto r2 = glCell.removeFromTop (26);
        segLabels[1].setBounds (r2.removeFromLeft (60));
        for (int i = 0; i < 2; ++i) { variantButtons[i].setBounds (r2.removeFromLeft (56)); r2.removeFromLeft (4); }
        r2.removeFromLeft (6);
        segLabels[2].setBounds (r2.removeFromLeft (44));
        for (int i = 0; i < 3; ++i) { clockButtons[i].setBounds (r2.removeFromLeft (50)); r2.removeFromLeft (3); }
        auto kr = glCell.removeFromTop (70);
        placeKnobs (kr, &knobs[kDet2], 3, 133, 14, 56);
        auto r3 = glCell.removeFromTop (26);
        comboLabels[cOct2].setBounds (r3.removeFromLeft (50));
        combos[cOct2].setBounds (r3.removeFromLeft (130)); r3.removeFromLeft (10);
        comboLabels[cOct3].setBounds (r3.removeFromLeft (50));
        combos[cOct3].setBounds (r3.removeFromLeft (130));
    }
    area.removeFromTop (8);

    // Output strip (54)
    auto outRow = area.removeFromTop (54);
    versionLabel.setBounds (outRow.removeFromRight (120).removeFromBottom (16));
    masterLabel.setBounds (outRow.removeFromLeft (60));
    masterSlider.setBounds (outRow.removeFromLeft (560).withSizeKeepingCentre (560, 30));
}
