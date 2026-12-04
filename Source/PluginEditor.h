#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class AutoAiutoLevelMeter : public juce::Component {
public:
 void setLevel(float v){level=juce::jlimit(0.0f,1.0f,v);repaint();}
 void paint(juce::Graphics&) override;
private: float level=0.0f;
};
class AutoAiutoAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
 explicit AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor&);
 ~AutoAiutoAudioProcessorEditor() override;
 void paint(juce::Graphics&) override;
 void resized() override;
private:
 void timerCallback() override;
 AutoAiutoAudioProcessor& processor;
 juce::LookAndFeel_V4 look;
 std::array<juce::Slider,6> knobs;
 std::array<juce::Label,6> labels;
 std::array<AutoAiutoLevelMeter,8> meters;
 std::array<juce::Label,8> channelLabels;
 juce::ToggleButton automation;
 JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoAiutoAudioProcessorEditor)
};
