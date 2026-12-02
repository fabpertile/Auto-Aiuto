#include "PluginEditor.h"

void AutoAiutoLevelMeter::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff0b0e11));
    g.fillRoundedRectangle(bounds, 4.0f);

    auto inner = bounds.reduced(4.0f, 5.0f);
    const float db = level > 0.000001f ? juce::Decibels::gainToDecibels(level) : -60.0f;
    const float proportion = juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    const float filledHeight = inner.getHeight() * proportion;
    // Segmented meter with a conventional green / amber / red level progression.
    const int segments = 30;
    const float gap = 2.0f;
    const float segmentHeight = (inner.getHeight() - gap * (segments - 1)) / segments;
    for (int i = 0; i < segments; ++i)
    {
        const float y = inner.getBottom() - (i + 1) * segmentHeight - i * gap;
        const float segmentCentre = (inner.getBottom() - (y + segmentHeight * 0.5f));
        if (segmentCentre > filledHeight)
            continue;

        const float segmentDb = -60.0f + (segmentCentre / inner.getHeight()) * 60.0f;
        juce::Colour colour = segmentDb > -6.0f ? juce::Colour(0xffe05252)
                              : segmentDb > -18.0f ? juce::Colour(0xffe3b34b)
                              : juce::Colour(0xff58b978);
        g.setColour(colour);
        g.fillRoundedRectangle(inner.getX(), y, inner.getWidth(), segmentHeight, 1.5f);
    }

    g.setColour(juce::Colour(0xff59636d));
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
}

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
    const double mins[] = { 1, 1, 1, 1, -80, 6 };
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

    addAndMakeVisible(resetWeights);
    resetWeights.setButtonText("RESET ALL WEIGHTS");
    resetWeights.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff39434d));
    resetWeights.setColour(juce::TextButton::textColourOffId, juce::Colour(0xfff0c477));
    resetWeights.onClick = [this]
    {
        for (int i = 0; i < 8; ++i)
        {
            const auto id = "weight" + juce::String(i + 1);
            if (auto* parameter = processor.parameters.getParameter(id))
                parameter->setValueNotifyingHost(parameter->convertTo0to1(100.0f));
            weights[(size_t)i].setValue(100.0, juce::dontSendNotification);
            weightValues[(size_t)i].setText("100%", juce::dontSendNotification);
        }
    };

    for (int i = 0; i < 8; ++i)
    {
        names[(size_t)i].setText("MIC " + juce::String(i + 1), juce::dontSendNotification);
        names[(size_t)i].setJustificationType(juce::Justification::centred);
        names[(size_t)i].setFont(juce::Font(11.0f, juce::Font::bold));
        addAndMakeVisible(names[(size_t)i]);

        addAndMakeVisible(meters[(size_t)i]);

        auto& weight = weights[(size_t)i];
        addAndMakeVisible(weight);
        weight.setSliderStyle(juce::Slider::LinearVertical);
        weight.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        weight.setRange(0.0, 200.0, 1.0);
        const auto weightId = "weight" + juce::String(i + 1);
        const float savedWeight = processor.parameters.getRawParameterValue(weightId)->load();
        weight.setValue(savedWeight, juce::dontSendNotification);
        weight.setColour(juce::Slider::trackColourId, juce::Colour(0xffc28b45));
        weight.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff0c477));
        weight.onValueChange = [this, i]
        {
            const auto id = "weight" + juce::String(i + 1);
            if (auto* parameter = processor.parameters.getParameter(id))
                parameter->setValueNotifyingHost(
                    parameter->convertTo0to1((float)weights[(size_t)i].getValue()));
            weightValues[(size_t)i].setText(
                juce::String((int)std::round(weights[(size_t)i].getValue())) + "%",
                juce::dontSendNotification);
        };

        weightValues[(size_t)i].setText(
            juce::String((int)std::round(savedWeight)) + "%", juce::dontSendNotification);
        weightValues[(size_t)i].setJustificationType(juce::Justification::centred);
        weightValues[(size_t)i].setFont(juce::Font(10.0f));
        weightValues[(size_t)i].setColour(juce::Label::textColourId, juce::Colour(0xffe0b66f));
        addAndMakeVisible(weightValues[(size_t)i]);

        auto& mute = muteButtons[(size_t)i];
        mute.setButtonText("MUTE");
        mute.setClickingTogglesState(true);
        const auto muteId = "mute" + juce::String(i + 1);
        const bool savedMute = processor.parameters.getRawParameterValue(muteId)->load() > 0.5f;
        mute.setToggleState(savedMute, juce::dontSendNotification);
        mute.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff303840));
        mute.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffa83d43));
        mute.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffd8dee4));
        mute.setColour(juce::TextButton::textColourOnId, juce::Colour(0xffffffff));
        mute.onClick = [this, i]
        {
            const auto id = "mute" + juce::String(i + 1);
            if (auto* parameter = processor.parameters.getParameter(id))
                parameter->setValueNotifyingHost(
                    muteButtons[(size_t)i].getToggleState() ? 1.0f : 0.0f);
        };
        addAndMakeVisible(mute);
    }

    setSize(960, 540);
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
    g.drawText("MIC WEIGHT: 100% = NEUTRAL  •  200% = DOUBLE PRIORITY  •  0% = EXCLUDED",
               26, 512, 700, 18, juce::Justification::left);
}

void AutoAiutoAudioProcessorEditor::resized()
{
    for (int i = 0; i < 6; ++i)
    {
        const int x = 18 + i * 155;
        controlLabels[(size_t)i].setBounds(x, 76, 144, 20);
        controls[(size_t)i].setBounds(x + 3, 96, 138, 135);
    }

    output.setBounds(26, 245, 240, 30);
    resetWeights.setBounds(280, 245, 180, 30);

    // Eight matching meter / weight pairs. The weight fader is immediately
    // to the right of its microphone's live vertical level meter.
    for (int i = 0; i < 8; ++i)
    {
        const int x = 25 + i * 116;
        names[(size_t)i].setBounds(x, 278, 100, 20);
        meters[(size_t)i].setBounds(x + 8, 302, 34, 150);
        weights[(size_t)i].setBounds(x + 48, 302, 34, 150);
        weightValues[(size_t)i].setBounds(x + 42, 451, 46, 18);
        muteButtons[(size_t)i].setBounds(x + 3, 474, 88, 26);
    }
}

void AutoAiutoAudioProcessorEditor::timerCallback()
{
    const auto activity = processor.getActivity();
    for (int i = 0; i < 8; ++i)
        meters[(size_t)i].setLevel(activity[(size_t)i]);
}
