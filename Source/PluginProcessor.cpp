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
 { static std::atomic<int> nextLinkInstanceId { 1 }; linkInstanceId = nextLinkInstanceId++; }
}
ReviTapeAudioProcessor::~ReviTapeAudioProcessor()=default;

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
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{machineParameterID,1},"Machine",juce::StringArray{"Swiss","Japanese","American"},0));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{tapeParameterID,1},"Tape",juce::StringArray{"456","GP9","911"},0));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{speedParameterID,1},"Speed",juce::StringArray{"7.5 ips","15 ips","30 ips"},1));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{driveParameterID,1},"Drive",juce::NormalisableRange<float>(-12.0f,24.0f,0.1f),0.0f,dbAttr));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{biasParameterID,1},"Bias",juce::NormalisableRange<float>(-50.0f,50.0f,0.5f),0.0f));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{wowParameterID,1},"Wow/Flutter",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));
 layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{noiseParameterID,1},"Noise",juce::NormalisableRange<float>(0.0f,100.0f,0.5f),0.0f,pct));
 // Instance linking (SPEC 5.1): per-instance, stored in the state,
 // factory presets never touch these two parameters.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{linkGroupParameterID,1},"Link Group",juce::StringArray{"Off","A","B","C"},0));
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{linkScopeParameterID,1},"Link Scope",juce::StringArray{"Combination","All","Power Only"},0));

 // Factory preset selector. The editor reads these names back from
 // this parameter, so this list is the single source of truth.
 // Standing rule: 10 or more factory presets from v1.0.
 layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{presetParameterID,1},"Preset",juce::StringArray{
   "Init",
   // === PLUGIN-SPECIFIC: ReviTape factory presets (SPEC section 6) ===
   "Master Glue","Warm Bus","Hot Print","Clean Master","Bright Pop",
   "Vocal Tape","Punchy Drums","Bass Weight","Acoustic Natural","Rock Master",
   "Half Speed Weight","Lo-Fi Reel","Subtle Console Bus"
 },0));
 return layout;
}

void ReviTapeAudioProcessor::setParameterValue(const char* id,float v){ if(auto* p=apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); }

