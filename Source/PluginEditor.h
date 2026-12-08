#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Tape Level meter (SPEC 5.4a): horizontal bar, -30..+14 dB,
// 0 = the selected tape's Cal reference. The sweet zone (-6 dB to
// the tape's recommended peak ceiling) is drawn as a band, the
// region above the tape's approx. 3% THD ceiling is tinted red,
// the bar is green inside the sweet zone, amber between the sweet
// top and the ceiling, red above it, and the peak-hold tick is a
// white line. Values are pushed in by the editor's timer.
class TapeLevelMeter final : public juce::Component
{
public:
    void setValues (double newLevelDb, double newPeakDb, double newCeilingDb, double newSweetTopDb)
    {
        if (std::abs (newLevelDb - levelDb) > 0.05 || std::abs (newPeakDb - peakDb) > 0.05
            || newCeilingDb != ceilingDb || newSweetTopDb != sweetTopDb)
        {
            levelDb = newLevelDb; peakDb = newPeakDb; ceilingDb = newCeilingDb; sweetTopDb = newSweetTopDb;
            repaint();
        }
    }
    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        const double minDb = -30.0, maxDb = 14.0;
        auto xFor = [&] (double db) { return bounds.getX() + (float) ((juce::jlimit (minDb, maxDb, db) - minDb) / (maxDb - minDb) * bounds.getWidth()); };
        g.setColour (juce::Colour (0xff141416));
        g.fillRect (bounds);
        // Sweet zone band (-6 .. sweet top) and red zone (above ceiling).
        g.setColour (juce::Colour (0x334da34d));
        g.fillRect (juce::Rectangle<float> (xFor (-6.0), bounds.getY(), xFor (sweetTopDb) - xFor (-6.0), bounds.getHeight()));
        g.setColour (juce::Colour (0x33cc3333));
        g.fillRect (juce::Rectangle<float> (xFor (ceilingDb), bounds.getY(), bounds.getRight() - xFor (ceilingDb), bounds.getHeight()));
        // Bar.
        if (levelDb > minDb)
        {
            g.setColour (levelDb > ceilingDb ? juce::Colour (0xffcc3333)
                       : levelDb > sweetTopDb ? juce::Colour (0xffffb74d)
                                              : juce::Colour (0xff4da34d));
            g.fillRect (juce::Rectangle<float> (bounds.getX(), bounds.getY() + 2.0f, xFor (levelDb) - bounds.getX(), bounds.getHeight() - 4.0f));
        }
        // 0 dB reference line and peak-hold tick.
        g.setColour (juce::Colours::grey);
        g.fillRect (juce::Rectangle<float> (xFor (0.0) - 0.5f, bounds.getY(), 1.0f, bounds.getHeight()));
        if (peakDb > minDb)
        {
            g.setColour (juce::Colours::white);
            g.fillRect (juce::Rectangle<float> (xFor (peakDb) - 0.5f, bounds.getY(), 1.0f, bounds.getHeight()));
        }
        g.setColour (juce::Colour (0xff3a3a40));
        g.drawRect (bounds, 1.0f);
    }
private:
    double levelDb = -60.0, peakDb = -60.0, ceilingDb = 11.0, sweetTopDb = 3.0;
};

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
    SliderWithLabel printSlider, azimuthSlider;
    // Machine / Tape are dropdowns from v1.2.0 (SPEC 5.3j: 7 and 5
    // entries no longer fit segmented switches).
    juce::Label machineLabel, tapeLabel, speedLabel;
    juce::ComboBox machineBox, tapeBox;
    juce::TextButton speedButtons[3];
    // v1.2.0 rows: Format segmented, NR dropdown + EQ Std switch,
    // Cal segmented (SPEC 5.3d/e/f).
    juce::Label formatLabel, nrLabel, eqLabel, calLabel;
    juce::TextButton formatButtons[3], calButtons[3], eqButtons[2];
    juce::ComboBox nrBox;
    // Head switch (SPEC 5.5a) shares the Format row; Mod Noise
    // knob (SPEC 5.5b) joins knob row A next to Noise.
    juce::Label headLabel;
    juce::TextButton headButtons[2];
    SliderWithLabel modNoiseSlider;
    // Link row (SPEC 5.1): Group segmented switch + Scope selector.
    juce::Label linkLabel, scopeLabel;
    juce::TextButton linkGroupButtons[4];
    juce::ComboBox scopeBox;
    // Deck row + Tape Level meter (SPEC 5.4): Deck / Track routing
    // dropdowns, Xtalk knob, and the meter with its hint label.
    juce::Label deckLabel, trackLabel, meterLabel, meterHintLabel;
    juce::ComboBox deckBox, trackBox;
    SliderWithLabel xtalkSlider;
    TapeLevelMeter tapeMeter;
    int meterLastTape = -1;
    // Auto Level toggle (SPEC 5.2b): sits in the selector row,
    // attached to the "autoLevel" bool parameter.
    juce::Label autoLevelLabel;
    juce::ToggleButton autoLevelToggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoLevelAttachment;
    void setupSegmented (juce::TextButton* buttons, juce::Label& label, const juce::String& name,
                         const juce::StringArray& texts, const char* parameterID, int radioGroup, int count);
    void refreshSegmented (juce::TextButton* buttons, const char* parameterID, int count);
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment, outputAttachment;
    // === PLUGIN-SPECIFIC: attachments for the controls above ===
    std::unique_ptr<SliderAttachment> driveAttachment, biasAttachment, wowAttachment, noiseAttachment;
    std::unique_ptr<SliderAttachment> printAttachment, azimuthAttachment;
    std::unique_ptr<SliderAttachment> modNoiseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> scopeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> machineAttachment, tapeAttachment, nrAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> deckAttachment, trackAttachment;
    std::unique_ptr<SliderAttachment> xtalkAttachment;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviTapeAudioProcessorEditor)
};
