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
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
};

class AutoAiutoLevelMeter : public juce::Component {
public:
    // Linear detector level in; shown as a -60..0 dBFS LED ladder with peak hold.
    void setLevel(float linear);
    // Threshold and single-mic levels in dBFS, drawn as markers beside the ladder (hidden below -60).
    void setMarkers(float thresholdDb, float singleDb)
    {
        if (thresholdDb == thresholdMarkerDb && singleDb == singleMarkerDb) return;
        thresholdMarkerDb = thresholdDb; singleMarkerDb = singleDb; repaint();
    }
    void paint(juce::Graphics&) override;
private:
    float levelDb = -60.0f, peakDb = -60.0f, thresholdMarkerDb = -100.0f, singleMarkerDb = -100.0f;
    int peakHoldTicks = 0;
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
    std::array<juce::Slider,7> controls;
    std::array<juce::Label,7> controlLabels;
    juce::ToggleButton output;
    juce::TextButton resetWeights, resetMutes;
    std::array<juce::Label,8> names;
    std::array<AutoAiutoLevelMeter,8> meters;
    std::array<juce::Slider,8> weights;
    std::array<juce::Label,8> weightValues;
    std::array<juce::Label,8> levelReadouts;
    std::array<juce::TextButton,8> muteButtons;
    juce::Image panelTexture;
    float panelTextureScale = 0.0f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoAiutoAudioProcessorEditor)
};
