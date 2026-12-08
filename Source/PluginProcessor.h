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
class ReviTapeAudioProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater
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
    // Auto Level (SPEC 5.2b, v1.1.0): drive compensation option.
    static constexpr const char* autoLevelParameterID = "autoLevel";
    // v1.2.0 axes (SPEC 5.3): appended AFTER autoLevel so the
    // v1.0.0 / v1.1.0 parameter order (and saved state) is unchanged.
    static constexpr const char* formatParameterID = "format";
    static constexpr const char* nrParameterID = "nr";
    static constexpr const char* calParameterID = "cal";
    static constexpr const char* eqStdParameterID = "eqStd";
    static constexpr const char* printThruParameterID = "printThru";
    static constexpr const char* azimuthParameterID = "azimuth";
    // Deck crosstalk routing (SPEC 5.4b): appended after the 5.3
    // parameters. Deck / Track are routing identity (stored in
    // state, excluded from snapshots and presets - see
    // captureParameterSnapshot); Xtalk is a character parameter.
    static constexpr const char* deckParameterID = "deck";
    static constexpr const char* trackParameterID = "track";
    static constexpr const char* xtalkParameterID = "xtalk";
    // Sync head + modulation noise (SPEC 5.5): appended after the
    // 5.4 parameters, preserving the state loading order.
    static constexpr const char* headParameterID = "head";
    static constexpr const char* modNoiseParameterID = "modNoise";
    // Tape Level meter (SPEC 5.4a): ballistic level / peak hold in
    // dB relative to the selected tape's Cal reference, plus the
    // per-tape guide values the editor draws.
    float getTapeMeterLevelDb() const { return meterLevelDb; }
    float getTapeMeterPeakDb() const { return meterPeakDb; }
    static double tapeCeilingDb (int tape);   // approx. 3% THD point over reference
    static double tapeSweetTopDb (int tape);  // recommended peak ceiling
    static double tapeReferenceAmp (int tape); // linear amp that reads 0 on the meter
    // Recomputes the Auto Level compensation from the DSP model
    // (SPEC 5.2b). Runs the scratch measurement synchronously, so
    // call it only from the message thread (the AsyncUpdater path
    // below does that in production; tests call it directly). Sets
    // the compensation target to 0 dB when Auto Level is OFF.
    void refreshAutoLevelCompensation();
    float getAutoLevelCompensationDb() const { return autoLevelCompTargetDb.load(); }
    juce::uint64 getLinkABVersion(); // for tests / diagnostics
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
    void handleAsyncUpdate() override { refreshAutoLevelCompensation(); }
    // A/B slot operations split into local (non-publishing) cores and
    // the public wrappers above, which additionally publish a linked
    // A/B event (SPEC 5.2a). Linked receivers call the local cores so
    // an applied event is never re-published.
    void switchABSlotLocal (int slot);
    void copyABSlotAToBLocal();
    void applySnapshotForABSwitch (const keisoplug::ParameterSnapshot& snapshot);
    void publishABEvent (int type, int slot);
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
    std::atomic<float>* autoLevelParameter = nullptr;
    std::atomic<float>* formatParameter = nullptr; std::atomic<float>* nrParameter = nullptr;
    std::atomic<float>* calParameter = nullptr; std::atomic<float>* eqStdParameter = nullptr;
    std::atomic<float>* printThruParameter = nullptr; std::atomic<float>* azimuthParameter = nullptr;
    std::atomic<float>* deckParameter = nullptr; std::atomic<float>* trackParameter = nullptr;
    std::atomic<float>* xtalkParameter = nullptr;
    std::atomic<float>* headParameter = nullptr; std::atomic<float>* modNoiseParameter = nullptr;
    // Instance linking state (SPEC 5.1).
    juce::SharedResourcePointer<keisoplug::LinkSharedState> linkSharedState;
    int linkInstanceId = 0;
    int linkJoinedGroup = 0, linkJoinedScope = -1;
    juce::uint64 linkLastSeenVersion = 0;
    std::map<juce::String, float> linkLastPublished;
    // A/B linking state (SPEC 5.2a): last A/B event version applied
    // from the shared registry for the joined group.
    juce::uint64 linkLastSeenABVersion = 0;
    // Auto Level state (SPEC 5.2b). The compensation target (dB) is
    // written on the message thread by refreshAutoLevelCompensation()
    // and read on the audio thread; the scratch DSP is message-thread
    // only (never touched from processBlock). The tuple members are
    // audio-thread only: processBlock compares the live settings
    // against them and triggers the async refresh when they move.
    std::atomic<float> autoLevelCompTargetDb { 0.0f };
    keisoplug::PluginDSP autoLevelScratch;
    double autoLevelScratchRate = 0.0;
    int compTupleMachine = -999, compTupleTape = -999, compTupleSpeed = -999;
    float compTupleBias = 0.0f, compTupleDrive = 0.0f;
    bool compTupleAutoLevel = false, compTupleValid = false;
    // v1.2.0: the compensation also depends on Cal / Format / NR /
    // EQ Std (they change the level through the tape chain), so they
    // join the refresh tuple.
    int compTupleFormat = -999, compTupleNR = -999, compTupleCal = -999, compTupleEqStd = -999;
    int lastPreset = -1;
    // Tape Level meter ballistics (SPEC 5.4a), updated per block on
    // the audio thread from the DSP peak tap; read by the editor.
    std::atomic<float> meterLevelDb { -60.0f }, meterPeakDb { -60.0f };
    float meterPeakHoldTimer = 0.0f;
    // Deck crosstalk state (SPEC 5.4b): shared registry, claim key
    // (deck/track this instance currently owns a slot for), and the
    // per-block neighbour buffers handed to the DSP.
    juce::SharedResourcePointer<keisoplug::DeckSharedState> deckSharedState;
    int deckClaimDeck = 0, deckClaimTrack = 0;
    juce::AudioBuffer<float> bleedBuffers[4];
    void updateDeckSendReceive (int numSamples);
    keisoplug::ParameterSnapshot abSlotA, abSlotB; int activeABSlot = 0;
    double currentSampleRate = 44100.0;
    keisoplug::PluginDSP dsp;
    juce::AudioBuffer<float> wetBuffer;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedMix, smoothedOutput, smoothedBypassGain, smoothedCompGain;
    // === PLUGIN-SPECIFIC: no extra SmoothedValue members - the
    // ReviTape DSP smooths Drive / Bias / Wow / Noise internally
    // (~5 ms) and crossfades combination coefficients (~20 ms). ===
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviTapeAudioProcessor)
};