// Snapshots cover EVERY parameter except the preset selector, so new
// plugin parameters are included automatically - no list to maintain.
keisoplug::ParameterSnapshot ReviTapeAudioProcessor::captureParameterSnapshot()
{
 keisoplug::ParameterSnapshot s; s.initialised=true;
 for(auto* p:getParameters()) if(auto* rp=dynamic_cast<juce::RangedAudioParameter*>(p))
 { if(rp->paramID==presetParameterID) continue; s.values[rp->paramID]=rp->convertFrom0to1(rp->getValue()); }
 return s;
}
void ReviTapeAudioProcessor::applyParameterSnapshot(const keisoplug::ParameterSnapshot& s)
{
 if(!s.initialised) return;
 for(auto* p:getParameters()) if(auto* rp=dynamic_cast<juce::RangedAudioParameter*>(p))
 { auto it=s.values.find(rp->paramID); if(it!=s.values.end()) rp->setValueNotifyingHost(rp->convertTo0to1(it->second)); }
}
void ReviTapeAudioProcessor::setActiveABSlot(int slot){ slot=juce::jlimit(0,1,slot); if(slot==activeABSlot) return; auto cur=captureParameterSnapshot(); (activeABSlot==0?abSlotA:abSlotB)=cur; activeABSlot=slot; auto& inc=(slot==0?abSlotA:abSlotB); if(!inc.initialised) inc=cur; else applyParameterSnapshot(inc); }
void ReviTapeAudioProcessor::copyABSlotAToB(){ if(activeABSlot==0||!abSlotA.initialised) abSlotA=captureParameterSnapshot(); abSlotB=abSlotA; }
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
                 P::outputParameterID, P::bypassParameterID };
    // Combination (default)
    return { P::machineParameterID, P::tapeParameterID, P::speedParameterID, P::biasParameterID, P::bypassParameterID };
}
} // namespace
void ReviTapeAudioProcessor::pollLink()
{
    if (linkGroupParameter == nullptr || linkScopeParameter == nullptr) return;
    const int group = (int) linkGroupParameter->load();
    const int scope = (int) linkScopeParameter->load();
    if (group <= 0 || group > 3) { linkJoinedGroup = 0; linkLastPublished.clear(); return; }
    if (group != linkJoinedGroup || scope != linkJoinedScope)
    {
        // (Re)joining: forget what we knew so an existing group state
        // is applied first, and our own values only publish after.
        linkJoinedGroup = group; linkJoinedScope = scope;
        linkLastSeenVersion = 0; linkLastPublished.clear();
    }
    auto& shared = *linkSharedState;
    const juce::ScopedLock lock (shared.lock);
    auto& entry = shared.groups[group];
    const auto myIDs = linkScopeParameterIDs (scope);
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

void ReviTapeAudioProcessor::applyPresetIfChanged()
{
 const int p=(int)presetParameter->load(); if(lastPreset<0){lastPreset=p;return;} if(p==lastPreset) return; lastPreset=p;
 applyFactoryPreset(p);
}
void ReviTapeAudioProcessor::applyFactoryPreset(int index)
{
 // === PLUGIN-SPECIFIC: factory preset VALUES (SPEC section 6) ===
 // One row per preset name in createParameterLayout(), same order.
 // Machine: 0=Swiss 1=Japanese 2=American. Tape: 0=456 1=GP9 2=911.
 // Speed: 0=7.5 1=15 2=30 ips. Bias / Wow / Noise default to 0 in a
 // preset row when the SPEC does not list them (interpretation,
 // recorded in PROGRESS.md), so switching away from Lo-Fi Reel
 // cannot leave wow/noise behind. Mix / Output are NOT touched
 // except where the SPEC lists them (Subtle Console Bus: Mix 70).
 struct P{int machine; int tape; int speed; float drive; float bias; float wow; float noise; float mix; bool setMix;};
 static const P presets[]={
  {0,0,1,  0.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Init
  {0,0,2,  4.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Master Glue
  {0,0,1,  8.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Warm Bus
  {0,0,1, 14.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Hot Print
  {1,1,2,  3.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Clean Master
  {1,1,1,  6.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Bright Pop
  {1,0,1,  7.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Vocal Tape
  {2,0,1, 12.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Punchy Drums
  {2,2,1, 10.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Bass Weight
  {1,2,2,  3.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Acoustic Natural
  {2,1,1,  9.0f,  0.0f, 0.0f, 0.0f, 100.0f,false}, // Rock Master
  {0,2,0, 10.0f,  0.0f,15.0f, 0.0f, 100.0f,false}, // Half Speed Weight
  {0,0,0, 12.0f,-20.0f,35.0f,20.0f, 100.0f,false}, // Lo-Fi Reel
  {2,1,2,  2.0f,  0.0f, 0.0f, 0.0f,  70.0f,true }, // Subtle Console Bus
 };
 const auto& pr=presets[juce::jlimit(0,(int)std::size(presets)-1,index)];
 setParameterValue(machineParameterID,(float)pr.machine); setParameterValue(tapeParameterID,(float)pr.tape);
 setParameterValue(speedParameterID,(float)pr.speed); setParameterValue(driveParameterID,pr.drive);
 setParameterValue(biasParameterID,pr.bias); setParameterValue(wowParameterID,pr.wow);
 setParameterValue(noiseParameterID,pr.noise);
 if(pr.setMix) setParameterValue(mixParameterID,pr.mix);
}

void ReviTapeAudioProcessor::prepareToPlay(double sr,int samplesPerBlock)
{
 currentSampleRate=sr;
 dsp.prepare(sr,samplesPerBlock);
 wetBuffer.setSize(2, juce::jmax(1,samplesPerBlock));
 smoothedMix.reset(sr,0.005); smoothedOutput.reset(sr,0.005); smoothedBypassGain.reset(sr,0.04);
 smoothedMix.setCurrentAndTargetValue(mixParameter->load()/100.0f);
 smoothedOutput.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(outputParameter->load()));
 smoothedBypassGain.setCurrentAndTargetValue(bypassParameter->load()>0.5f?0.0f:1.0f);
 // === PLUGIN-SPECIFIC: push current values into the DSP and snap
 // its internal smoothing, so playback starts click-free ===
 dsp.setMachine((int)machineParameter->load()); dsp.setTape((int)tapeParameter->load());
 dsp.setSpeed((int)speedParameter->load()); dsp.setDriveDb(driveParameter->load());
 dsp.setBias(biasParameter->load()); dsp.setWowAmount(wowParameter->load());
 dsp.setNoiseAmount(noiseParameter->load()); dsp.snapToTargets();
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
 dsp.process(wetBuffer,numSamples);
 float* outL=buffer.getWritePointer(0); float* outR=buffer.getWritePointer(1);
 for(int n=0;n<numSamples;++n){
   const float mix=smoothedMix.getNextValue(); const float outGain=smoothedOutput.getNextValue(); const float wetAmt=smoothedBypassGain.getNextValue();
   const float dryL=inL[n], dryR=inR[n];
   const float procL=(dryL*(1.0f-mix)+wetBuffer.getSample(0,n)*mix)*outGain;
   const float procR=(dryR*(1.0f-mix)+wetBuffer.getSample(1,n)*mix)*outGain;
   outL[n]=dryL*(1.0f-wetAmt)+procL*wetAmt;
   outR[n]=dryR*(1.0f-wetAmt)+procR*wetAmt;
 }
}
juce::AudioProcessorEditor* ReviTapeAudioProcessor::createEditor(){ return new ReviTapeAudioProcessorEditor(*this); }
void ReviTapeAudioProcessor::getStateInformation(juce::MemoryBlock& dest){ if(auto state=apvts.copyState(); state.isValid()){ juce::ValueTree ab("ABState"); ab.setProperty("activeSlot",activeABSlot,nullptr); ab.setProperty("slotA",keisoplug::snapshotToJSONString(abSlotA),nullptr); ab.setProperty("slotB",keisoplug::snapshotToJSONString(abSlotB),nullptr); state.addChild(ab,-1,nullptr); std::unique_ptr<juce::XmlElement> xml(state.createXml()); copyXmlToBinary(*xml,dest);} }
void ReviTapeAudioProcessor::setStateInformation(const void* data,int size){ std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data,size)); if(xml!=nullptr&&xml->hasTagName(apvts.state.getType())){ auto tree=juce::ValueTree::fromXml(*xml); auto ab=tree.getChildWithName("ABState"); abSlotA={}; abSlotB={}; activeABSlot=0; if(ab.isValid()){ abSlotA=keisoplug::snapshotFromJSONString(ab.getProperty("slotA","").toString()); abSlotB=keisoplug::snapshotFromJSONString(ab.getProperty("slotB","").toString()); activeABSlot=juce::jlimit(0,1,(int)ab.getProperty("activeSlot",0)); } apvts.replaceState(tree); lastPreset=-1; } }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return new ReviTapeAudioProcessor(); }
