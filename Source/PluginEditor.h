#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
class AutoAiutoAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer {
public: explicit AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor&); ~AutoAiutoAudioProcessorEditor() override = default; void paint(juce::Graphics&) override; void resized() override;
private: void timerCallback() override; AutoAiutoAudioProcessor& processor; juce::Slider attack,release,floor,maxAtt; juce::ToggleButton output; std::array<juce::Label,8> names; std::array<double,8> meterValues{}; std::array<std::unique_ptr<juce::ProgressBar>,8> meters; JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoAiutoAudioProcessorEditor)
};
