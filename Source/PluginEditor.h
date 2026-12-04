#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class AutoAiutoLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AutoAiutoLookAndFeel();
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                              bool, bool) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool, bool) override;
};

class AutoAiutoLevelMeter : public juce::Component {
public:
    void setLevel(float newLevel) { level = juce::jlimit(0.0f, 1.0f, newLevel); repaint(); }
    void paint(juce::Graphics&) override;
private:
    float level = 0.0f;
};

class AutoAiutoAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor&);
    ~AutoAiutoAudioProcessorEditor() override = default;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    AutoAiutoAudioProcessor& processor;
    AutoAiutoLookAndFeel vintageLook;
    std::array<juce::Slider,6> controls;
    std::array<juce::Label,6> controlLabels;
    juce::ToggleButton output;
    juce::TextButton resetWeights;
    std::array<juce::Label,8> names;
    std::array<AutoAiutoLevelMeter,8> meters;
    std::array<juce::Slider,8> weights;
    std::array<juce::Label,8> weightValues;
    std::array<juce::Label,8> gainReadouts;
    std::array<juce::TextButton,8> muteButtons;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoAiutoAudioProcessorEditor)
};
