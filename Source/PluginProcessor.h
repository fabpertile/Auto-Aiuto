#pragma once
#include <JuceHeader.h>
#include <array>
#include <cstdint>
#include "ActivityDetector.h"
#include "DominanceArbiter.h"
#include "SpeechBandFilter.h"

class AutoAiutoAudioProcessor : public juce::AudioProcessor {
public:
    AutoAiutoAudioProcessor();
    ~AutoAiutoAudioProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "AUTO AIUTO"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::AudioProcessorValueTreeState parameters;
    std::array<float,8> getActivity() const;
    std::array<float,8> getGainDb() const;
    // Diagnostics: the CC value last computed for each mic and whether the
    // mic is currently in the dominant/co-dominant cohort.
    std::array<int,8> getSentCc() const;
    std::array<bool,8> getDominantFlags() const;
    // Leaky-integrated vote score (0..1) per mic: how consistently it has been the loudest.
    std::array<float,8> getVoteScores() const;
private:
    std::array<float,8> envelope{}, gainDb{}, smoothedGainDb{};
    std::array<int,8> sentCc{};
    std::array<bool,8> dominantFlags{};
    std::array<ActivityDetector,8> detectors;
    std::array<SpeechBandFilter,8> speechFilters;
    DominanceArbiter arbiter;
    std::array<float,8> voteScores{};
    std::array<int64_t,8> holdRemainingSamples{};
    std::array<bool,8> holdActive{}, yielding{};
    int dominantChannel = -1;
    double sampleRate = 44100.0;
    int bridgeSocket = -1;
    int samplesUntilNextSend = 0;
    bool wasEnabled = false;

    // Parameter handles resolved once at construction. Looking parameters up by name in
    // processBlock built strings (heap allocation) and hashed them every block.
    struct ParamHandles
    {
        std::atomic<float> *attack = nullptr, *hold = nullptr, *decay = nullptr, *release = nullptr,
                           *maxAtt = nullptr, *threshold = nullptr, *singleBelow = nullptr,
                           *trim = nullptr, *enabled = nullptr;
        std::array<std::atomic<float>*, 8> weight{}, mute{};
    } params;

    // Control stream: send on change (<= 30/s) plus a slow heartbeat so a bridge that starts
    // later, or an IAC port that appears later, resynchronises within half a second.
    std::array<unsigned char,8> lastSentCc{};
    bool hasSentOnce = false;
    int samplesUntilHeartbeat = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoAiutoAudioProcessor)
};
