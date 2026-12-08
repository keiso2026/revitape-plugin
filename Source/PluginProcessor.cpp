#include "PluginProcessor.h"
#include "PluginEditor.h"

// =====================================================================
// Processor skeleton (shared template code, based on ReviComp 2A
// v1.0.1). Sections you normally edit are marked PLUGIN-SPECIFIC:
//   1. createParameterLayout() - this plugin's parameters and the
//      factory preset NAME list (10 or more, standing rule)
//   2. applyFactoryPreset()    - the factory preset VALUES
//   3. processBlock()          - pushing smoothed values into the DSP
// Everything else (snapshots, A/B, state, bypass crossfade) is
// common code: keep it as-is unless a plugin truly needs otherwise.
// =====================================================================

ReviTapeAudioProcessor::ReviTapeAudioProcessor()
 : AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
   apvts(*this,nullptr,"Parameters",createParameterLayout())
{
 bypassParameter=apvts.getRawParameterValue(bypassParameterID); mixParameter=apvts.getRawParameterValue(mixParameterID);
 outputParameter=apvts.getRawParameterValue(outputParameterID); presetParameter=apvts.getRawParameterValue(presetParameterID);
 // === PLUGIN-SPECIFIC: fetch this plugin's raw parameter pointers ===
 machineParameter=apvts.getRawParameterValue(machineParameterID); tapeParameter=apvts.getRawParameterValue(tapeParameterID);
 speedParameter=apvts.getRawParameterValue(speedParameterID); driveParameter=apvts.getRawParameterValue(driveParameterID);
 biasParameter=apvts.getRawParameterValue(biasParameterID); wowParameter=apvts.getRawParameterValue(wowParameterID);
 noiseParameter=apvts.getRawParameterValue(noiseParameterID);
 linkGroupParameter=apvts.getRawParameterValue(linkGroupParameterID); linkScopeParameter=apvts.getRawParameterValue(linkScopeParameterID);
 autoLevelParameter=apvts.getRawParameterValue(autoLevelParameterID);
 formatParameter=apvts.getRawParameterValue(formatParameterID); nrParameter=apvts.getRawParameterValue(nrParameterID);
 calParameter=apvts.getRawParameterValue(calParameterID); eqStdParameter=apvts.getRawParameterValue(eqStdParameterID);
 printThruParameter=apvts.getRawParameterValue(printThruParameterID); azimuthParameter=apvts.getRawParameterValue(azimuthParameterID);
 deckParameter=apvts.getRawParameterValue(deckParameterID); trackParameter=apvts.getRawParameterValue(trackParameterID);
 xtalkParameter=apvts.getRawParameterValue(xtalkParameterID);
 headParameter=apvts.getRawParameterValue(headParameterID); modNoiseParameter=apvts.getRawParameterValue(modNoiseParameterID);
 { static std::atomic<int> nextLinkInstanceId { 1 }; linkInstanceId = nextLinkInstanceId++; }
}
ReviTapeAudioProcessor::~ReviTapeAudioProcessor(){ cancelPendingUpdate(); }

juce::AudioProcessorValueTreeState::ParameterLayout ReviTapeAudioProcessor::createParameterLayout()
{
 juce::AudioProcessorValueTreeState::ParameterLayout layout;
 auto pct=juce::AudioParameterFloatAttributes().withLabel("%").withStringFromValueFunction([](float v,int){return juce::String((int)std::lround(v))+" %";});
 layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{bypassParameterID,1},"Bypass",false));
 // Mix default: 100 % for effects used on a send (standing rule for
 // reverbs); set a different default only if the SPEC says so.
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{mixParameterID,1},"Mix",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),100.0f,pct));
 // SPEC section 5: Output is -24 to +24 dB for ReviTape (the template
 // default upper limit of +12 dB is widened here, plugin-specific).
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{outputParameterID,1},"Output",juce::NormalisableRange<float>(-24.0f,24.0f,0.1f),0.0f,juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v,int){return juce::String(v,1)+" dB";})));
 // === PLUGIN-SPECIFIC: ReviTape parameters (SPEC section 5) ===
 auto dbAttr=juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float v,int){return juce::String(v,1)+" dB";});
 // Machine / Tape choices expanded in v1.2.0 (SPEC 5.3b/c). The
 // v1.0.0 indices keep their meaning (0 Swiss MTR, 1 Japanese MTR,
 // 2 American Master; 0=456, 1=GP9, 2=911); new entries append.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{machineParameterID,1},"Machine",juce::StringArray{"Swiss MTR","Japanese MTR","American Master","American Tube","Swiss Tube","American MTR","Swiss Modern"},0));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{tapeParameterID,1},"Tape",juce::StringArray{"456","GP9","911","206","111"},0));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{speedParameterID,1},"Speed",juce::StringArray{"7.5 ips","15 ips","30 ips"},1));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{driveParameterID,1},"Drive",juce::NormalisableRange<float>(-12.0f,24.0f,0.1f),0.0f,dbAttr));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{biasParameterID,1},"Bias",juce::NormalisableRange<float>(-50.0f,50.0f,0.5f),0.0f));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{wowParameterID,1},"Wow/Flutter",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{noiseParameterID,1},"Noise",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));
 // Instance linking (SPEC 5.1): per-instance, stored in the state,
 // factory presets never touch these two parameters.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{linkGroupParameterID,1},"Link Group",juce::StringArray{"Off","A","B","C"},0));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{linkScopeParameterID,1},"Link Scope",juce::StringArray{"Combination","All","Power Only"},0));
 // Auto Level (SPEC 5.2b): normal bool parameter, default OFF.
 // Appended after the v1.0.0 parameters (before the preset selector)
 // so the existing parameter order is undisturbed. Snapshots and
 // user presets include it automatically; factory presets do NOT
 // change it (it is a user option, like Output - see PROGRESS.md).
 layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{autoLevelParameterID,1},"Auto Level",false));
 // v1.2.0 axes (SPEC 5.3d/e/f), appended after autoLevel so the
 // existing parameter order is undisturbed. GUI labels for the NR
 // types are exactly "NR A" / "NR SR" / "NR Wide" (generic labels
 // only - no third-party system names in the GUI).
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{formatParameterID,1},"Format",juce::StringArray{"Multi","Half","Quarter"},1));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{nrParameterID,1},"NR",juce::StringArray{"Off","NR A","NR SR","NR Wide"},0));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{calParameterID,1},"Cal",juce::StringArray{"+3","+6","+9"},1));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{eqStdParameterID,1},"EQ Std",juce::StringArray{"NAB","IEC"},1));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{printThruParameterID,1},"Print-Thru",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{azimuthParameterID,1},"Azimuth",juce::NormalisableRange<float>(-50.0f,50.0f,0.5f),0.0f));
 // Deck crosstalk routing (SPEC 5.4b), appended after the 5.3
 // parameters. Deck: Off/A/B/C/D. Track: Off/1-24 (choice index =
 // track number). Xtalk: character knob, in snapshots/presets
 // (user) but untouched by factory presets.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{deckParameterID,1},"Deck",juce::StringArray{"Off","A","B","C","D"},0));
 { juce::StringArray tracks{"Off"}; for(int t=1;t<=24;++t) tracks.add(juce::String(t));
   layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{trackParameterID,1},"Track",tracks,0)); }
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{xtalkParameterID,1},"Xtalk",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));
 // Head + Mod Noise (SPEC 5.5), appended after the 5.4 parameters.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{headParameterID,1},"Head",juce::StringArray{"Repro","Sync"},0));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{modNoiseParameterID,1},"Mod Noise",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));

 // Factory preset selector. The editor reads these names back from
 // this parameter, so this list is the single source of truth.
 // Standing rule: 10 or more factory presets from v1.0.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{presetParameterID,1},"Preset",juce::StringArray{
   // === PLUGIN-SPECIFIC: ReviTape factory presets (SPEC 5.3h) ===
   "Init","50s American Master","60s British Tube","70s US Rock Multitrack","70s Euro Multitrack",
   "70s US Master","80s Japanese Pop Multitrack","80s Wide Multitrack","Late 80s Master SR","90s Clean Master",
   "90s Hot Multitrack","Euro Modern Master","Master Glue","Warm Bus","Hot Print",
   "Punchy Drums","Bass Weight","Acoustic Natural","Vintage Cassette-era Demo","Lo-Fi Reel",
   "Overdub Sync","70s Raw Multitrack","Hot Vocal Print"
 },0));
 return layout;
}

