#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

static juce::AudioProcessorValueTreeState::ParameterLayout makeParams() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    // Detector ballistics: smooth the measured microphone levels.
    p.push_back(std::make_unique<juce::AudioParameterFloat>("attack", "Detector Attack", juce::NormalisableRange<float>(1.0f,100.0f,0.1f),10.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("release", "Detector Release", juce::NormalisableRange<float>(1.0f,2000.0f,1.0f),350.0f,"ms"));
    // Output ballistics: smooth the fader targets after gain-sharing is calculated.
    p.push_back(std::make_unique<juce::AudioParameterFloat>("gainAttack", "Fader Attack", juce::NormalisableRange<float>(1.0f,500.0f,1.0f),80.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("gainRelease", "Fader Release", juce::NormalisableRange<float>(1.0f,3000.0f,1.0f),600.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("floor", "Activity threshold", juce::NormalisableRange<float>(-80.0f,-20.0f,0.5f),-55.0f,"dBFS"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("maxatt", "Max attenuation", juce::NormalisableRange<float>(6.0f,40.0f,0.5f),20.0f,"dB"));
    // Per-microphone preference: 100% is neutral, 200% doubles the channel's
    // contribution to the gain-sharing calculation, and 0% excludes it.
    for (int i = 0; i < 8; ++i) {
        const auto id = "weight" + juce::String(i + 1);
        const auto name = "Mic " + juce::String(i + 1) + " Weight";
        p.push_back(std::make_unique<juce::AudioParameterFloat>(
            id, name, juce::NormalisableRange<float>(0.0f,200.0f,1.0f),100.0f,"%"));
        p.push_back(std::make_unique<juce::AudioParameterBool>(
            "mute" + juce::String(i + 1), "Mic " + juce::String(i + 1) + " Mute", false));
    }
    p.push_back(std::make_unique<juce::AudioParameterFloat>("trim", "Input trim", juce::NormalisableRange<float>(-12.0f,12.0f,0.1f),0.0f,"dB"));
    p.push_back(std::make_unique<juce::AudioParameterBool>("enabled", "Automation output", false));
    return {p.begin(),p.end()};
}

AutoAiutoAudioProcessor::AutoAiutoAudioProcessor()
: AudioProcessor(BusesProperties()
    .withInput("Microphones 1-8", juce::AudioChannelSet::discreteChannels(8), true)
    .withOutput("Audio Pass-through 1-8", juce::AudioChannelSet::discreteChannels(8), true)),
  parameters(*this,nullptr,"AUTOAIUTO",makeParams())
{
}

bool AutoAiutoAudioProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.getMainInputChannelSet().size()==8 &&
           l.getMainOutputChannelSet().size()==8;
}

void AutoAiutoAudioProcessor::prepareToPlay(double sr,int) {
    sampleRate=sr;
    envelope.fill(0);
    gainDb.fill(0);
    smoothedGainDb.fill(0);
    samplesUntilNextSend=0;
    wasEnabled=false;

    if (bridgeSocket >= 0)
        ::close(bridgeSocket);

    bridgeSocket = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (bridgeSocket >= 0) {
        const int flags = fcntl(bridgeSocket, F_GETFL, 0);
        fcntl(bridgeSocket, F_SETFL, flags | O_NONBLOCK);
    }
}

AutoAiutoAudioProcessor::~AutoAiutoAudioProcessor() {
    releaseResources();
}

void AutoAiutoAudioProcessor::releaseResources() {
    if (bridgeSocket >= 0) {
        ::close(bridgeSocket);
        bridgeSocket = -1;
    }
}

void AutoAiutoAudioProcessor::processBlock(juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi) {
    juce::ignoreUnused(midi);
    juce::ScopedNoDenormals noDenormals;

    const int n=audio.getNumSamples();
    if(audio.getNumChannels()<8 || n==0)
        return;

    const float detectorAttack=parameters.getRawParameterValue("attack")->load();
    const float detectorRelease=parameters.getRawParameterValue("release")->load();
    const float faderAttack=parameters.getRawParameterValue("gainAttack")->load();
    const float faderRelease=parameters.getRawParameterValue("gainRelease")->load();
    const float floorDb=parameters.getRawParameterValue("floor")->load();
    const float maxAtt=parameters.getRawParameterValue("maxatt")->load();
    const float trim=juce::Decibels::decibelsToGain(parameters.getRawParameterValue("trim")->load());
    const bool enabled=parameters.getRawParameterValue("enabled")->load()>0.5f;

    const float detectorA=std::exp(-1.0f/(float(sampleRate)*detectorAttack*0.001f));
    const float detectorR=std::exp(-1.0f/(float(sampleRate)*detectorRelease*0.001f));
    const float faderA=std::exp(-1.0f/(float(sampleRate)*faderAttack*0.001f));
    const float faderR=std::exp(-1.0f/(float(sampleRate)*faderRelease*0.001f));

    std::array<float,8> activity{};
    std::array<float,8> weightedActivity{};
    std::array<bool,8> soloEligible{};
    float sum=0.0f;

    // Analyse each pre-fader input independently. Audio samples are never modified.
    for(int c=0;c<8;++c) {
        float peak=0.0f;
        const float* x=audio.getReadPointer(c);
        for(int i=0;i<n;++i)
            peak=std::max(peak,std::abs(x[i]*trim));

        const float target=peak>juce::Decibels::decibelsToGain(floorDb)?peak:0.0f;
        const float coeff=target>envelope[(size_t)c]?detectorA:detectorR;
        envelope[(size_t)c]=target+(envelope[(size_t)c]-target)*std::pow(coeff,(float)n);
        activity[(size_t)c]=envelope[(size_t)c];
        const auto weightId = "weight" + juce::String(c + 1);
        const auto muteId = "mute" + juce::String(c + 1);
        const float weight = parameters.getRawParameterValue(weightId)->load() * 0.01f;
        const bool muted = parameters.getRawParameterValue(muteId)->load() > 0.5f;
        weightedActivity[(size_t)c] = muted ? 0.0f : activity[(size_t)c] * weight;
        sum += weightedActivity[(size_t)c];

        // Nuendo's pre-fader sends honour Solo and Mute. A sole live input
        // therefore identifies the soloed/only-active microphone. Use a
        // separate low presence threshold so quiet speech is not mistaken
        // for silence by the user-adjustable gain-sharing activity threshold.
        constexpr float soloPresenceThreshold = 0.0001f; // -80 dBFS
        soloEligible[(size_t)c] = !muted && weight > 0.0f && peak > soloPresenceThreshold;
    }

    int soleInput = -1;
    int presentInputs = 0;
    for (int c = 0; c < 8; ++c) {
        if (soloEligible[(size_t)c]) {
            soleInput = c;
            ++presentInputs;
        }
    }
    if (presentInputs != 1)
        soleInput = -1;

    unsigned char bridgePacket[12] = {
        0x41, 0x41, 0x49, static_cast<unsigned char>(enabled ? '1' : '0'),
        0,0,0,0,0,0,0,0
    };

    // Calculate target gain shares, then apply separate asymmetric fader ballistics.
    for(int c=0;c<8;++c) {
        const float share=sum>1.0e-8f?weightedActivity[(size_t)c]/sum:0.0f;
        // If Nuendo's pre-fader routing leaves exactly one microphone live,
        // treat it as soloed: it receives the entire gain share even when
        // its voice is below the normal activity threshold. All others are
        // driven to maximum attenuation.
        float targetDb = soleInput >= 0
            ? (c == soleInput ? 0.0f : -maxAtt)
            : (share > 0.0f ? juce::Decibels::gainToDecibels(share) : -maxAtt);
        // Do not add a fixed make-up offset here: it pushes stronger shares
        // against the 0 dB ceiling and compresses the audible difference between
        // microphone weights. The weighted share itself defines the relative fader.
        targetDb=juce::jlimit(-maxAtt,0.0f,targetDb);

        const float coeff=targetDb<smoothedGainDb[(size_t)c]?faderA:faderR;
        smoothedGainDb[(size_t)c]=targetDb+(smoothedGainDb[(size_t)c]-targetDb)*std::pow(coeff,(float)n);
        gainDb[(size_t)c]=smoothedGainDb[(size_t)c];

        const int value=juce::jlimit(0,127,(int)std::round((gainDb[(size_t)c]+maxAtt)/maxAtt*127.0f));
        bridgePacket[4+c]=static_cast<unsigned char>(value);
    }

    // Limit the control stream to 30 updates per second. Send a disable packet once
    // when automation is switched off so the bridge resets its change filter.
    if(bridgeSocket>=0) {
        const bool shouldSend = enabled ? (samplesUntilNextSend<=0) : wasEnabled;
        if(shouldSend) {
            sockaddr_in destination{};
            destination.sin_family=AF_INET;
            destination.sin_port=htons(49321);
            destination.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
            ::sendto(bridgeSocket,bridgePacket,sizeof(bridgePacket),0,
                     reinterpret_cast<sockaddr*>(&destination),sizeof(destination));
            samplesUntilNextSend=std::max(1,(int)std::round(sampleRate/30.0));
        }
    }

    samplesUntilNextSend-=n;
    wasEnabled=enabled;

    // Intentionally no audio writes: the eight-channel signal passes through unchanged.
}

std::array<float,8> AutoAiutoAudioProcessor::getActivity() const { return envelope; }
std::array<float,8> AutoAiutoAudioProcessor::getGainDb() const { return gainDb; }

void AutoAiutoAudioProcessor::getStateInformation(juce::MemoryBlock& d) {
    auto s=parameters.copyState();
    std::unique_ptr<juce::XmlElement> x(s.createXml());
    copyXmlToBinary(*x,d);
}

void AutoAiutoAudioProcessor::setStateInformation(const void* d,int size) {
    std::unique_ptr<juce::XmlElement> x(getXmlFromBinary(d,size));
    if(x && x->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*x));
}

juce::AudioProcessorEditor* AutoAiutoAudioProcessor::createEditor() {
    return new AutoAiutoAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new AutoAiutoAudioProcessor();
}
