#include "PluginProcessor.h"
#include "PluginEditor.h"
// Layout budget - VERIFY ARITHMETICALLY before every build (FM Synth
// lesson: a knob row once overflowed the window by ~140 px).
// Window 680x712 (v1.2.0, SPEC 5.3j + 5.4 + 5.5), padding 16 ->
// inner 648 wide, y 16..696 (680 high):
//  title 30 + gap6 + selector 28 + gap8 = 72         (y 16..88)
//  combo row (Machine / Tape dropdowns) 28 + gap6 = 34   (..122)
//  Speed row 30 + gap4 = 34                              (..156)
//  Format+Head row 30 + gap6 = 36                        (..192)
//  NR/EQ row 30 + gap6 = 36                              (..228)
//  Cal row 30 + gap6 = 36                                (..264)
//  link row 30 + gap8 = 38                               (..302)
//  deck row 62 + gap4 = 66                               (..368)
//  meter block: gap0 + bar row 20 + gap2 + hint 14
//    + gap6 = 42                                         (..410)
//  knob row A (Drive/Bias/Wow/Noise/Mod Noise) 130
//    + gap6 = 136                                        (..546)
//  knob row B (Mix/Output/Print-Thru/Azimuth) 130        (..676)
//  total used height = 660 <= 680 (20 px spare); the version
//  label sits in the bottom-right corner strip of the padding
//  (y 696..710 of the full window).
//  Selector row: ON toggle 76 + gap8 + B26+4+copy28+4+A26 + gap8
//  = 180 from the right; Preset label 56+6 + combo 200 = 262 from
//  the left; the middle holds Auto Level label 84 + toggle 40
//  (+ gaps 16) = 140; 262 + 140 + 180 = 582 <= 648.
//  Combo row: Machine label 64 + combo 250 + gap12 + Tape label 46
//  + combo 250 = 622 <= 648.
//  Segmented rows (Speed / Cal): row label 70
//  + 3 buttons x 186 + 2 gaps x 6 = 640 <= 648 (8 px spare).
//  Format+Head row: Format label 70 + 3 buttons x 110 + 2 gaps x 6
//  = 412, + gap12 + Head label 40 + 2 buttons x 88 + gap6 = 646
//  <= 648 (2 px spare).
//  NR/EQ row: NR label 70 + NR combo 240 + gap16 + EQ label 50
//  + 2 buttons x 130 + gap6 = 642 <= 648 (6 px spare).
//  Link row: label 70 + 4 buttons x 82 + 3 gaps x 6 = 416, + gap14
//  + Scope label 46 + gap6 + scope combo 160 = 642 <= 648 (6 spare).
//  Deck row: Deck label 56 + combo 110 + gap10 + Track label 46
//  + combo 110 + gap14 + Xtalk column 170 = 516 <= 648.
//  Meter row: label 90 + meter 558 = 648 exactly.
//  Knob row A: 5 knobs x 129 (648/5, last takes the remainder 132).
//  Knob row B: 4 knobs x 162 = 648.
ReviTapeAudioProcessorEditor::ReviTapeAudioProcessorEditor (ReviTapeAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    auto& apvts = audioProcessor.getValueTreeState();
    // Factory preset names come from the preset parameter itself, so
    // the menu can never drift from the processor's list.
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ReviTapeAudioProcessor::presetParameterID)))
        factoryPresetNames = choice->choices;
    titleLabel.setText (JucePlugin_Name, juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::whitesmoke);
    titleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (titleLabel);
    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    presetLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (presetBox);
    rebuildPresetMenu();
    presetBox.onChange = [this] { handlePresetSelection(); };
    for (auto* b : { &abButtonA, &abButtonB })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (*b);
    }
    abButtonA.onClick = [this] { audioProcessor.setActiveABSlot (0); updateABButtons(); };
    abButtonB.onClick = [this] { audioProcessor.setActiveABSlot (1); updateABButtons(); };
    // ">" ASCII at 28 px wide - do NOT change back to U+2192: it
    // rendered as "..." in Studio One (ReviComp 2A bug, fixed v1.0.1).
    abCopyButton.setButtonText (">");
    abCopyButton.setTitle ("Copy A to B"); abCopyButton.setTooltip ("Copy A to B");
    abCopyButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    abCopyButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    abCopyButton.onClick = [this] { audioProcessor.copyABSlotAToB(); updateABButtons(); };
    addAndMakeVisible (abCopyButton);
    updateABButtons();
    powerToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
    powerToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
    powerToggle.setToggleState (apvts.getRawParameterValue (ReviTapeAudioProcessor::bypassParameterID)->load() < 0.5f, juce::dontSendNotification);
    powerToggle.onClick = [this]
    {
        const bool on = powerToggle.getToggleState();
        if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviTapeAudioProcessor::bypassParameterID))
        { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 (on ? 0.0f : 1.0f)); param->endChangeGesture(); }
    };
    addAndMakeVisible (powerToggle);
    setupRotarySlider (mixSlider.slider, mixSlider.label, "Mix", 110, 20, true);
    setupRotarySlider (outputSlider.slider, outputSlider.label, "Output", 110, 20, true);
    mixAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::mixParameterID, mixSlider.slider);
    outputAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::outputParameterID, outputSlider.slider);
    // === PLUGIN-SPECIFIC: ReviTape controls ===
    setupRotarySlider (driveSlider.slider, driveSlider.label, "Drive", 110, 20, true);
    setupRotarySlider (biasSlider.slider, biasSlider.label, "Bias", 110, 20, true);
    setupRotarySlider (wowSlider.slider, wowSlider.label, "Wow/Flutter", 110, 20, true);
    setupRotarySlider (noiseSlider.slider, noiseSlider.label, "Noise", 110, 20, true);
    driveAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::driveParameterID, driveSlider.slider);
    biasAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::biasParameterID, biasSlider.slider);
    wowAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::wowParameterID, wowSlider.slider);
    noiseAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::noiseParameterID, noiseSlider.slider);
    // Machine / Tape dropdowns (v1.2.0): items come from the choice
    // parameters themselves so they can never drift from the DSP.
    auto setupChoiceBox = [this, &apvts] (juce::ComboBox& box, juce::Label& label, const juce::String& name, const char* parameterID)
    {
        label.setText (name, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        label.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (label);
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (parameterID)))
            for (int i = 0; i < choice->choices.size(); ++i) box.addItem (choice->choices[i], i + 1);
        addAndMakeVisible (box);
    };
    setupChoiceBox (machineBox, machineLabel, "Machine", ReviTapeAudioProcessor::machineParameterID);
    setupChoiceBox (tapeBox, tapeLabel, "Tape", ReviTapeAudioProcessor::tapeParameterID);
    machineAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ReviTapeAudioProcessor::machineParameterID, machineBox);
    tapeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ReviTapeAudioProcessor::tapeParameterID, tapeBox);
    setupSegmented (speedButtons, speedLabel, "Speed", { "7.5", "15", "30" }, ReviTapeAudioProcessor::speedParameterID, 103, 3);
    refreshSegmented (speedButtons, ReviTapeAudioProcessor::speedParameterID, 3);
    // v1.2.0 rows: Format segmented, NR dropdown, EQ Std switch,
    // Cal segmented, Print-Thru / Azimuth knobs (knob row B).
    setupSegmented (formatButtons, formatLabel, "Format", { "Multi", "Half", "Quarter" }, ReviTapeAudioProcessor::formatParameterID, 105, 3);
    refreshSegmented (formatButtons, ReviTapeAudioProcessor::formatParameterID, 3);
    setupChoiceBox (nrBox, nrLabel, "NR", ReviTapeAudioProcessor::nrParameterID);
    nrAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ReviTapeAudioProcessor::nrParameterID, nrBox);
    setupSegmented (eqButtons, eqLabel, "EQ Std", { "NAB", "IEC" }, ReviTapeAudioProcessor::eqStdParameterID, 106, 2);
    refreshSegmented (eqButtons, ReviTapeAudioProcessor::eqStdParameterID, 2);
    setupSegmented (calButtons, calLabel, "Cal", { "+3", "+6", "+9" }, ReviTapeAudioProcessor::calParameterID, 107, 3);
    refreshSegmented (calButtons, ReviTapeAudioProcessor::calParameterID, 3);
    setupRotarySlider (printSlider.slider, printSlider.label, "Print-Thru", 110, 20, true);
    setupRotarySlider (azimuthSlider.slider, azimuthSlider.label, "Azimuth", 110, 20, true);
    printAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::printThruParameterID, printSlider.slider);
    azimuthAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::azimuthParameterID, azimuthSlider.slider);
    // Head switch (SPEC 5.5a), sharing the Format row.
    setupSegmented (headButtons, headLabel, "Head", { "Repro", "Sync" }, ReviTapeAudioProcessor::headParameterID, 108, 2);
    refreshSegmented (headButtons, ReviTapeAudioProcessor::headParameterID, 2);
    // Mod Noise knob (SPEC 5.5b), in knob row A next to Noise.
    setupRotarySlider (modNoiseSlider.slider, modNoiseSlider.label, "Mod Noise", 110, 20, true);
    modNoiseAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::modNoiseParameterID, modNoiseSlider.slider);
    // Deck row (SPEC 5.4b): Deck / Track routing dropdowns + Xtalk.
    setupChoiceBox (deckBox, deckLabel, "Deck", ReviTapeAudioProcessor::deckParameterID);
    setupChoiceBox (trackBox, trackLabel, "Track", ReviTapeAudioProcessor::trackParameterID);
    deckAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ReviTapeAudioProcessor::deckParameterID, deckBox);
    trackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ReviTapeAudioProcessor::trackParameterID, trackBox);
    setupRotarySlider (xtalkSlider.slider, xtalkSlider.label, "Xtalk", 110, 20, true);
    xtalkAttachment = std::make_unique<SliderAttachment> (apvts, ReviTapeAudioProcessor::xtalkParameterID, xtalkSlider.slider);
    // Tape Level meter (SPEC 5.4a) + hint label under it.
    meterLabel.setText ("Tape Level", juce::dontSendNotification);
    meterLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    meterLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (meterLabel);
    addAndMakeVisible (tapeMeter);
    meterHintLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    meterHintLabel.setFont (juce::FontOptions (11.0f));
    meterHintLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (meterHintLabel);
    // Link row controls (SPEC 5.1).
    linkLabel.setText ("Link", juce::dontSendNotification);
    linkLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    linkLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (linkLabel);
    {
        const juce::StringArray groupTexts { "Off", "A", "B", "C" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = linkGroupButtons[i];
            b.setButtonText (groupTexts[i]);
            b.setRadioGroupId (104);
            b.setClickingTogglesState (true);
            b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
            b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
            b.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
            b.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            b.onClick = [this, i]
            {
                if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviTapeAudioProcessor::linkGroupParameterID))
                { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 ((float) i)); param->endChangeGesture(); }
            };
            addAndMakeVisible (b);
        }
    }
    scopeLabel.setText ("Scope", juce::dontSendNotification);
    scopeLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    scopeLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (scopeLabel);
    scopeBox.addItem ("Combination", 1); scopeBox.addItem ("All", 2); scopeBox.addItem ("Power Only", 3);
    addAndMakeVisible (scopeBox);
    scopeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ReviTapeAudioProcessor::linkScopeParameterID, scopeBox);
    refreshSegmented (linkGroupButtons, ReviTapeAudioProcessor::linkGroupParameterID, 4);
    // Auto Level toggle (SPEC 5.2b), in the selector row (v1.2.0:
    // knob row B is now Mix / Output / Print-Thru / Azimuth).
    autoLevelLabel.setText ("Auto Level", juce::dontSendNotification);
    autoLevelLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    autoLevelLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (autoLevelLabel);
    autoLevelToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
    autoLevelToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
    addAndMakeVisible (autoLevelToggle);
    autoLevelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ReviTapeAudioProcessor::autoLevelParameterID, autoLevelToggle);
    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);
    setSize (680, 712); // window size - see the layout budget comment above
    startTimerHz (15);
}
ReviTapeAudioProcessorEditor::~ReviTapeAudioProcessorEditor() { stopTimer(); }
void ReviTapeAudioProcessorEditor::setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name, int tw, int th, bool)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, tw, th);
    slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffffb74d));
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3a3a));
    slider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (slider);
    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}
