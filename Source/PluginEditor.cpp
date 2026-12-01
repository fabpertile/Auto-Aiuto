#include "PluginEditor.h"

AutoAiutoAudioProcessorEditor::AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    juce::Slider* sliders[] = { &attack, &release, &floor, &maxAtt };
    const juce::String ids[] = { "attack", "release", "floor", "maxatt" };

    for (int i = 0; i < 4; ++i)
    {
        addAndMakeVisible(*sliders[i]);
        sliders[i]->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        sliders[i]->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 20);
        sliders[i]->setRange(i == 0 ? 1 : i == 1 ? 50 : i == 2 ? -80 : 6,
                             i == 0 ? 100 : i == 1 ? 2000 : i == 2 ? -20 : 40);
        sliders[i]->setValue(i == 0 ? 10 : i == 1 ? 350 : i == 2 ? -55 : 20);
        sliders[i]->onValueChange = [this, sliders, i, ids]
        {
            if (auto* parameter = processor.parameters.getParameter(ids[i]))
                parameter->setValueNotifyingHost(parameter->convertTo0to1((float)sliders[i]->getValue()));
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

    // Set the size only after every child component exists.
    // setSize() calls resized(), which positions the meter components.
    setSize(760, 430);
    startTimerHz(15);
}

void AutoAiutoAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff171a1e));
    g.setColour(juce::Colour(0xfff0f2f4));
    g.setFont(juce::Font(27.0f, juce::Font::bold));
    g.drawText("AUTO AIUTO", 24, 16, 300, 38, juce::Justification::left);
    g.setFont(12);
    g.setColour(juce::Colour(0xff9da7b1));
    g.drawText("8-CHANNEL AUTOMATION GENERATOR  /  FABIO PERTILE", 26, 52, 500, 20, juce::Justification::left);
    g.drawText("INPUT ANALYSIS ONLY  •  NO AUDIO OUTPUT", 26, 390, 450, 20, juce::Justification::left);
}

void AutoAiutoAudioProcessorEditor::resized()
{
    attack.setBounds(28, 90, 130, 120);
    release.setBounds(175, 90, 130, 120);
    floor.setBounds(322, 90, 130, 120);
    maxAtt.setBounds(469, 90, 130, 120);
    output.setBounds(28, 225, 240, 30);

    for (int i = 0; i < 8; ++i)
    {
        const int x = 25 + i * 91;
        names[(size_t)i].setBounds(x, 285, 82, 22);
        if (meters[(size_t)i] != nullptr)
            meters[(size_t)i]->setBounds(x, 312, 82, 24);
    }
}

void AutoAiutoAudioProcessorEditor::timerCallback()
{
    const auto activity = processor.getActivity();
    for (int i = 0; i < 8; ++i)
        meterValues[(size_t)i] = juce::jlimit(0.0, 1.0, (double)activity[(size_t)i]);
    repaint();
}
