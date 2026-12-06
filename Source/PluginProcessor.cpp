#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

static juce::AudioProcessorValueTreeState::ParameterLayout makeParams() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    // Four-stage fader ballistics. Existing Attack/Release IDs are retained
    // so previously saved settings remain associated with those controls.
    p.push_back(std::make_unique<juce::AudioParameterFloat>("gainAttack", "Attack", juce::NormalisableRange<float>(1.0f,1000.0f,1.0f),80.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("hold", "Hold", juce::NormalisableRange<float>(0.0f,2000.0f,1.0f),150.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("decay", "Decay", juce::NormalisableRange<float>(1.0f,3000.0f,1.0f),350.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("gainRelease", "Release", juce::NormalisableRange<float>(1.0f,5000.0f,1.0f),800.0f,"ms"));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("maxatt", "Max attenuation", juce::NormalisableRange<float>(6.0f,80.0f,0.5f),80.0f,"dB"));
    // Absolute threshold: a mic whose (weighted) detector level is below this never holds
    // dominance, however it compares with the others. Set it just above the background noise.
    p.push_back(std::make_unique<juce::AudioParameterFloat>("threshold", "Threshold", juce::NormalisableRange<float>(-96.0f,0.0f,0.5f),-45.0f,"dBFS"));
    // Below this detector level the dominant cohort is limited to a single mic.
    // The bottom of the range (-60) switches the limit off.
    p.push_back(std::make_unique<juce::AudioParameterFloat>("singleBelow", "Single mic below", juce::NormalisableRange<float>(-60.0f,-6.0f,0.5f),-24.0f,"dBFS"));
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
    p.push_back(std::make_unique<juce::AudioParameterBool>("enabled", "Transmit automation to host", false));
    return {p.begin(),p.end()};
}

// Inverse calibration of this Nuendo 15 fader's MIDI CC response.
// Each pair is {fader level in dB, MIDI CC value}. The -60 dB endpoint
// deliberately maps to CC 0 (Nuendo's hard-silence position); the measured
// finite points are interpolated between without assuming a linear fader law.
static int nuendoCcForAttenuation(float attenuationDb)
{
    struct Point { float db; int cc; };
    static constexpr Point curve[] = {
        {-70.0f, 0},
        {-49.3f, 6},
        {-32.3f, 16},
        {-21.9f, 29},
        {-16.3f, 40},
        {-10.5f, 56},
        {-4.97f, 76},
        {0.0f, 100}
    };

    const float db = juce::jlimit(-70.0f, 0.0f, attenuationDb);
    for (size_t i = 1; i < std::size(curve); ++i)
    {
        if (db <= curve[i].db)
        {
            const auto& lower = curve[i - 1];
            const auto& upper = curve[i];
            const float proportion = (db - lower.db) / (upper.db - lower.db);
            return juce::jlimit(0, 100,
                (int)std::lround(lower.cc + proportion * (upper.cc - lower.cc)));
        }
    }
    return 100;
}

AutoAiutoAudioProcessor::AutoAiutoAudioProcessor()
: AudioProcessor(BusesProperties()
    .withInput("Microphones 1-8", juce::AudioChannelSet::discreteChannels(8), true)
    .withOutput("Audio Pass-through 1-8", juce::AudioChannelSet::discreteChannels(8), true)),
  parameters(*this,nullptr,"AUTOAIUTO",makeParams())
{
    const auto handle = [this](const juce::String& id) { return parameters.getRawParameterValue(id); };
    params.attack = handle("gainAttack");
    params.hold = handle("hold");
    params.decay = handle("decay");
    params.release = handle("gainRelease");
    params.maxAtt = handle("maxatt");
    params.threshold = handle("threshold");
    params.singleBelow = handle("singleBelow");
    params.trim = handle("trim");
    params.enabled = handle("enabled");
    for (int c = 0; c < 8; ++c)
    {
        params.weight[(size_t) c] = handle("weight" + juce::String(c + 1));
        params.mute[(size_t) c] = handle("mute" + juce::String(c + 1));
    }
}

bool AutoAiutoAudioProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.getMainInputChannelSet().size()==8 &&
           l.getMainOutputChannelSet().size()==8;
}