void ReviTapeAudioProcessorEditor::timerCallback()
{
    const bool on = audioProcessor.getValueTreeState().getRawParameterValue (ReviTapeAudioProcessor::bypassParameterID)->load() < 0.5f;
    if (powerToggle.getToggleState() != on) powerToggle.setToggleState (on, juce::dontSendNotification);
    updateABButtons();
    if (currentUserPresetName.isEmpty()) refreshPresetSelectionDisplay();
    // === PLUGIN-SPECIFIC: keep the segmented switches in sync with
    // the parameters (preset loads, A/B switching, automation) ===
    refreshSegmented (speedButtons, ReviTapeAudioProcessor::speedParameterID, 3);
    refreshSegmented (formatButtons, ReviTapeAudioProcessor::formatParameterID, 3);
    refreshSegmented (eqButtons, ReviTapeAudioProcessor::eqStdParameterID, 2);
    refreshSegmented (calButtons, ReviTapeAudioProcessor::calParameterID, 3);
    refreshSegmented (headButtons, ReviTapeAudioProcessor::headParameterID, 2);
    // Tape Level meter (SPEC 5.4a): push the ballistic values and,
    // when the tape changes, the guide values + hint text.
    {
        const int tape = (int) audioProcessor.getValueTreeState().getRawParameterValue (ReviTapeAudioProcessor::tapeParameterID)->load();
        tapeMeter.setValues (audioProcessor.getTapeMeterLevelDb(), audioProcessor.getTapeMeterPeakDb(),
                             ReviTapeAudioProcessor::tapeCeilingDb (tape), ReviTapeAudioProcessor::tapeSweetTopDb (tape));
        if (tape != meterLastTape)
        {
            meterLastTape = tape;
            meterHintLabel.setText ("peaks to +" + juce::String (ReviTapeAudioProcessor::tapeSweetTopDb (tape), 0)
                                        + ", ceiling +" + juce::String (ReviTapeAudioProcessor::tapeCeilingDb (tape), 0),
                                    juce::dontSendNotification);
        }
    }
    // Instance linking (SPEC 5.1): poll the shared registry on the
    // message thread. This timer runs at 15 Hz (~66 ms), inside the
    // SPEC's 50-100 ms polling window.
    audioProcessor.pollLink();
    refreshSegmented (linkGroupButtons, ReviTapeAudioProcessor::linkGroupParameterID, 4);
}
void ReviTapeAudioProcessorEditor::setupSegmented (juce::TextButton* buttons, juce::Label& label, const juce::String& name,
                                                   const juce::StringArray& texts, const char* parameterID, int radioGroup, int count)
{
    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    label.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (label);
    for (int i = 0; i < count; ++i)
    {
        auto& b = buttons[i];
        b.setButtonText (texts[i]);
        b.setRadioGroupId (radioGroup);
        b.setClickingTogglesState (true);
        b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        b.onClick = [this, parameterID, i]
        {
            if (auto* param = audioProcessor.getValueTreeState().getParameter (parameterID))
            { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 ((float) i)); param->endChangeGesture(); }
        };
        addAndMakeVisible (b);
    }
}
void ReviTapeAudioProcessorEditor::refreshSegmented (juce::TextButton* buttons, const char* parameterID, int count)
{
    const int idx = juce::jlimit (0, count - 1, (int) audioProcessor.getValueTreeState().getRawParameterValue (parameterID)->load());
    for (int i = 0; i < count; ++i)
        if (buttons[i].getToggleState() != (i == idx)) buttons[i].setToggleState (i == idx, juce::dontSendNotification);
}
namespace { constexpr int userPresetIdBase = 1000; constexpr int saveActionId = 9001; constexpr int deleteActionId = 9002; }
void ReviTapeAudioProcessorEditor::rebuildPresetMenu()
{
    userPresetNames = audioProcessor.getUserPresetNames();
    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < factoryPresetNames.size(); ++i) presetBox.addItem (factoryPresetNames[i], i + 1);
    if (! userPresetNames.isEmpty()) { presetBox.addSeparator(); presetBox.addSectionHeading ("User Presets"); for (int i = 0; i < userPresetNames.size(); ++i) presetBox.addItem ("User: " + userPresetNames[i], userPresetIdBase + i); }
    presetBox.addSeparator();
    presetBox.addItem ("Save Current as User Preset...", saveActionId);
    presetBox.addItem ("Delete User Preset...", deleteActionId);
    refreshPresetSelectionDisplay();
}
void ReviTapeAudioProcessorEditor::refreshPresetSelectionDisplay()
{
    int wantedId = 0;
    if (currentUserPresetName.isNotEmpty()) { const int idx = userPresetNames.indexOf (currentUserPresetName); if (idx >= 0) wantedId = userPresetIdBase + idx; else currentUserPresetName.clear(); }
    if (wantedId == 0) { const int fi = (int) audioProcessor.getValueTreeState().getRawParameterValue (ReviTapeAudioProcessor::presetParameterID)->load(); wantedId = juce::jlimit (0, factoryPresetNames.size() - 1, fi) + 1; }
    if (presetBox.getSelectedId() != wantedId) presetBox.setSelectedId (wantedId, juce::dontSendNotification);
}
void ReviTapeAudioProcessorEditor::handlePresetSelection()
{
    const int id = presetBox.getSelectedId();
    if (id >= 1 && id <= factoryPresetNames.size()) { currentUserPresetName.clear(); if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviTapeAudioProcessor::presetParameterID)) { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 ((float) (id - 1))); param->endChangeGesture(); } return; }
    if (id >= userPresetIdBase && id < userPresetIdBase + userPresetNames.size()) { const auto name = userPresetNames[id - userPresetIdBase]; if (audioProcessor.loadUserPreset (name)) currentUserPresetName = name; refreshPresetSelectionDisplay(); return; }
    if (id == saveActionId) { saveUserPresetFlow(); return; }
    if (id == deleteActionId) { deleteUserPresetFlow(); return; }
}
void ReviTapeAudioProcessorEditor::saveUserPresetFlow()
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
            juce::AlertWindow::showOkCancelBox (juce::AlertWindow::QuestionIcon, "Overwrite User Preset?", "A user preset named \"" + name + "\" already exists. Overwrite it?", "Overwrite", "Cancel", nullptr, juce::ModalCallbackFunction::create ([this, doSave] (int c) { if (c == 1) doSave(); else refreshPresetSelectionDisplay(); }));
        else doSave();
    }), true);
}
void ReviTapeAudioProcessorEditor::deleteUserPresetFlow()
{
    if (userPresetNames.isEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::InfoIcon, "Delete User Preset", "There are no user presets to delete."); refreshPresetSelectionDisplay(); return; }
    auto* window = new juce::AlertWindow ("Delete User Preset", "Choose the user preset to delete:", juce::AlertWindow::NoIcon);
    window->addComboBox ("presetList", userPresetNames);
    if (currentUserPresetName.isNotEmpty()) if (auto* box = window->getComboBoxComponent ("presetList")) box->setSelectedItemIndex (userPresetNames.indexOf (currentUserPresetName), juce::dontSendNotification);
    window->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        juce::String name;
        if (auto* box = window->getComboBoxComponent ("presetList")) { const int idx = box->getSelectedItemIndex(); if (idx >= 0 && idx < userPresetNames.size()) name = userPresetNames[idx]; }
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        juce::AlertWindow::showOkCancelBox (juce::AlertWindow::WarningIcon, "Delete User Preset?", "Delete the user preset \"" + name + "\"? This cannot be undone.", "Delete", "Cancel", nullptr, juce::ModalCallbackFunction::create ([this, name] (int c) { if (c == 1) { audioProcessor.deleteUserPreset (name); if (currentUserPresetName == name) currentUserPresetName.clear(); } rebuildPresetMenu(); }));
    }), true);
}
void ReviTapeAudioProcessorEditor::updateABButtons()
{
    const bool aActive = audioProcessor.getActiveABSlot() == 0;
    if (abButtonA.getToggleState() != aActive) abButtonA.setToggleState (aActive, juce::dontSendNotification);
    if (abButtonB.getToggleState() == aActive) abButtonB.setToggleState (! aActive, juce::dontSendNotification);
}
void ReviTapeAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff202024)); }
void ReviTapeAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16); // 648 wide, 680 high at 680x712
    titleLabel.setBounds (area.removeFromTop (30)); area.removeFromTop (6);
    auto selectorRow = area.removeFromTop (28);
    powerToggle.setBounds (selectorRow.removeFromRight (76)); selectorRow.removeFromRight (8);
    abButtonB.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (4);
    abCopyButton.setBounds (selectorRow.removeFromRight (28)); selectorRow.removeFromRight (4);
    abButtonA.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (8);
    presetLabel.setBounds (selectorRow.removeFromLeft (56)); selectorRow.removeFromLeft (6);
    presetBox.setBounds (selectorRow.removeFromLeft (200));
    // Auto Level sits in the middle of the selector row (v1.2.0).
    selectorRow.removeFromLeft (8);
    autoLevelLabel.setBounds (selectorRow.removeFromLeft (84));
    autoLevelToggle.setBounds (selectorRow.removeFromLeft (40).withSizeKeepingCentre (28, 28));
    area.removeFromTop (8);
    // === PLUGIN-SPECIFIC: combo row (Machine / Tape dropdowns) ===
    {
        auto comboRow = area.removeFromTop (28);
        machineLabel.setBounds (comboRow.removeFromLeft (64));
        machineBox.setBounds (comboRow.removeFromLeft (250));
        comboRow.removeFromLeft (12);
        tapeLabel.setBounds (comboRow.removeFromLeft (46));
        tapeBox.setBounds (comboRow.removeFromLeft (250));
    }
    area.removeFromTop (6);
    // Segmented rows: label 70 + buttons + gaps (see budget).
    auto layoutSegmentedRow = [] (juce::Rectangle<int> row, juce::Label& label, juce::TextButton* buttons, int count, int cellWidth, int labelWidth = 70)
    {
        label.setBounds (row.removeFromLeft (labelWidth));
        for (int i = 0; i < count; ++i) { buttons[i].setBounds (row.removeFromLeft (cellWidth)); if (i < count - 1) row.removeFromLeft (6); }
    };
    layoutSegmentedRow (area.removeFromTop (30), speedLabel, speedButtons, 3, 186); area.removeFromTop (4);
    // Format + Head row (SPEC 5.3d / 5.5a): Format label 70
    // + 3 x 110 + gaps, gap 12, Head label 40 + 2 x 88 + gap 6.
    {
        auto fmtRow = area.removeFromTop (30);
        layoutSegmentedRow (fmtRow.removeFromLeft (412), formatLabel, formatButtons, 3, 110);
        fmtRow.removeFromLeft (12);
        layoutSegmentedRow (fmtRow, headLabel, headButtons, 2, 88, 40);
    }
    area.removeFromTop (6);
    // NR / EQ Std row: NR label 70 + combo 240, gap 16, EQ label 50
    // + 2 buttons x 130 + gap 6 (see budget comment).
    {
        auto nrRow = area.removeFromTop (30);
        nrLabel.setBounds (nrRow.removeFromLeft (70));
        nrBox.setBounds (nrRow.removeFromLeft (240));
        nrRow.removeFromLeft (16);
        layoutSegmentedRow (nrRow, eqLabel, eqButtons, 2, 130, 50);
    }
    area.removeFromTop (6);
    layoutSegmentedRow (area.removeFromTop (30), calLabel, calButtons, 3, 186);
    area.removeFromTop (6);
    // Link row (SPEC 5.1): label 70 + 4 group buttons x 82 + gaps,
    // then Scope label + combo (see budget comment).
    {
        auto linkRow = area.removeFromTop (30);
        linkLabel.setBounds (linkRow.removeFromLeft (70));
        for (int i = 0; i < 4; ++i) { linkGroupButtons[i].setBounds (linkRow.removeFromLeft (82)); if (i < 3) linkRow.removeFromLeft (6); }
        linkRow.removeFromLeft (14);
        scopeLabel.setBounds (linkRow.removeFromLeft (46)); linkRow.removeFromLeft (6);
        scopeBox.setBounds (linkRow.removeFromLeft (160));
    }
    area.removeFromTop (8);
    // Deck row (SPEC 5.4b): Deck / Track combos centred vertically
    // in a 62-high row, Xtalk knob column on the right.
    {
        auto deckRow = area.removeFromTop (62);
        auto xtalkCol = deckRow.removeFromRight (170);
        xtalkSlider.label.setBounds (xtalkCol.removeFromTop (16));
        xtalkSlider.slider.setBounds (xtalkCol.removeFromTop (46));
        auto strip = deckRow.withHeight (26).translated (0, 18);
        deckLabel.setBounds (strip.removeFromLeft (56));
        deckBox.setBounds (strip.removeFromLeft (110));
        strip.removeFromLeft (10);
        trackLabel.setBounds (strip.removeFromLeft (46));
        trackBox.setBounds (strip.removeFromLeft (110));
    }
    area.removeFromTop (4);
    // Tape Level meter block (SPEC 5.4a): label + bar, hint below.
    {
        auto meterRow = area.removeFromTop (20);
        meterLabel.setBounds (meterRow.removeFromLeft (90));
        tapeMeter.setBounds (meterRow);
    }
    area.removeFromTop (2);
    {
        auto hintRow = area.removeFromTop (14);
        hintRow.removeFromLeft (90);
        meterHintLabel.setBounds (hintRow);
    }
    area.removeFromTop (6);
    // Knob row A: Drive / Bias / Wow-Flutter / Noise / Mod Noise,
    // 5 columns across 648 (129 each, last takes the remainder).
    auto rowA = area.removeFromTop (130);
    {
        const int knobA = rowA.getWidth() / 5; // 129
        int idx = 0;
        for (auto* item : { &driveSlider, &biasSlider, &wowSlider, &noiseSlider, &modNoiseSlider })
        {
            auto col = (idx < 4) ? rowA.removeFromLeft (knobA) : rowA;
            item->label.setBounds (col.removeFromTop (20)); item->slider.setBounds (col.removeFromTop (110));
            ++idx;
        }
    }
    area.removeFromTop (6);
    // Knob row B: Mix / Output / Print-Thru / Azimuth, 4 x 162.
    auto rowB = area.removeFromTop (130);
    const int knobB = rowB.getWidth() / 4; // 162
    for (auto* item : { &mixSlider, &outputSlider, &printSlider, &azimuthSlider }) { auto col = rowB.removeFromLeft (knobB); item->label.setBounds (col.removeFromTop (20)); item->slider.setBounds (col.removeFromTop (110)); }
    versionLabel.setBounds (getWidth() - 8 - 70, getHeight() - 16, 70, 14);
}
