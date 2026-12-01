#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

static juce::AudioProcessorValueTreeState::ParameterLayout makeParams() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<juce::AudioParameterFloat>("attack", "Attack", juce::NormalisableRange<float>(1.0f,100.0f,0.1f),10.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("release", "Release", juce::NormalisableRange<float>(50.0f,2000.0f,1.0f),350.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("floor", "Activity threshold", juce::NormalisableRange<float>(-80.0f,-20.0f,0.5f),-55.0f,"dBFS"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("maxatt", "Max attenuation", juce::NormalisableRange<float>(6.0f,40.0f,0.5f),20.0f,"dB"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("trim", "Input trim", juce::NormalisableRange<float>(-12.0f,12.0f,0.1f),0.0f,"dB"));
    p.push_back(std::make_unique<juce::AudioParameterBool>("enabled", "Automation output", false));
    return {p.begin(),p.end()};
}
AutoAiutoAudioProcessor::AutoAiutoAudioProcessor()
: AudioProcessor(BusesProperties().withInput("Microphones 1-8", juce::AudioChannelSet::discreteChannels(8), true)), parameters(*this,nullptr,"AUTOAIUTO",makeParams()) { lastCC.fill(-1); }
bool AutoAiutoAudioProcessor::isBusesLayoutSupported(const BusesLayout& l) const { return l.getMainInputChannelSet().size()==8 && l.getMainOutputChannelSet().isDisabled(); }
void AutoAiutoAudioProcessor::prepareToPlay(double sr,int) {
    sampleRate=sr; envelope.fill(0); gainDb.fill(0); lastCC.fill(-1);
    if (bridgeSocket >= 0) ::close(bridgeSocket);
    bridgeSocket = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (bridgeSocket >= 0) {
        const int flags = fcntl(bridgeSocket, F_GETFL, 0);
        fcntl(bridgeSocket, F_SETFL, flags | O_NONBLOCK);
    }
}
AutoAiutoAudioProcessor::~AutoAiutoAudioProcessor() { releaseResources(); }
void AutoAiutoAudioProcessor::releaseResources() {
    if (bridgeSocket >= 0) { ::close(bridgeSocket); bridgeSocket = -1; }
}
void AutoAiutoAudioProcessor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int n=audio.getNumSamples();
    if(audio.getNumChannels()<8 || n==0) return;
    const float attack=parameters.getRawParameterValue("attack")->load(), release=parameters.getRawParameterValue("release")->load();
    const float floorDb=parameters.getRawParameterValue("floor")->load(), maxAtt=parameters.getRawParameterValue("maxatt")->load();
    const float trim=juce::Decibels::decibelsToGain(parameters.getRawParameterValue("trim")->load());
    const bool enabled=parameters.getRawParameterValue("enabled")->load()>0.5f;
    const float a=std::exp(-1.0f/(float(sampleRate)*attack*0.001f));
    const float r=std::exp(-1.0f/(float(sampleRate)*release*0.001f));
    std::array<float,8> activity{}; float sum=0.0f;
    unsigned char bridgePacket[12] = { 'A', 'A', 'I', enabled ? '1' : '0' };
    for(int c=0;c<8;++c){
        const float share=sum>1.0e-8f?activity[(size_t)c]/sum:0.0f;
        float db=share>0.0f?juce::Decibels::gainToDecibels(share):-maxAtt;
        db=juce::jlimit(-maxAtt,0.0f,db+9.0f);
        gainDb[(size_t)c]=db;
        const int value=juce::jlimit(0,127,(int)std::round((db+maxAtt)/maxAtt*127.0f));
        bridgePacket[4+c] = static_cast<unsigned char>(value);
        if(enabled && (lastCC[(size_t)c]<0 || std::abs(value-lastCC[(size_t)c])>=1)){
            midi.addEvent(juce::MidiMessage::controllerEvent(c+1,7,value),0);
            lastCC[(size_t)c]=value;
        }
        if(!enabled) lastCC[(size_t)c]=-1;
    }
    if (bridgeSocket >= 0) {
        sockaddr_in destination{};
        destination.sin_family = AF_INET;
        destination.sin_port = htons(49321);
        destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ::sendto(bridgeSocket, bridgePacket, sizeof(bridgePacket), 0,
                 reinterpret_cast<sockaddr*>(&destination), sizeof(destination));
    }
    audio.clear(); // Analysis-only: no audio is passed through or recorded.
}
std::array<float,8> AutoAiutoAudioProcessor::getActivity() const { return envelope; }
std::array<float,8> AutoAiutoAudioProcessor::getGainDb() const { return gainDb; }
void AutoAiutoAudioProcessor::getStateInformation(juce::MemoryBlock& d){ auto s=parameters.copyState(); std::unique_ptr<juce::XmlElement> x(s.createXml()); copyXmlToBinary(*x,d); }
void AutoAiutoAudioProcessor::setStateInformation(const void* d,int size){ std::unique_ptr<juce::XmlElement> x(getXmlFromBinary(d,size)); if(x && x->hasTagName(parameters.state.getType())) parameters.replaceState(juce::ValueTree::fromXml(*x)); }
juce::AudioProcessorEditor* AutoAiutoAudioProcessor::createEditor() { return new AutoAiutoAudioProcessorEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return new AutoAiutoAudioProcessor(); }