void ReviTapeAudioProcessor::setParameterValue(const char* id,float v){ if(auto* p=apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); }

// Snapshots cover EVERY parameter except the preset selector, so new
// plugin parameters are included automatically - no list to maintain.
// EXCEPTION (SPEC 5.4b): Deck / Track are routing identity, not
// sound - like a channel assignment they are stored in the plugin
// state but are NOT part of A/B snapshots or user presets, and no
// preset changes them.
keisoplug::ParameterSnapshot ReviTapeAudioProcessor::captureParameterSnapshot()
{
 keisoplug::ParameterSnapshot s; s.initialised=true;
 for(auto* p:getParameters()) if(auto* rp=dynamic_cast<juce::RangedAudioParameter*>(p))
 { if(rp->paramID==presetParameterID) continue;
   if(rp->paramID==deckParameterID||rp->paramID==trackParameterID) continue;
   s.values[rp->paramID]=rp->convertFrom0to1(rp->getValue()); }
 return s;
}
void ReviTapeAudioProcessor::applyParameterSnapshot(const keisoplug::ParameterSnapshot& s)
{
 if(!s.initialised) return;
 for(auto* p:getParameters()) if(auto* rp=dynamic_cast<juce::RangedAudioParameter*>(p))
 { auto it=s.values.find(rp->paramID); if(it!=s.values.end()) rp->setValueNotifyingHost(rp->convertTo0to1(it->second)); }
}
// A/B slot loads preserve the Link Group / Scope parameters: they
// are per-instance setup, not sound (the same reason factory
// presets never touch them, SPEC 5.1). Snapshots captured before an
// instance joined a group hold the Off defaults, and loading one
// must not silently drop the instance out of its link group -
// otherwise the A/B link (SPEC 5.2a) could never survive a slot
// switch, on the sender or on a receiver. (Found by the 5.2a tests:
// the sender's own switch loaded linkGroup=Off from its snapshot
// and its A/B event was never published.) User preset loads still
// apply the full snapshot, as in v1.0.0.
void ReviTapeAudioProcessor::applySnapshotForABSwitch(const keisoplug::ParameterSnapshot& s)
{
 if(!s.initialised) return;
 for(auto* p:getParameters()) if(auto* rp=dynamic_cast<juce::RangedAudioParameter*>(p))
 { if(rp->paramID==linkGroupParameterID||rp->paramID==linkScopeParameterID) continue; auto it=s.values.find(rp->paramID); if(it!=s.values.end()) rp->setValueNotifyingHost(rp->convertTo0to1(it->second)); }
}
void ReviTapeAudioProcessor::switchABSlotLocal(int slot){ slot=juce::jlimit(0,1,slot); if(slot==activeABSlot) return; auto cur=captureParameterSnapshot(); (activeABSlot==0?abSlotA:abSlotB)=cur; activeABSlot=slot; auto& inc=(slot==0?abSlotA:abSlotB); if(!inc.initialised) inc=cur; else applySnapshotForABSwitch(inc); }
void ReviTapeAudioProcessor::copyABSlotAToBLocal(){ if(activeABSlot==0||!abSlotA.initialised) abSlotA=captureParameterSnapshot(); abSlotB=abSlotA; }
void ReviTapeAudioProcessor::setActiveABSlot(int slot){ switchABSlotLocal(slot); publishABEvent(1,activeABSlot); }
void ReviTapeAudioProcessor::copyABSlotAToB(){ copyABSlotAToBLocal(); publishABEvent(2,activeABSlot); }
// A/B linking (SPEC 5.2a): publish the GESTURE (slot switch / copy)
// to the shared registry when this instance is in a link group with
// Scope Combination or All. Receivers perform the gesture on their
// OWN snapshots (see pollLink). Power Only never carries A/B events.
void ReviTapeAudioProcessor::publishABEvent(int type,int slot)
{
 if(linkGroupParameter==nullptr||linkScopeParameter==nullptr) return;
 const int group=(int)linkGroupParameter->load(); const int scope=(int)linkScopeParameter->load();
 if(group<=0||group>3||scope==2) return;
 auto& shared=*linkSharedState; const juce::ScopedLock lock(shared.lock);
 auto& ev=shared.abEvents[group];
 ev.type=type; ev.slot=juce::jlimit(0,1,slot); ev.originId=linkInstanceId; ev.hasEvent=true;
 ev.version+=1; linkLastSeenABVersion=ev.version; // own event: never apply it back
}
bool ReviTapeAudioProcessor::saveUserPreset(const juce::String& n){ return keisoplug::saveUserPreset(n,captureParameterSnapshot()); }
bool ReviTapeAudioProcessor::loadUserPreset(const juce::String& n){ keisoplug::ParameterSnapshot s; if(!keisoplug::loadUserPreset(n,s)) return false; applyParameterSnapshot(s); return true; }

