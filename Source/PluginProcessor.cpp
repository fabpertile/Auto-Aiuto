#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
juce::AudioProcessorValueTreeState::ParameterLayout makeParams() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<juce::AudioParameterFloat>("attack","Attack",juce::NormalisableRange<float>(1,500,1),20,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("hold","Hold",juce::NormalisableRange<float>(0,1500,1),180,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("decay","Decay",juce::NormalisableRange<float>(1,1500,1),120,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("release","Release",juce::NormalisableRange<float>(1,3000,1),350,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("maxAttenuation","Max Attenuation",juce::NormalisableRange<float>(6,80,0.5f),80,"dB"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("selectivity","Selectivity",juce::NormalisableRange<float>(0,40,0.1f),6,"dB"));
    p.push_back(std::make_unique<juce::AudioParameterBool>("enabled","Transmit automation",false));
    return {p.begin(),p.end()};
}
int nuendoCcForDb(float db) {
    struct Point { float db; int cc; };
    static constexpr Point curve[]={{-70,0},{-49.3f,6},{-32.3f,16},{-21.9f,29},{-16.3f,40},{-10.5f,56},{-4.97f,76},{0,100}};
    db=juce::jlimit(-70.0f,0.0f,db);
    for(size_t i=1;i<std::size(curve);++i) if(db<=curve[i].db) {
        const auto& a=curve[i-1]; const auto& b=curve[i];
        return juce::jlimit(0,100,(int)std::lround(a.cc+(db-a.db)/(b.db-a.db)*(b.cc-a.cc)));
    }
    return 100;
}
float coeff(double sr,float ms) { return std::exp(-1.0f/(float(sr)*juce::jmax(1.0f,ms)*0.001f)); }
}

AutoAiutoAudioProcessor::AutoAiutoAudioProcessor()
: AudioProcessor(BusesProperties().withInput("Microphones 1-8",juce::AudioChannelSet::discreteChannels(8),true)
 .withOutput("Audio Pass-through 1-8",juce::AudioChannelSet::discreteChannels(8),true)),
 parameters(*this,nullptr,"AUTOAIUTO",makeParams()) {}
AutoAiutoAudioProcessor::~AutoAiutoAudioProcessor(){ releaseResources(); }
bool AutoAiutoAudioProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
 return l.getMainInputChannelSet().size()==8 && l.getMainOutputChannelSet().size()==8;
}
void AutoAiutoAudioProcessor::prepareToPlay(double sr,int) {
 sampleRate=sr; detector.fill(0); gainDb.fill(-80); smoothedGainDb.fill(-80);
 holdSamples.fill(0); holding.fill(false); dominantChannel=-1;
 samplesUntilNextSend=0; wasEnabled=false;
 if(bridgeSocket>=0) ::close(bridgeSocket);
 bridgeSocket=::socket(AF_INET,SOCK_DGRAM,0);
 if(bridgeSocket>=0){int f=fcntl(bridgeSocket,F_GETFL,0);fcntl(bridgeSocket,F_SETFL,f|O_NONBLOCK);}
}
void AutoAiutoAudioProcessor::releaseResources(){if(bridgeSocket>=0){::close(bridgeSocket);bridgeSocket=-1;}}
void AutoAiutoAudioProcessor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) {
 juce::ignoreUnused(midi); juce::ScopedNoDenormals noDenormals;
 const int n=audio.getNumSamples(); if(n<=0||audio.getNumChannels()<8)return;
 const float attack=parameters.getRawParameterValue("attack")->load();
 const float holdMs=parameters.getRawParameterValue("hold")->load();
 const float decay=parameters.getRawParameterValue("decay")->load();
 const float release=parameters.getRawParameterValue("release")->load();
 const float maxAtt=parameters.getRawParameterValue("maxAttenuation")->load();
 const float selectivity=parameters.getRawParameterValue("selectivity")->load();
 const bool enabled=parameters.getRawParameterValue("enabled")->load()>0.5f;
 const float attackC=coeff(sampleRate,attack), releaseC=coeff(sampleRate,release);
 std::array<float,8> levels{};
 constexpr float floorLevel=1.0e-7f;
 for(int c=0;c<8;++c) {
   const float* x=audio.getReadPointer(c); double energy=0.0;
   for(int i=0;i<n;++i) energy+=(double)x[i]*x[i];
   const float rms=(float)std::sqrt(energy/(double)n);
   const float cff=rms>detector[(size_t)c]?attackC:releaseC;
   detector[(size_t)c]=rms+(detector[(size_t)c]-rms)*std::pow(cff,(float)n);
   levels[(size_t)c]=detector[(size_t)c];
 }
 int strongest=-1; float strongestLevel=floorLevel;
 for(int c=0;c<8;++c) if(levels[(size_t)c]>strongestLevel){strongest=c;strongestLevel=levels[(size_t)c];}
 if(strongest>=0) {
   if(dominantChannel<0 || levels[(size_t)dominantChannel]<=floorLevel) dominantChannel=strongest;
   else if(strongest!=dominantChannel) {
     const float incumbent=levels[(size_t)dominantChannel];
     if(strongestLevel>incumbent*1.12201845f) dominantChannel=strongest; // 1 dB takeover hysteresis
   }
 }
 std::array<bool,8> cohort{};
 if(dominantChannel>=0 && levels[(size_t)dominantChannel]>floorLevel) {
   const float threshold=levels[(size_t)dominantChannel]*juce::Decibels::decibelsToGain(-selectivity);
   for(int c=0;c<8;++c) cohort[(size_t)c]=levels[(size_t)c]>floorLevel && levels[(size_t)c]>=threshold;
 }
 int cohortCount=0; for(bool b:cohort) if(b)++cohortCount;
 const float sharedDb=cohortCount>0 ? -10.0f*std::log10((float)cohortCount) : -maxAtt;
 unsigned char packet[12]={0x41,0x41,0x49,static_cast<unsigned char>(enabled?'1':'0'),0,0,0,0,0,0,0,0};
 const bool justEnabled=enabled&&!wasEnabled;
 for(int c=0;c<8;++c) {
   const size_t k=(size_t)c;
   const float target=cohort[k]?sharedDb:-maxAtt;
   const float current=smoothedGainDb[k];
   if(cohort[k]) {
     holding[k]=false; holdSamples[k]=0;
     const float cff=coeff(sampleRate,attack);
     smoothedGainDb[k]=target+(current-target)*std::pow(cff,(float)n);
   } else if(justEnabled) {
     smoothedGainDb[k]=std::min(current,target); holding[k]=false; holdSamples[k]=0;
   } else if(dominantChannel>=0 && current>target+0.05f) {
     if(!holding[k]) { holding[k]=true; holdSamples[k]=(int64_t)std::llround(sampleRate*holdMs*0.001); }
     if(holdSamples[k]>0) holdSamples[k]=juce::jmax<int64_t>(0,holdSamples[k]-n);
     else {
       const float cff=coeff(sampleRate,decay);
       smoothedGainDb[k]=target+(current-target)*std::pow(cff,(float)n);
     }
   } else {
     holding[k]=false; holdSamples[k]=0;
     const float cff=coeff(sampleRate,release);
     smoothedGainDb[k]=target+(current-target)*std::pow(cff,(float)n);
   }
   gainDb[k]=smoothedGainDb[k];
   packet[4+c]=(unsigned char)nuendoCcForDb(gainDb[k]);
 }
 if(bridgeSocket>=0) {
   const bool send=enabled?(samplesUntilNextSend<=0):wasEnabled;
   if(send) {
     sockaddr_in dest{}; dest.sin_family=AF_INET; dest.sin_port=htons(49321); dest.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
     ::sendto(bridgeSocket,packet,sizeof(packet),0,(sockaddr*)&dest,sizeof(dest));
     samplesUntilNextSend=juce::jmax(1,(int)std::round(sampleRate/30.0));
   }
 }
 samplesUntilNextSend-=n; wasEnabled=enabled;
 // Audio is intentionally untouched: the plug-in generates fader automation only.
}
std::array<float,8> AutoAiutoAudioProcessor::getActivity() const{return detector;}
std::array<float,8> AutoAiutoAudioProcessor::getGainDb() const{return gainDb;}
void AutoAiutoAudioProcessor::getStateInformation(juce::MemoryBlock& d){auto s=parameters.copyState();std::unique_ptr<juce::XmlElement>x(s.createXml());copyXmlToBinary(*x,d);}
void AutoAiutoAudioProcessor::setStateInformation(const void*d,int size){std::unique_ptr<juce::XmlElement>x(getXmlFromBinary(d,size));if(x&&x->hasTagName(parameters.state.getType()))parameters.replaceState(juce::ValueTree::fromXml(*x));}
juce::AudioProcessorEditor* AutoAiutoAudioProcessor::createEditor(){return new AutoAiutoAudioProcessorEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new AutoAiutoAudioProcessor();}
