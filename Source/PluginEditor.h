#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Editor skeleton (shared template code, based on ReviComp 2A
// v1.0.1). Already wired: title (plugin name ONLY - no vendor name,
// standing rule), preset menu with factory + "User: <name>" presets
// and Save / Delete actions, A / ">" copy / B buttons (">" is ASCII
// on purpose: U+2192 showed as "..." in Studio One; width 28 px),
// ON/OFF toggle, version label bottom-right taken from the project
// version. Plugin-specific controls go in the marked sections.
class ReviTapeAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReviTapeAudioProcessorEditor (ReviTapeAudioProcessor& processor);
    ~ReviTapeAudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
private:
    void timerCallback() override;
    void setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name, int textBoxWidth, int textBoxHeight, bool big);
    void rebuildPresetMenu(); void refreshPresetSelectionDisplay(); void handlePresetSelection();
    void saveUserPresetFlow(); void deleteUserPresetFlow(); void updateABButtons();
    ReviTapeAudioProcessor& audioProcessor;
    juce::Label titleLabel, presetLabel, versionLabel;
    juce::ComboBox presetBox;
    juce::ToggleButton powerToggle { "ON" };
    juce::TextButton abButtonA { "A" }, abCopyButton, abButtonB { "B" };
    juce::StringArray userPresetNames;
    juce::StringArray factoryPresetNames; // read from the preset parameter
    juce::String currentUserPresetName;
    struct SliderWithLabel { juce::Slider slider; juce::Label label; };
    SliderWithLabel mixSlider, outputSlider;
    // === PLUGIN-SPECIFIC: ReviTape controls ===
    SliderWithLabel driveSlider, biasSlider, wowSlider, noiseSlider;
    juce::Label machineLabel, tapeLabel, speedLabel;
    juce::TextButton machineButtons[3], tapeButtons[3], speedButtons[3];
    // Link row (SPEC 5.1): Group segmented switch + Scope selector.
    juce::Label linkLabel, scopeLabel;
    juce::TextButton linkGroupButtons[4];
    juce::ComboBox scopeBox;
    void setupSegmented (juce::TextButton* buttons, juce::Label& label, const juce::String& name,
                         const juce::StringArray& texts, const char* parameterID, int radioGroup);
    void refreshSegmented (juce::TextButton* buttons, const char* parameterID, int count);
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment, outputAttachment;
    // === PLUGIN-SPECIFIC: attachments for the controls above ===
    std::unique_ptr<SliderAttachment> driveAttachment, biasAttachment, wowAttachment, noiseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> scopeAttachment;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviTapeAudioProcessorEditor)
};