// --- Instance linking (SPEC section 5.1) ---
// The parameter IDs synced under each Link Scope. The preset
// selector and the Link parameters themselves are never synced.
// ON/OFF (the "bypass" parameter: 1 = plugin OFF) syncs in every
// scope, as the SPEC requires.
namespace {
std::vector<const char*> linkScopeParameterIDs (int scope)
{
    using P = ReviTapeAudioProcessor;
    if (scope == 2) // Power Only
        return { P::bypassParameterID };
    if (scope == 1) // All
        return { P::machineParameterID, P::tapeParameterID, P::speedParameterID, P::driveParameterID,
                 P::biasParameterID, P::wowParameterID, P::noiseParameterID, P::mixParameterID,
                 P::outputParameterID, P::bypassParameterID, P::autoLevelParameterID,
                 P::formatParameterID, P::nrParameterID, P::calParameterID, P::eqStdParameterID,
                 P::printThruParameterID, P::azimuthParameterID, P::xtalkParameterID,
                 P::headParameterID, P::modNoiseParameterID };
    // Combination (default): SPEC 5.3 adds Format / NR / Cal / EQ Std
    // and SPEC 5.5 adds Head to this scope; Print-Thru, Azimuth,
    // Xtalk and Mod Noise stay per-instance.
    return { P::machineParameterID, P::tapeParameterID, P::speedParameterID, P::biasParameterID, P::bypassParameterID,
             P::formatParameterID, P::nrParameterID, P::calParameterID, P::eqStdParameterID, P::headParameterID };
}
} // namespace
void ReviTapeAudioProcessor::pollLink()
{
    if (linkGroupParameter == nullptr || linkScopeParameter == nullptr) return;
    const int group = (int) linkGroupParameter->load();
    const int scope = (int) linkScopeParameter->load();
    if (group <= 0 || group > 3) { linkJoinedGroup = 0; linkLastPublished.clear(); return; }
    bool joinedNow = false;
    if (group != linkJoinedGroup || scope != linkJoinedScope)
    {
        // (Re)joining: forget what we knew so an existing group state
        // is applied first, and our own values only publish after.
        linkJoinedGroup = group; linkJoinedScope = scope;
        linkLastSeenVersion = 0; linkLastPublished.clear();
        joinedNow = true;
    }
    auto& shared = *linkSharedState;
    const juce::ScopedLock lock (shared.lock);
    auto& entry = shared.groups[group];
    const auto myIDs = linkScopeParameterIDs (scope);
    if (joinedNow)
    {
        // A/B events are gestures, not state: on (re)joining, mark the
        // group's current event as seen so a stale switch from before
        // we joined is not replayed (SPEC 5.2a).
        linkLastSeenABVersion = shared.abEvents[group].version;
    }
    // Apply step: a newer version from another instance wins.
    if (entry.hasValues && entry.version != linkLastSeenVersion && entry.originId != linkInstanceId)
    {
        for (auto* id : myIDs)
        {
            auto it = entry.values.find (id);
            if (it != entry.values.end())
            {
                setParameterValue (id, it->second); // host-notifying path
                linkLastPublished[id] = it->second; // do not re-publish what we just applied
            }
        }
        linkLastSeenVersion = entry.version;
    }
    // A/B event step (SPEC 5.2a): a newer slot switch / copy event
    // from another instance is performed on OUR OWN snapshots.
    // Runs after the parameter apply above and before the publish
    // step below: loading our own snapshot may change synced
    // parameters, and those post-load values are recorded as known
    // (linkLastPublished) so the publish step does not re-publish
    // them as new linked parameter changes - the sender keeps its
    // own snapshot values, we keep ours; only the gesture is shared.
    // Power Only (scope 2) never follows A/B events.
    if (scope != 2)
    {
        const auto& ev = shared.abEvents[group];
        if (ev.hasEvent && ev.version != linkLastSeenABVersion && ev.originId != linkInstanceId)
        {
            if (ev.type == 1) switchABSlotLocal (ev.slot);
            else if (ev.type == 2) copyABSlotAToBLocal();
            linkLastSeenABVersion = ev.version;
            for (auto* id : myIDs)
                linkLastPublished[id] = apvts.getRawParameterValue (id)->load();
        }
    }
    // Publish step: any of our synced parameters moved locally?
    bool changed = false;
    for (auto* id : myIDs)
    {
        const float cur = apvts.getRawParameterValue (id)->load();
        auto it = linkLastPublished.find (id);
        if (it == linkLastPublished.end() || std::abs (cur - it->second) > 1.0e-4f) { changed = true; break; }
    }
    if (changed)
    {
        entry.values.clear();
        for (auto* id : myIDs)
        {
            const float cur = apvts.getRawParameterValue (id)->load();
            entry.values[id] = cur;
            linkLastPublished[id] = cur;
        }
        entry.version += 1;
        entry.originId = linkInstanceId;
        entry.hasValues = true;
        linkLastSeenVersion = entry.version;
    }
}
juce::uint64 ReviTapeAudioProcessor::getLinkGroupVersion()
{
    if (linkGroupParameter == nullptr) return 0;
    const int group = (int) linkGroupParameter->load();
    if (group <= 0 || group > 3) return 0;
    auto& shared = *linkSharedState;
    const juce::ScopedLock lock (shared.lock);
    return shared.groups[group].version;
}
juce::uint64 ReviTapeAudioProcessor::getLinkABVersion()
{
    if (linkGroupParameter == nullptr) return 0;
    const int group = (int) linkGroupParameter->load();
    if (group <= 0 || group > 3) return 0;
    auto& shared = *linkSharedState;
    const juce::ScopedLock lock (shared.lock);
    return shared.abEvents[group].version;
}

