#pragma once
#include <JuceHeader.h>
#include <array>
#include <cstdint>
#include "ActivityDetector.h"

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
private:
    std::array<float,8> envelope{}, gainDb{}, smoothedGainDb{};
    std::array<int,8> sentCc{};
    std::array<bool,8> dominantFlags{};
    std::array<ActivityDetector,8> detectors;
    int64_t arrayIdleSamples = 0;
    std::array<int64_t,8> holdRemainingSamples{};
    std::array<bool,8> holdActive{}, yielding{};
    int dominantChannel = -1;
    double sampleRate = 44100.0;
    int bridgeSocket = -1;
    int samplesUntilNextSend = 0;
    bool wasEnabled = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoAiutoAudioProcessor)
};