void AutoAiutoAudioProcessor::prepareToPlay(double sr,int) {
    sampleRate=sr;
    // The detectors keep their learned noise floors across repeated prepareToPlay
    // calls; they only reset when the sample rate changes.
    for(auto& detector:detectors)
        detector.prepare(sr);
    for(auto& filter:speechFilters)
        filter.prepare(sr);
    arbiter.prepare(sr);
    voteScores.fill(0);
    envelope.fill(0);
    gainDb.fill(0);
    smoothedGainDb.fill(0);
    sentCc.fill(100);
    dominantFlags.fill(false);
    holdRemainingSamples.fill(0);
    holdActive.fill(false);
    yielding.fill(false);
    samplesUntilNextSend=0;
    samplesUntilHeartbeat=0;
    hasSentOnce=false;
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

    const float attackMs=params.attack->load();
    const float holdMs=params.hold->load();
    const float decayMs=params.decay->load();
    const float releaseMs=params.release->load();
    const float maxAtt=params.maxAtt->load();
    const float thresholdLinear=juce::Decibels::decibelsToGain(params.threshold->load());
    const float singleBelowDbfs=params.singleBelow->load();
    const float trim=juce::Decibels::decibelsToGain(params.trim->load());
    const bool enabled=params.enabled->load()>0.5f;

    const auto coefficientForMs = [this](float ms)
    {
        return std::exp(-1.0f/(float(sampleRate)*ms*0.001f));
    };
    const float attackCoeff=coefficientForMs(attackMs);
    const float decayCoeff=coefficientForMs(decayMs);
    const float releaseCoeff=coefficientForMs(releaseMs);

    constexpr float tinyLevel = 1.0e-8f;
    std::array<float,8> weightedActivity{};
    std::array<bool,8> active{};

    // Analyse each pre-fader input independently. Audio samples are never modified.
    for(int c=0;c<8;++c) {
        const size_t channel=(size_t)c;
        const float* x=audio.getReadPointer(c);
        // The detector listens to a speech-band copy (HPF + 1-5 kHz emphasis); the
        // audio itself is never touched.
        float sumSquares=0.0f;
        for(int i=0;i<n;++i) {
            const float v=speechFilters[channel].process(x[i]*trim);
            sumSquares+=v*v;
        }

        // Smoothed level plus an adaptive per-channel noise floor. A microphone
        // only takes part in dominance decisions while its gate is open, meaning
        // it is clearly above its own background noise. Background noise on a
        // quiet microphone therefore never counts as someone talking.
        detectors[channel].process(std::sqrt(sumSquares/(float)n),n);
        envelope[channel]=detectors[channel].level();

        const float weight = params.weight[channel]->load() * 0.01f;
        const bool muted = params.mute[channel]->load() > 0.5f;
        weightedActivity[channel] = muted ? 0.0f : envelope[channel] * weight;
        active[channel] = detectors[channel].isActive() && weightedActivity[channel] > tinyLevel &&
                         weightedActivity[channel] >= thresholdLinear;
    }

    // Voting dominance: leaky-integrated votes pick the leader (no single-block flips).
    // Only mics above Threshold take part, others must be as loud as the previous leader
    // was, and at most three mics are ever dominant.
    DominanceArbiter::Settings settings;
    settings.singleMicBelowDbfs=singleBelowDbfs;
    std::array<bool,8> isDominant{};
    arbiter.process(weightedActivity,active,n,settings,isDominant);
    dominantChannel=arbiter.leader();
    voteScores=arbiter.voteScores();

    unsigned char bridgePacket[12] = {
        0x41, 0x41, 0x49, static_cast<unsigned char>(enabled ? '1' : '0'),
        0,0,0,0,0,0,0,0
    };

    // Binary gain rule: every dominant/co-dominant mic targets exactly 0 dB.
    // Every non-dominant mic targets the selected maximum attenuation.
    // The fader's Attack/Hold/Decay settings shape transitions between states;
    // they do not alter the steady-state target.
    std::array<float,8> targetDbByChannel{};
    std::array<bool,8> opening{};
    for (int c = 0; c < 8; ++c) {
        const float targetDb = isDominant[(size_t)c] ? 0.0f : -maxAtt;
        targetDbByChannel[(size_t)c] = targetDb;
        opening[(size_t)c] = targetDb > smoothedGainDb[(size_t)c] + 0.01f;
    }

    // On the first enabled block, synchronise conservatively. Never open a
    // fader merely because automation has just been enabled.
    const bool justEnabled=enabled && !wasEnabled;
    for(int c=0;c<8;++c) {
        const size_t channel=(size_t)c;
        const float targetDb=targetDbByChannel[channel];
        const float currentDb=smoothedGainDb[channel];
        bool anotherFaderOpening=false;
        for (int other=0;other<8;++other)
            if (other!=c && opening[(size_t)other])
                anotherFaderOpening=true;

        if (justEnabled)
        {
            smoothedGainDb[channel]=std::min(currentDb,targetDb);
            holdRemainingSamples[channel]=0;
            holdActive[channel]=false;
            yielding[channel]=false;
        }
        else if (targetDb>=currentDb)
        {
            // This microphone is opening. It is not yielding to another mic.
            holdRemainingSamples[channel]=0;
            holdActive[channel]=false;
            yielding[channel]=false;
            smoothedGainDb[channel]=targetDb+(currentDb-targetDb)*std::pow(attackCoeff,(float)n);
        }
        else
        {
            // A microphone outside the dominant cohort must yield whenever
            // an active dominant cohort exists. Do not wait for a dominant
            // fader to visibly open: the leader may already be at 0 dB.
            // Dominant-cohort members still retain their gain through breaths
            // unless another channel is actually opening.
            if (dominantChannel >= 0 && !isDominant[channel])
                yielding[channel]=true;
            else if (anotherFaderOpening)
                yielding[channel]=true;

            if (dominantChannel<0)
            {
                // When the entire array has been inactive for a while, Release returns all faders
                // to their resting attenuation. A breath on one mic is not this.
                holdRemainingSamples[channel]=0;
                holdActive[channel]=false;
                yielding[channel]=false;
                smoothedGainDb[channel]=targetDb+(currentDb-targetDb)*std::pow(releaseCoeff,(float)n);
            }
            else if (yielding[channel])
            {
                if (!holdActive[channel])
                {
                    holdRemainingSamples[channel]=static_cast<int64_t>(std::llround(sampleRate*holdMs*0.001));
                    holdActive[channel]=true;
                }
                if (holdRemainingSamples[channel]>0)
                    holdRemainingSamples[channel]=std::max<int64_t>(0,holdRemainingSamples[channel]-n);
                else
                    smoothedGainDb[channel]=targetDb+(currentDb-targetDb)*std::pow(decayCoeff,(float)n);
            }
            else
            {
                // No other microphone has taken over: preserve this fader,
                // including through short pauses and breaths.
                holdRemainingSamples[channel]=0;
                holdActive[channel]=false;
            }
        }
        gainDb[channel]=smoothedGainDb[channel];

        // Convert target attenuation through the measured Nuendo fader curve.
        // CC 100 is 0 dB; CC 0 is the hard-silence endpoint.
        const int value=nuendoCcForAttenuation(gainDb[channel]);
        bridgePacket[4+c]=static_cast<unsigned char>(value);
        sentCc[channel]=value;
        dominantFlags[channel]=isDominant[channel];
    }

    // Control stream: at most 30 packets/s, and only when a fader value has changed, plus a
    // 2 Hz heartbeat so the bridge resynchronises if it starts (or IAC appears) later.
    // A disable packet is sent once when automation is switched off so the bridge resets
    // its change filter.
    if(bridgeSocket>=0) {
        bool changed = !hasSentOnce;
        for(int c=0;c<8;++c)
            if(bridgePacket[4+c]!=lastSentCc[(size_t)c])
                changed=true;
        const bool shouldSend = enabled ? ((changed && samplesUntilNextSend<=0) || samplesUntilHeartbeat<=0)
                                        : wasEnabled;
        if(shouldSend) {
            sockaddr_in destination{};
            destination.sin_family=AF_INET;
            destination.sin_port=htons(49321);
            destination.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
            ::sendto(bridgeSocket,bridgePacket,sizeof(bridgePacket),0,
                     reinterpret_cast<sockaddr*>(&destination),sizeof(destination));
            for(int c=0;c<8;++c)
                lastSentCc[(size_t)c]=bridgePacket[4+c];
            hasSentOnce=enabled;
            samplesUntilNextSend=std::max(1,(int)std::round(sampleRate/30.0));
            samplesUntilHeartbeat=std::max(1,(int)std::round(sampleRate/2.0));
        }
    }

    samplesUntilNextSend-=n;
    samplesUntilHeartbeat-=n;
    wasEnabled=enabled;

    // Intentionally no audio writes: the eight-channel signal passes through unchanged.
}

std::array<float,8> AutoAiutoAudioProcessor::getActivity() const { return envelope; }
std::array<float,8> AutoAiutoAudioProcessor::getGainDb() const { return gainDb; }
std::array<int,8> AutoAiutoAudioProcessor::getSentCc() const { return sentCc; }
std::array<bool,8> AutoAiutoAudioProcessor::getDominantFlags() const { return dominantFlags; }
std::array<float,8> AutoAiutoAudioProcessor::getVoteScores() const { return voteScores; }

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