// --- Auto Level (SPEC section 5.2b) ---
// Model-based, static-per-setting compensation. A 1 kHz sine at
// -18 dBFS RMS is rendered through a scratch copy of the tape stage
// at the current settings and at Drive = 0 with the same other
// settings; compensation = -(output RMS ratio in dB), clamped to
// [-24, 0] dB (never boosts, so Drive below 0 gets 0). The scratch
// runs with Wow/Noise forced to 0: those are modulation / hiss
// amounts, not level contributors, and hiss would corrupt the RMS
// measurement (interpretation recorded in PROGRESS.md). Message
// thread only - the scratch DSP is never touched from processBlock.
void ReviTapeAudioProcessor::refreshAutoLevelCompensation()
{
    if (autoLevelParameter == nullptr || autoLevelParameter->load() < 0.5f)
    {
        autoLevelCompTargetDb.store (0.0f);
        return;
    }
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    if (autoLevelScratchRate != sr)
    {
        autoLevelScratch.prepare (sr, 512);
        autoLevelScratchRate = sr;
    }
    const int machine = (int) machineParameter->load();
    const int tape = (int) tapeParameter->load();
    const int speed = (int) speedParameter->load();
    const float bias = biasParameter->load();
    const float drive = driveParameter->load();
    auto measureRms = [&] (float driveDb)
    {
        autoLevelScratch.reset();
        autoLevelScratch.setMachine (machine); autoLevelScratch.setTape (tape);
        autoLevelScratch.setSpeed (speed); autoLevelScratch.setDriveDb (driveDb);
        autoLevelScratch.setBias (bias);
        autoLevelScratch.setWowAmount (0.0f); autoLevelScratch.setNoiseAmount (0.0f);
        // v1.2.0: the scratch follows the current Format / NR / Cal /
        // EQ Std (they change the level through the chain). Print-Thru
        // and Azimuth are forced neutral: they are ghost / spatial
        // tweaks, not level terms (see PROGRESS.md).
        autoLevelScratch.setFormat ((int) formatParameter->load());
        autoLevelScratch.setNR ((int) nrParameter->load());
        autoLevelScratch.setCal ((int) calParameter->load());
        autoLevelScratch.setEqStd ((int) eqStdParameter->load());
        autoLevelScratch.setPrintThru (0.0f); autoLevelScratch.setAzimuth (0.0f);
        autoLevelScratch.snapToTargets();
        // Reference signal: 1 kHz sine at -18 dBFS RMS.
        const double amp = std::sqrt (2.0) * juce::Decibels::decibelsToGain (-18.0);
        const int bs = 512;
        const int settleBlocks = (int) std::ceil (0.25 * sr / bs);
        const int measureBlocks = (int) std::ceil (0.50 * sr / bs);
        juce::AudioBuffer<float> buf (2, bs);
        long long idx = 0; double sum = 0.0; long long count = 0;
        for (int b = 0; b < settleBlocks + measureBlocks; ++b)
        {
            buf.clear();
            for (int n = 0; n < bs; ++n)
            {
                const float s = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) idx / sr));
                buf.setSample (0, n, s); buf.setSample (1, n, s); ++idx;
            }
            autoLevelScratch.process (buf, bs);
            if (b >= settleBlocks)
                for (int n = 0; n < bs; ++n) { const double v = buf.getSample (0, n); sum += v * v; ++count; }
        }
        return std::sqrt (sum / (double) (count > 0 ? count : 1));
    };
    const double rmsRef = measureRms (0.0f);
    const double rmsCur = measureRms (drive);
    double compDb = 0.0;
    if (rmsRef > 1.0e-9 && rmsCur > 1.0e-9)
        compDb = -juce::Decibels::gainToDecibels (rmsCur / rmsRef);
    autoLevelCompTargetDb.store ((float) juce::jlimit (-24.0, 0.0, compDb));
}

