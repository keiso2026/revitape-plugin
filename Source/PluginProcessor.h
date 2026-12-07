#pragma once
#include <JuceHeader.h>
#include "ParameterSnapshot.h"
#include "PluginDSP.h"
#include "LinkRegistry.h"
#include <map>

// Processor skeleton (shared template code, based on ReviComp 2A
// v1.0.1). Already wired: APVTS, user presets, A/B comparison slots
// persisted in the DAW state, factory preset hook, ~40 ms bypass
// crossfade with the DSP running while bypassed, Mix / Output
// smoothing, latency reporting. Plugin-specific work is confined to
// the sections marked "PLUGIN-SPECIFIC".
class ReviTapeAudioProcessor final : public juce::AudioProcessor
{
public:
    ReviTapeAudioProcessor(); ~ReviTapeAudioProcessor() override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }   // instrument: true
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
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
    // Standard parameter IDs (identifiers: never change after shipping).
    static constexpr const char* bypassParameterID = "bypass";
    static constexpr const char* mixParameterID = "mix";
    static constexpr const char* outputParameterID = "output";
    static constexpr const char* presetParameterID = "preset";
    // === PLUGIN-SPECIFIC: ReviTape parameter IDs ===
    static constexpr const char* machineParameterID = "machine";
    static constexpr const char* tapeParameterID = "tape";
    static constexpr const char* speedParameterID = "speed";
    static constexpr const char* driveParameterID = "drive";
    static constexpr const char* biasParameterID = "bias";
    static constexpr const char* wowParameterID = "wow";
    static constexpr const char* noiseParameterID = "noise";
    static constexpr const char* linkGroupParameterID = "linkGroup";
    static constexpr const char* linkScopeParameterID = "linkScope";
    // Instance linking (SPEC 5.1): poll on the message thread (the
    // editor timer calls this at 15 Hz, about every 66 ms). Publishes
    // local synced-parameter changes to the shared registry and
    // applies newer group values from other instances through the
    // normal host-notifying parameter path.
    void pollLink();
    juce::uint64 getLinkGroupVersion(); // for tests / diagnostics
    int getLinkInstanceId() const { return linkInstanceId; }
    // Test / capture access to the DSP (aliasing test hook).
    keisoplug::PluginDSP& getDSP() { return dsp; }
private:
    void applyPresetIfChanged();
    void applyFactoryPreset (int index);
    void setParameterValue (const char* parameterID, float plainValue);
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* bypassParameter = nullptr; std::atomic<float>* mixParameter = nullptr;
    std::atomic<float>* outputParameter = nullptr; std::atomic<float>* presetParameter = nullptr;
    // === PLUGIN-SPECIFIC: raw parameter pointers for the IDs above ===
    std::atomic<float>* machineParameter = nullptr; std::atomic<float>* tapeParameter = nullptr;
    std::atomic<float>* speedParameter = nullptr; std::atomic<float>* driveParameter = nullptr;
    std::atomic<float>* biasParameter = nullptr; std::atomic<float>* wowParameter = nullptr;
    std::atomic<float>* noiseParameter = nullptr;
    std::atomic<float>* linkGroupParameter = nullptr; std::atomic<float>* linkScopeParameter = nullptr;
    // Instance linking state (SPEC 5.1).
    juce::SharedResourcePointer<keisoplug::LinkSharedState> linkSharedState;
    int linkInstanceId = 0;
    int linkJoinedGroup = 0, linkJoinedScope = -1;
    juce::uint64 linkLastSeenVersion = 0;
    std::map<juce::String, float> linkLastPublished;
    int lastPreset = -1;
    keisoplug::ParameterSnapshot abSlotA, abSlotB; int activeABSlot = 0;
    double currentSampleRate = 44100.0;
    keisoplug::PluginDSP dsp;
    juce::AudioBuffer<float> wetBuffer;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedMix, smoothedOutput, smoothedBypassGain;
    // === PLUGIN-SPECIFIC: no extra SmoothedValue members - the
    // ReviTape DSP smooths Drive / Bias / Wow / Noise internally
    // (~5 ms) and crossfades combination coefficients (~20 ms). ===
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviTapeAudioProcessor)
};
