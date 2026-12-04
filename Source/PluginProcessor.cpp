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
    p.push_back(std::make_unique<juce::AudioParameterFloat>("selectivity", "Selectivity", juce::NormalisableRange<float>(-30.0f,40.0f,0.1f),1.0f,"dB"));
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
    arrayIdleSamples=0;
    envelope.fill(0);
    gainDb.fill(0);
    smoothedGainDb.fill(0);
    sentCc.fill(100);
    dominantFlags.fill(false);
    holdRemainingSamples.fill(0);
    holdActive.fill(false);
    yielding.fill(false);
    samplesUntilNextSend=0;
    wasEnabled=false;
    dominantChannel=-1;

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

    const float attackMs=parameters.getRawParameterValue("gainAttack")->load();
    const float holdMs=parameters.getRawParameterValue("hold")->load();
    const float decayMs=parameters.getRawParameterValue("decay")->load();
    const float releaseMs=parameters.getRawParameterValue("gainRelease")->load();
    const float maxAtt=parameters.getRawParameterValue("maxatt")->load();
    const float selectivityDb=parameters.getRawParameterValue("selectivity")->load();
    const float trim=juce::Decibels::decibelsToGain(parameters.getRawParameterValue("trim")->load());
    const bool enabled=parameters.getRawParameterValue("enabled")->load()>0.5f;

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
    bool anyActive=false;

    // Analyse each pre-fader input independently. Audio samples are never modified.
    for(int c=0;c<8;++c) {
        const size_t channel=(size_t)c;
        const float* x=audio.getReadPointer(c);
        float sumSquares=0.0f;
        for(int i=0;i<n;++i) {
            const float v=x[i]*trim;
            sumSquares+=v*v;
        }

        // Smoothed level plus an adaptive per-channel noise floor. A microphone
        // only takes part in dominance decisions while its gate is open, meaning
        // it is clearly above its own background noise. Background noise on a
        // quiet microphone therefore never counts as someone talking.
        detectors[channel].process(std::sqrt(sumSquares/(float)n),n);
        envelope[channel]=detectors[channel].level();

        const auto weightId = "weight" + juce::String(c + 1);
        const auto muteId = "mute" + juce::String(c + 1);
        const float weight = parameters.getRawParameterValue(weightId)->load() * 0.01f;
        const bool muted = parameters.getRawParameterValue(muteId)->load() > 0.5f;
        weightedActivity[channel] = muted ? 0.0f : envelope[channel] * weight;
        active[channel] = detectors[channel].isActive() && weightedActivity[channel] > tinyLevel;
        anyActive = anyActive || active[channel];
    }

    // Selectivity is bipolar.
    //   Above 0 dB: the co-dominant window. Mics within that many dB of the
    //               leader are held open together (see the cohort below).
    //   Below 0 dB: exclusivity. The cohort is the leader alone and the
    //               takeover margin below grows by the amount below zero, so a
    //               quieter mic cannot take dominance from a talker whose
    //               smoothed level has momentarily dipped in a word gap.
    const float cohortWindowDb = std::max(selectivityDb, 0.0f);
    const float exclusivityDb = std::max(-selectivityDb, 0.0f);

    // Dominance follows the smoothed level of microphones whose gate is open,
    // with per-mic Weight applied. Retain the incumbent until a challenger
    // exceeds it by 1.5 dB plus the exclusivity amount.
    const float takeoverMarginDb = 1.5f + exclusivityDb;
    constexpr double arrayIdleDelaySeconds = 1.5;
    int strongestChannel = -1;
    float strongestLevel = 0.0f;
    for (int c = 0; c < 8; ++c)
        if (active[(size_t)c] && weightedActivity[(size_t)c] > strongestLevel) {
            strongestLevel = weightedActivity[(size_t)c];
            strongestChannel = c;
        }

    if (anyActive) {
        arrayIdleSamples = 0;
        const bool incumbentValid = dominantChannel >= 0 && dominantChannel < 8 &&
            active[(size_t)dominantChannel];
        if (!incumbentValid)
            dominantChannel = strongestChannel;
        else if (strongestChannel != dominantChannel) {
            const float incumbentDb = juce::Decibels::gainToDecibels(weightedActivity[(size_t)dominantChannel]);
            const float challengerDb = juce::Decibels::gainToDecibels(strongestLevel);
            if (challengerDb > incumbentDb + takeoverMarginDb)
                dominantChannel = strongestChannel;
        }
    } else {
        // No microphone is clearly active. Hold the last dominant microphone
        // through breaths and short pauses. Only once the whole array has been
        // idle for a while is dominance cleared, which lets Release return the
        // faders to their resting attenuation.
        arrayIdleSamples += n;
        const bool leaderExcluded = dominantChannel >= 0 && dominantChannel < 8 &&
            weightedActivity[(size_t)dominantChannel] <= tinyLevel;   // muted or Weight at 0%
        if (leaderExcluded ||
            arrayIdleSamples >= (int64_t)std::llround(sampleRate * arrayIdleDelaySeconds))
            dominantChannel = -1;
    }

    // Selectivity defines which microphones qualify as co-dominant by
    // comparison with the strongest microphone. Qualification is binary:
    // every qualifying microphone is held at 0 dB; every other microphone
    // targets Max Attenuation. There is deliberately no proportional gain
    // sharing, so adding another co-dominant mic never pulls this mic down.
    std::array<bool,8> isDominant{};
    if (dominantChannel >= 0) {
        const float leaderLevel = weightedActivity[(size_t)dominantChannel];
        const float cohortFloor = leaderLevel * juce::Decibels::decibelsToGain(-cohortWindowDb);
        for (int c = 0; c < 8; ++c) {
            const float level = weightedActivity[(size_t)c];
            if (active[(size_t)c] && level >= cohortFloor)
                isDominant[(size_t)c] = true;
        }
        // The leader always stays in the cohort, including while it is being
        // held through a pause.
        isDominant[(size_t)dominantChannel] = true;
    }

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
std::array<int,8> AutoAiutoAudioProcessor::getSentCc() const { return sentCc; }
std::array<bool,8> AutoAiutoAudioProcessor::getDominantFlags() const { return dominantFlags; }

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