// --- Tape Level meter guides (SPEC 5.4a) ---
// Per-tape guide values for the model: the approx. 3% THD (MOL)
// ceiling above the tape's reference level, and the recommended
// peak ceiling (top of the drawn "sweet zone", which starts at
// -6 dB). The reference amplitude is derived from the DSP model
// itself: in the tanh saturation model the 3% THD point sits at a
// peak of about 0.6 x the tape's knee, so reference = that point
// pulled back by the ceiling dB. (456: 0.6*1.10 / 10^(11/20) =
// 0.186; the five tapes land within 0.176..0.212.)
double ReviTapeAudioProcessor::tapeCeilingDb (int tape)
{
    static constexpr double ceiling[5] = { 11.0, 13.0, 11.0, 8.0, 5.0 }; // 456, GP9, 911, 206, 111
    return ceiling[juce::jlimit (0, 4, tape)];
}
double ReviTapeAudioProcessor::tapeSweetTopDb (int tape)
{
    static constexpr double sweetTop[5] = { 3.0, 5.0, 3.0, 2.0, 0.0 };
    return sweetTop[juce::jlimit (0, 4, tape)];
}
double ReviTapeAudioProcessor::tapeReferenceAmp (int tape)
{
    static constexpr double knee[5] = { 1.10, 1.58, 1.04, 0.78, 0.55 }; // mirrors PluginDSP Tables::kneeByTape
    const int t = juce::jlimit (0, 4, tape);
    return 0.6 * knee[t] / std::pow (10.0, tapeCeilingDb (t) / 20.0);
}

