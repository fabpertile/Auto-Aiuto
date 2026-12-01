#include "PluginEditor.h"

AutoAiutoAudioProcessorEditor::AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    const juce::String ids[] = {
        "attack", "release", "gainAttack", "gainRelease", "floor", "maxatt"
    };
    const juce::String labels[] = {
        "DETECTOR ATTACK", "DETECTOR RELEASE", "FADER ATTACK",
        "FADER RELEASE", "ACTIVITY THRESHOLD", "MAX ATTENUATION"
    };
    const double mins[] = { 1, 50, 10, 50, -80, 6 };
    const double maxs[] = { 100, 2000, 500, 3000, -20, 40 };
    const double defaults[] = { 10, 350, 80, 600, -55, 20 };

    for (int i = 0; i < 6; ++i)
    {
        auto& label = controlLabels[(size_t)i];
        label.setText(labels[i], juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setFont(juce::Font(10.5f, juce::Font::bold));
        label.setColour(juce::Label::textColourId, juce::Colour(0xffc3cbd2));
        addAndMakeVisible(label);

        auto& slider = controls[(size_t)i];
        addAndMakeVisible(slider);
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 76, 19);
        slider.setRange(mins[i], maxs[i]);
        slider.setValue(defaults[i]);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(i == 4 ? " dBFS" : i == 5 ? " dB" : " ms");
        slider.onValueChange = [this, i, ids]
        {
            if (auto* parameter = processor.parameters.getParameter(ids[i]))
                parameter->setValueNotifyingHost(
                    parameter->convertTo0to1((float)controls[(size_t)i].getValue()));
        };
    }

    addAndMakeVisible(output);
    output.setButtonText("SEND AUTOMATION MIDI");
    output.setToggleState(false, juce::dontSendNotification);
    output.onClick = [this]
    {
        if (auto* parameter = processor.parameters.getParameter("enabled"))
            parameter->setValueNotifyingHost(output.getToggleState() ? 1.0f : 0.0f);
    };

    for (int i = 0; i < 8; ++i)
    {
        names[(size_t)i].setText("MIC " + juce::String(i + 1), juce::dontSendNotification);
        names[(size_t)i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(names[(size_t)i]);

        meters[(size_t)i] = std::make_unique<juce::ProgressBar>(meterValues[(size_t)i]);
        addAndMakeVisible(*meters[(size_t)i]);
    }

    setSize(900, 470);
    startTimerHz(15);
}

void AutoAiutoAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff171a1e));
    g.setColour(juce::Colour(0xfff0f2f4));
    g.setFont(juce::Font(27.0f, juce::Font::bold));
    g.drawText("AUTO AIUTO", 24, 14, 300, 38, juce::Justification::left);
    g.setFont(12);
    g.setColour(juce::Colour(0xff9da7b1));
    g.drawText("8-CHANNEL AUTOMATION GENERATOR  /  FABIO PERTILE", 26, 49, 500, 20, juce::Justification::left);
    g.drawText("INPUT ANALYSIS ONLY  •  NO AUDIO PROCESSING", 26, 445, 450, 18, juce::Justification::left);
}

void AutoAiutoAudioProcessorEditor::resized()
{
    for (int i = 0; i < 6; ++i)
    {
        const int x = 18 + i * 147;
        controlLabels[(size_t)i].setBounds(x, 76, 136, 20);
        controls[(size_t)i].setBounds(x + 3, 96, 130, 135);
    }

    output.setBounds(26, 245, 240, 30);

    for (int i = 0; i < 8; ++i)
    {
        const int x = 22 + i * 109;
        names[(size_t)i].setBounds(x, 326, 98, 22);
        if (meters[(size_t)i] != nullptr)
            meters[(size_t)i]->setBounds(x + 3, 350, 92, 25);
    }
}

void AutoAiutoAudioProcessorEditor::timerCallback()
{
    const auto activity = processor.getActivity();
    for (int i = 0; i < 8; ++i)
        meterValues[(size_t)i] = juce::jlimit(0.0, 1.0, (double)activity[(size_t)i]);
    repaint();
}