// --- Deck crosstalk (SPEC 5.4b) ---
// Receive side, called on the audio thread before dsp.process():
// copies the neighbour tracks' most recent blocks out of the
// shared registry and hands them to the DSP with their gains.
// Neither sends nor receives when Deck/Track is Off or Xtalk is 0
// (zero cost beyond the flag checks).
void ReviTapeAudioProcessor::updateDeckSendReceive (int numSamples)
{
    const int deck = (int) deckParameter->load();
    const int track = (int) trackParameter->load();
    const float xtalk = xtalkParameter->load();
    if (deck <= 0 || deck > 4 || track <= 0 || track > 24 || xtalk <= 0.0f || numSamples <= 0)
    {
        dsp.setDeckBleed (nullptr, nullptr, nullptr, 0);
        return;
    }
    // Amount mapping: linear in dB from about -96 dB at 1 % to the
    // realistic limits at 100 % (-48 dB for +/-1, -70 dB for +/-2),
    // scaled by Format (Multi 1.0, Half 0.5, Quarter 0.7).
    const double t = juce::jlimit (0.0, 100.0, (double) xtalk);
    const double db1 = -96.0 + (t - 1.0) * (48.0 / 99.0);
    const double db2 = -96.0 + (t - 1.0) * (26.0 / 99.0);
    static constexpr double formatScale[3] = { 1.0, 0.5, 0.7 }; // Multi, Half, Quarter
    const double scale = formatScale[juce::jlimit (0, 2, (int) formatParameter->load())];
    const float gains[4] = { (float) (juce::Decibels::decibelsToGain (db2) * scale),
                             (float) (juce::Decibels::decibelsToGain (db1) * scale),
                             (float) (juce::Decibels::decibelsToGain (db1) * scale),
                             (float) (juce::Decibels::decibelsToGain (db2) * scale) };
    const int offsets[4] = { -2, -1, 1, 2 };
    const float* srcL[4] = { nullptr, nullptr, nullptr, nullptr };
    const float* srcR[4] = { nullptr, nullptr, nullptr, nullptr };
    float useGains[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    auto& shared = *deckSharedState;
    for (int i = 0; i < 4; ++i)
    {
        const int nt = track + offsets[i];
        if (nt < 1 || nt > 24) continue;
        auto& slot = shared.slots[deck][nt];
        if (slot.ownerId.load() == 0 || slot.ownerId.load() == linkInstanceId) continue;
        const juce::uint64 tw = slot.totalWritten.load();
        if (tw == 0) continue;
        if (bleedBuffers[i].getNumSamples() < numSamples) bleedBuffers[i].setSize (2, numSamples);
        bleedBuffers[i].clear();
        const juce::uint64 avail = juce::jmin ((juce::uint64) numSamples, tw);
        for (int ch = 0; ch < 2; ++ch)
        {
            float* dst = bleedBuffers[i].getWritePointer (ch);
            for (juce::uint64 k = 0; k < avail; ++k)
                dst[(size_t) (numSamples - (int) avail + (int) k)]
                    = slot.data[ch][(size_t) ((tw - avail + k) % (juce::uint64) keisoplug::DeckSharedState::Slot::bufferSize)];
        }
        srcL[i] = bleedBuffers[i].getReadPointer (0);
        srcR[i] = bleedBuffers[i].getReadPointer (1);
        useGains[i] = gains[i];
    }
    dsp.setDeckBleed (srcL, srcR, useGains, numSamples);
}

void ReviTapeAudioProcessor::applyPresetIfChanged()
{
 const int p=(int)presetParameter->load(); if(lastPreset<0){lastPreset=p;return;} if(p==lastPreset) return; lastPreset=p;
 applyFactoryPreset(p);
}
void ReviTapeAudioProcessor::applyFactoryPreset(int index)
{
 // === PLUGIN-SPECIFIC: factory preset VALUES (SPEC 5.3h) ===
 // One row per preset name in createParameterLayout(), same order.
 // Machine: 0=Swiss MTR 1=Japanese MTR 2=American Master
 // 3=American Tube 4=Swiss Tube 5=American MTR 6=Swiss Modern.
 // Tape: 0=456 1=GP9 2=911 3=206 4=111. Format: 0=Multi 1=Half
 // 2=Quarter. Speed: 0=7.5 1=15 2=30 ips. NR: 0=Off 1=NR A 2=NR SR
 // 3=NR Wide. EQ: 0=NAB 1=IEC. Cal: 0=+3 1=+6 2=+9.
 // Defaults per SPEC 5.3h unless listed: Bias 0, Wow 0, Noise 0,
 // Print 0, Azimuth 0, Mix 100, Auto Level off - so every row sets
 // all of them and switching presets cannot leave values behind.
 // Link Group / Scope are never touched (SPEC 5.1). Output is not
 // touched. Preset 8 is named "80s Wide Multitrack" in the GUI:
 // SPEC 5.3e's trademark rule for user-visible labels wins over
 // the internal list wording (see PROGRESS.md).
 struct P{int machine; int tape; int format; int speed; int nr; int eq; int cal; float drive; float bias; float wow; float noise; float print; float modNoise = 0.0f; int head = 0;};
 static const P presets[]={
  {0,0,1,1, 0,1,1,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 1 Init
  {3,4,2,1, 0,0,0,  6.0f,  0.0f, 0.0f,12.0f, 0.0f}, // 2 50s American Master (Noise 12, SPEC 5.6)
  {4,3,0,1, 0,1,0,  7.0f,  0.0f, 0.0f, 8.0f, 0.0f}, // 3 60s British Tube (Noise 8, SPEC 5.6)
  {5,0,0,1, 1,0,1, 10.0f,  0.0f, 0.0f,10.0f, 0.0f,30.0f}, // 4 70s US Rock Multitrack (Noise 10 + Mod 30, SPEC 5.6)
  {0,2,0,1, 1,1,1,  9.0f,  0.0f, 0.0f,10.0f, 0.0f,30.0f}, // 5 70s Euro Multitrack (Noise 10 + Mod 30, SPEC 5.6)
  {2,0,1,1, 0,0,1,  7.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 6 70s US Master
  {1,0,0,1, 1,0,1,  8.0f,  0.0f, 0.0f,10.0f, 0.0f,30.0f}, // 7 80s Japanese Pop Multitrack (Noise 10 + Mod 30, SPEC 5.6)
  {1,0,0,1, 3,0,1,  9.0f,  0.0f, 0.0f, 6.0f, 0.0f,20.0f}, // 8 80s Wide Multitrack (Noise 6 + Mod 20, SPEC 5.6)
  {0,0,1,2, 2,1,1,  5.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 9 Late 80s Master SR
  {6,1,1,2, 2,1,2,  4.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 10 90s Clean Master
  {6,1,0,1, 2,0,2, 13.0f,  0.0f, 0.0f, 6.0f, 0.0f,20.0f}, // 11 90s Hot Multitrack (Noise 6 + Mod 20, SPEC 5.6)
  {6,2,1,2, 0,1,1,  5.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 12 Euro Modern Master
  {0,0,1,2, 0,1,1,  4.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 13 Master Glue
  {0,0,1,1, 0,1,1,  8.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 14 Warm Bus
  {2,0,1,1, 0,0,2, 12.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 15 Hot Print (Cal +9 on a +6 tape)
  {5,0,0,1, 1,0,1, 12.0f,  0.0f, 0.0f,10.0f, 0.0f,30.0f}, // 16 Punchy Drums (Noise 10 + Mod 30, SPEC 5.6)
  {2,2,1,1, 0,1,1, 10.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 17 Bass Weight
  {1,2,1,2, 0,1,1,  3.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 18 Acoustic Natural
  {4,3,2,0, 3,1,0,  9.0f,  0.0f,20.0f,25.0f, 0.0f,30.0f}, // 19 Vintage Cassette-era Demo (Mod Noise 30, SPEC 5.6)
  {0,0,2,0, 0,1,1, 12.0f,-20.0f,35.0f,20.0f,15.0f,25.0f}, // 20 Lo-Fi Reel (Mod Noise 25, SPEC 5.5b)
  {1,0,0,1, 1,0,1,  8.0f,  0.0f, 0.0f,10.0f, 0.0f,30.0f,1}, // 21 Overdub Sync (Head = Sync, SPEC 5.6)
  {5,3,0,1, 0,0,0,  9.0f,  0.0f, 0.0f,30.0f, 0.0f,60.0f}, // 22 70s Raw Multitrack (SPEC 5.6)
  {2,0,1,1, 0,0,2, 14.0f,  0.0f, 0.0f, 0.0f, 0.0f}, // 23 Hot Vocal Print (SPEC 5.6)
 };
 const auto& pr=presets[juce::jlimit(0,(int)std::size(presets)-1,index)];
 setParameterValue(machineParameterID,(float)pr.machine); setParameterValue(tapeParameterID,(float)pr.tape);
 setParameterValue(formatParameterID,(float)pr.format); setParameterValue(speedParameterID,(float)pr.speed);
 setParameterValue(nrParameterID,(float)pr.nr); setParameterValue(eqStdParameterID,(float)pr.eq);
 setParameterValue(calParameterID,(float)pr.cal); setParameterValue(driveParameterID,pr.drive);
 setParameterValue(biasParameterID,pr.bias); setParameterValue(wowParameterID,pr.wow);
 setParameterValue(noiseParameterID,pr.noise); setParameterValue(printThruParameterID,pr.print);
 setParameterValue(azimuthParameterID,0.0f);
 // Head is Repro in every factory preset except Overdub Sync
 // (SPEC 5.5a / 5.6); Mod Noise follows the row (SPEC 5.5b / 5.6).
 setParameterValue(headParameterID,(float)pr.head); setParameterValue(modNoiseParameterID,pr.modNoise);
 setParameterValue(mixParameterID,100.0f); setParameterValue(autoLevelParameterID,0.0f);
}

void ReviTapeAudioProcessor::prepareToPlay(double sr,int samplesPerBlock)
{
 currentSampleRate=sr;
 dsp.prepare(sr,samplesPerBlock);
 wetBuffer.setSize(2, juce::jmax(1,samplesPerBlock));
 for(auto& b:bleedBuffers) b.setSize(2, juce::jmax(1,samplesPerBlock));
 deckClaimDeck=0; deckClaimTrack=0; // re-claim the deck slot for the new session
 meterLevelDb.store(-60.0f); meterPeakDb.store(-60.0f); meterPeakHoldTimer=0.0f;
 smoothedMix.reset(sr,0.005); smoothedOutput.reset(sr,0.005); smoothedBypassGain.reset(sr,0.04);
 smoothedCompGain.reset(sr,0.05); // Auto Level compensation smoothing (~50 ms, SPEC 5.2b)
 smoothedMix.setCurrentAndTargetValue(mixParameter->load()/100.0f);
 smoothedOutput.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(outputParameter->load()));
 smoothedBypassGain.setCurrentAndTargetValue(bypassParameter->load()>0.5f?0.0f:1.0f);
 smoothedCompGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(autoLevelCompTargetDb.load()));
 compTupleValid=false; // force an Auto Level refresh for the new session
 triggerAsyncUpdate();
 // === PLUGIN-SPECIFIC: push current values into the DSP and snap
 // its internal smoothing, so playback starts click-free ===
 dsp.setMachine((int)machineParameter->load()); dsp.setTape((int)tapeParameter->load());
 dsp.setSpeed((int)speedParameter->load()); dsp.setDriveDb(driveParameter->load());
 dsp.setBias(biasParameter->load()); dsp.setWowAmount(wowParameter->load());
 dsp.setNoiseAmount(noiseParameter->load());
 dsp.setFormat((int)formatParameter->load()); dsp.setNR((int)nrParameter->load());
 dsp.setCal((int)calParameter->load()); dsp.setEqStd((int)eqStdParameter->load());
 dsp.setPrintThru(printThruParameter->load()); dsp.setAzimuth(azimuthParameter->load());
 dsp.setHead((int)headParameter->load()); dsp.setModNoise(modNoiseParameter->load());
 dsp.snapToTargets();
 lastPreset=-1;
 setLatencySamples(dsp.getLatencySamples());
}
void ReviTapeAudioProcessor::releaseResources(){}
bool ReviTapeAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{ const auto& in=layouts.getMainInputChannelSet(); const auto& out=layouts.getMainOutputChannelSet(); return (in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo()) && out==juce::AudioChannelSet::stereo(); }

void ReviTapeAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
 juce::ScopedNoDenormals noDenormals;
 for(auto i=getTotalNumInputChannels(); i<getTotalNumOutputChannels(); ++i) buffer.clear(i,0,buffer.getNumSamples());
 applyPresetIfChanged();
 const int numIn=getTotalNumInputChannels(); const int numSamples=buffer.getNumSamples(); if(numIn<1||getTotalNumOutputChannels()<2) return;
 if(wetBuffer.getNumSamples()<numSamples) wetBuffer.setSize(2,numSamples);
 smoothedMix.setTargetValue(mixParameter->load()/100.0f);
 smoothedOutput.setTargetValue(juce::Decibels::decibelsToGain(outputParameter->load()));
 smoothedBypassGain.setTargetValue(bypassParameter->load()>0.5f?0.0f:1.0f);
 const float* inL=buffer.getReadPointer(0); const float* inR=numIn>1?buffer.getReadPointer(1):inL;
 // Copy input into the wet buffer (mono input mirrored to stereo).
 for(int n=0;n<numSamples;++n){ wetBuffer.setSample(0,n,inL[n]); wetBuffer.setSample(1,n,inR[n]); }
 // === PLUGIN-SPECIFIC: push parameter targets into the DSP once
 // per block; the DSP smooths Drive / Bias / Wow / Noise itself
 // (~5 ms) and crossfades combination coefficients (~20 ms). The
 // DSP runs even while bypassed so its state stays warm and the
 // bypass crossfade has no click on return. ===
 dsp.setMachine((int)machineParameter->load()); dsp.setTape((int)tapeParameter->load());
 dsp.setSpeed((int)speedParameter->load()); dsp.setDriveDb(driveParameter->load());
 dsp.setBias(biasParameter->load()); dsp.setWowAmount(wowParameter->load());
 dsp.setNoiseAmount(noiseParameter->load());
 dsp.setFormat((int)formatParameter->load()); dsp.setNR((int)nrParameter->load());
 dsp.setCal((int)calParameter->load()); dsp.setEqStd((int)eqStdParameter->load());
 dsp.setPrintThru(printThruParameter->load()); dsp.setAzimuth(azimuthParameter->load());
 dsp.setHead((int)headParameter->load()); dsp.setModNoise(modNoiseParameter->load());
 // Auto Level (SPEC 5.2b): if the settings that determine the
 // compensation moved, schedule the scratch re-measurement on the
 // message thread (AsyncUpdater). The measurement itself never
 // runs here on the audio thread.
 {
   const int tM=(int)machineParameter->load(), tT=(int)tapeParameter->load(), tS=(int)speedParameter->load();
   const float tB=biasParameter->load(), tD=driveParameter->load();
   const bool tA=autoLevelParameter!=nullptr&&autoLevelParameter->load()>0.5f;
   const int tF=(int)formatParameter->load(), tN=(int)nrParameter->load(), tC=(int)calParameter->load(), tE=(int)eqStdParameter->load();
   if(!compTupleValid||tM!=compTupleMachine||tT!=compTupleTape||tS!=compTupleSpeed
      ||std::abs(tB-compTupleBias)>1.0e-4f||std::abs(tD-compTupleDrive)>1.0e-4f||tA!=compTupleAutoLevel
      ||tF!=compTupleFormat||tN!=compTupleNR||tC!=compTupleCal||tE!=compTupleEqStd)
   { compTupleMachine=tM; compTupleTape=tT; compTupleSpeed=tS; compTupleBias=tB; compTupleDrive=tD; compTupleAutoLevel=tA;
     compTupleFormat=tF; compTupleNR=tN; compTupleCal=tC; compTupleEqStd=tE; compTupleValid=true; triggerAsyncUpdate(); }
 }
 smoothedCompGain.setTargetValue(juce::Decibels::decibelsToGain(autoLevelCompTargetDb.load()));
 // Deck crosstalk receive (SPEC 5.4b): neighbour blocks are read
 // from the shared registry and handed to the DSP before it runs.
 updateDeckSendReceive(numSamples);
 dsp.process(wetBuffer,numSamples);
 // Tape Level meter ballistics (SPEC 5.4a): VU-like (fast attack
 // ~10 ms, slow release ~300 ms) plus a peak hold (~1 s, then a
 // ~10 dB/s fall). Bookkeeping on the DSP's peak tap only.
 {
   const float peak=dsp.consumeTapePeak();
   const double refAmp=tapeReferenceAmp((int)tapeParameter->load());
   const double blockDb=peak>1.0e-6f?20.0*std::log10((double)peak/refAmp):-60.0;
   const double dt=(double)numSamples/(currentSampleRate>0.0?currentSampleRate:44100.0);
   double lvl=meterLevelDb.load();
   const double coeff=blockDb>lvl?(1.0-std::exp(-dt/0.010)):(1.0-std::exp(-dt/0.300));
   lvl+=(blockDb-lvl)*coeff; meterLevelDb.store((float)lvl);
   double pk=meterPeakDb.load();
   if(blockDb>=pk){ pk=blockDb; meterPeakHoldTimer=1.0f; }
   else { meterPeakHoldTimer-=(float)dt; if(meterPeakHoldTimer<=0.0f) pk=std::max(blockDb,pk-10.0*dt); }
   meterPeakDb.store((float)pk);
 }
 // Deck crosstalk send (SPEC 5.4b): publish this instance's
 // post-tape-stage signal (the DSP tape tap) into its (deck,
 // track) slot. Claiming: the later registration wins; if another
 // instance has taken the slot, this one stops writing until its
 // Deck/Track assignment changes.
 {
   const int deck=(int)deckParameter->load(); const int track=(int)trackParameter->load();
   const bool active=deck>0&&deck<=4&&track>0&&track<=24&&xtalkParameter->load()>0.0f;
   if(active)
   {
     auto& slot=deckSharedState->slots[deck][track];
     if(deckClaimDeck!=deck||deckClaimTrack!=track)
     { const juce::ScopedLock lock(deckSharedState->lock); slot.ownerId.store(linkInstanceId); deckClaimDeck=deck; deckClaimTrack=track; }
     if(slot.ownerId.load()==linkInstanceId)
     {
       const int tapN=dsp.getTapeTapNumSamples();
       if(tapN>0)
       {
         juce::uint64 tw=slot.totalWritten.load();
         for(int n=0;n<tapN;++n){ const size_t pos=(size_t)((tw+(juce::uint64)n)%(juce::uint64)keisoplug::DeckSharedState::Slot::bufferSize);
           slot.data[0][pos]=dsp.getTapeTapChannel(0)[n]; slot.data[1][pos]=dsp.getTapeTapChannel(1)[n]; }
         slot.totalWritten.store(tw+(juce::uint64)tapN);
       }
     }
   }
 }
 float* outL=buffer.getWritePointer(0); float* outR=buffer.getWritePointer(1);
 for(int n=0;n<numSamples;++n){
   const float mix=smoothedMix.getNextValue(); const float outGain=smoothedOutput.getNextValue(); const float wetAmt=smoothedBypassGain.getNextValue();
   // Auto Level compensation sits after the tape stage, before
   // Mix / Output (Output stays a manual trim on top).
   const float comp=smoothedCompGain.getNextValue();
   const float dryL=inL[n], dryR=inR[n];
   const float procL=(dryL*(1.0f-mix)+wetBuffer.getSample(0,n)*comp*mix)*outGain;
   const float procR=(dryR*(1.0f-mix)+wetBuffer.getSample(1,n)*comp*mix)*outGain;
   outL[n]=dryL*(1.0f-wetAmt)+procL*wetAmt;
   outR[n]=dryR*(1.0f-wetAmt)+procR*wetAmt;
 }
}
juce::AudioProcessorEditor* ReviTapeAudioProcessor::createEditor(){ return new ReviTapeAudioProcessorEditor(*this); }
void ReviTapeAudioProcessor::getStateInformation(juce::MemoryBlock& dest){ if(auto state=apvts.copyState(); state.isValid()){ juce::ValueTree ab("ABState"); ab.setProperty("activeSlot",activeABSlot,nullptr); ab.setProperty("slotA",keisoplug::snapshotToJSONString(abSlotA),nullptr); ab.setProperty("slotB",keisoplug::snapshotToJSONString(abSlotB),nullptr); state.addChild(ab,-1,nullptr); std::unique_ptr<juce::XmlElement> xml(state.createXml()); copyXmlToBinary(*xml,dest);} }
void ReviTapeAudioProcessor::setStateInformation(const void* data,int size){ std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data,size)); if(xml!=nullptr&&xml->hasTagName(apvts.state.getType())){ auto tree=juce::ValueTree::fromXml(*xml); auto ab=tree.getChildWithName("ABState"); abSlotA={}; abSlotB={}; activeABSlot=0; if(ab.isValid()){ abSlotA=keisoplug::snapshotFromJSONString(ab.getProperty("slotA","").toString()); abSlotB=keisoplug::snapshotFromJSONString(ab.getProperty("slotB","").toString()); activeABSlot=juce::jlimit(0,1,(int)ab.getProperty("activeSlot",0)); } apvts.replaceState(tree); lastPreset=-1; } }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return new ReviTapeAudioProcessor(); }
