#include "PluginEditor.h"

namespace
{
const juce::Colour panel(0xff555b3b);
const juce::Colour panelDark(0xff343a29);
const juce::Colour cream(0xffead9ae);
const juce::Colour mutedCream(0xffc7b990);
const juce::Colour brass(0xffb68b4d);
const juce::Colour amber(0xffffad35);
}

AutoAiutoLookAndFeel::AutoAiutoLookAndFeel()
{
    setColour(juce::Slider::textBoxTextColourId, cream);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff292a22));
    setColour(juce::Slider::textBoxOutlineColourId, brass.withAlpha(0.8f));
    setColour(juce::Label::textColourId, cream);
    setColour(juce::TextButton::textColourOffId, cream);
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xff201d15));
}

void AutoAiutoLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float startAngle, float endAngle,
                                             juce::Slider&)
{
    auto area = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height).reduced(7.0f);
    const float diameter = juce::jmin(area.getWidth(), area.getHeight());
    auto dial = juce::Rectangle<float>(0, 0, diameter, diameter).withCentre(area.getCentre());
    const auto centre = dial.getCentre();
    const float radius = diameter * 0.5f;

    g.setColour(juce::Colour(0xff22231d));
    g.fillEllipse(dial.expanded(2.0f));
    g.setColour(brass);
    g.drawEllipse(dial.expanded(2.0f), 1.2f);

    juce::ColourGradient face(juce::Colour(0xff51483a), centre.x, dial.getY(),
                              juce::Colour(0xff171914), centre.x, dial.getBottom(), false);
    g.setGradientFill(face);
    g.fillEllipse(dial);
    g.setColour(juce::Colour(0xff8d7958));
    g.drawEllipse(dial, 1.0f);

    // Fine engraved scale marks around the knob.
    for (int i = 0; i <= 20; ++i)
    {
        const float p = (float)i / 20.0f;
        const float angle = startAngle + p * (endAngle - startAngle);
        const float inner = radius * (i % 5 == 0 ? 1.13f : 1.18f);
        const float outer = radius * 1.28f;
        juce::Point<float> a(centre.x + std::cos(angle) * inner, centre.y + std::sin(angle) * inner);
        juce::Point<float> b(centre.x + std::cos(angle) * outer, centre.y + std::sin(angle) * outer);
        g.setColour(i % 5 == 0 ? cream : mutedCream.withAlpha(0.65f));
        g.drawLine({a.x, a.y, b.x, b.y}, i % 5 == 0 ? 1.6f : 0.8f);
    }

    const float pointerAngle = startAngle + sliderPos * (endAngle - startAngle);
    juce::Point<float> pointerEnd(centre.x + std::cos(pointerAngle) * radius * 0.72f,
                                  centre.y + std::sin(pointerAngle) * radius * 0.72f);
    g.setColour(juce::Colour(0xff10110d));
    g.drawLine(centre.x + 1.5f, centre.y + 2.0f, pointerEnd.x + 1.5f, pointerEnd.y + 2.0f, 5.0f);
    g.setColour(cream);
    g.drawLine(centre.x, centre.y, pointerEnd.x, pointerEnd.y, 3.0f);
    g.setColour(brass);
    g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre(centre));
}

void AutoAiutoLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float, float,
                                             juce::Slider::SliderStyle style, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height);
    if (style == juce::Slider::LinearVertical)
    {
        const float trackW = juce::jmin(13.0f, bounds.getWidth() * 0.38f);
        auto track = juce::Rectangle<float>(bounds.getCentreX() - trackW * 0.5f,
                                            bounds.getY() + 5.0f, trackW, bounds.getHeight() - 10.0f);
        g.setColour(juce::Colour(0xff191b16));
        g.fillRoundedRectangle(track, 5.0f);
        g.setColour(juce::Colour(0xff88744d));
        g.drawRoundedRectangle(track, 5.0f, 1.0f);

        for (int i = 0; i <= 10; ++i)
        {
            const float yy = track.getY() + track.getHeight() * (float)i / 10.0f;
            g.setColour(mutedCream.withAlpha(0.65f));
            g.drawLine(track.getX() - 8.0f, yy, track.getX() - 3.0f, yy, 1.0f);
            g.drawLine(track.getRight() + 3.0f, yy, track.getRight() + 8.0f, yy, 1.0f);
        }

        auto cap = juce::Rectangle<float>(bounds.getWidth() * 0.82f, 22.0f)
                      .withCentre({bounds.getCentreX(), sliderPos});
        g.setColour(juce::Colour(0xff171812));
        g.fillRoundedRectangle(cap.translated(1.5f, 2.0f), 3.0f);
        juce::ColourGradient capGrad(juce::Colour(0xffe7d4a3), cap.getX(), cap.getY(),
                                     juce::Colour(0xff98713e), cap.getX(), cap.getBottom(), false);
        g.setGradientFill(capGrad);
        g.fillRoundedRectangle(cap, 3.0f);
        g.setColour(juce::Colour(0xfff6e7c2));
        g.drawRoundedRectangle(cap, 3.0f, 1.0f);
        g.setColour(juce::Colour(0xff71532d));
        g.drawLine(cap.getX() + 3.0f, cap.getCentreY(), cap.getRight() - 3.0f, cap.getCentreY(), 1.0f);
    }
    else
        juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
}

void AutoAiutoLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                                 const juce::Colour&, bool hovered, bool down)
{
    auto r = button.getLocalBounds().toFloat().reduced(1.5f);
    const bool toggled = button.getToggleState();
    g.setColour(juce::Colour(0xff171912));
    g.fillRoundedRectangle(r.translated(1.0f, 2.0f), 4.0f);
    juce::Colour face = toggled ? juce::Colour(0xffd28b2e) : juce::Colour(0xff65563b);
    if (down) face = face.darker(0.25f);
    else if (hovered) face = face.brighter(0.12f);
    g.setColour(face);
    g.fillRoundedRectangle(r, 4.0f);
    g.setColour(juce::Colour(0xffd9bd83));
    g.drawRoundedRectangle(r, 4.0f, 1.0f);
    if (toggled)
    {
        g.setColour(amber.withAlpha(0.25f));
        g.fillRoundedRectangle(r.reduced(3.0f), 3.0f);
    }
}

void AutoAiutoLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                                       bool highlighted, bool down)
{
    // Draw the automation switch directly. Avoid JUCE's default tick-box path,
    // which is the path implicated by the Nuendo editor-construction crash.
    auto bounds = button.getLocalBounds().toFloat().reduced(1.5f);
    const bool active = button.getToggleState();
    g.setColour(juce::Colour(0xff171912));
    g.fillRoundedRectangle(bounds.translated(1.0f, 2.0f), 4.0f);
    auto face = active ? juce::Colour(0xffd28b2e) : juce::Colour(0xff65563b);
    if (down) face = face.darker(0.25f);
    else if (highlighted) face = face.brighter(0.12f);
    g.setColour(face);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(juce::Colour(0xffd9bd83));
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    g.setColour(active ? juce::Colour(0xff201d15) : cream);
    g.setFont(juce::Font(11.0f, juce::Font::bold));
    g.drawText(button.getButtonText(), button.getLocalBounds(), juce::Justification::centred);
}

void AutoAiutoLevelMeter::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff171914));
    g.fillRoundedRectangle(bounds, 7.0f);
    g.setColour(juce::Colour(0xffb08b52));
    g.drawRoundedRectangle(bounds, 7.0f, 1.5f);

    auto face = bounds.reduced(5.0f);
    g.setColour(juce::Colour(0xffe6d6ad));
    g.fillRoundedRectangle(face, 5.0f);
    g.setColour(juce::Colour(0xff8b7048));
    g.drawRoundedRectangle(face, 5.0f, 1.0f);

    const auto centre = juce::Point<float>(face.getCentreX(), face.getBottom() - 12.0f);
    const float radius = juce::jmin(face.getWidth() * 0.43f, face.getHeight() * 0.72f);
    // Printed analogue scale. The needle shows the smoothed detector level over
    // a -60 to 0 dBFS range, so quiet background noise is visible on the meter.
    for (int i = 0; i <= 10; ++i)
    {
        const float p = (float)i / 10.0f;
        const float angle = juce::MathConstants<float>::pi * (1.18f + p * 0.64f);
        const float inner = radius * (i % 2 == 0 ? 0.78f : 0.84f);
        const float outer = radius * 0.96f;
        juce::Point<float> a(centre.x + std::cos(angle) * inner, centre.y + std::sin(angle) * inner);
        juce::Point<float> b(centre.x + std::cos(angle) * outer, centre.y + std::sin(angle) * outer);
        g.setColour(juce::Colour(0xff493f2e));
        g.drawLine(a.x, a.y, b.x, b.y, i % 2 == 0 ? 1.3f : 0.7f);
    }
    const float db = level > 0.000001f ? juce::Decibels::gainToDecibels(level) : -60.0f;
    const float p = juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    const float angle = juce::MathConstants<float>::pi * (1.18f + p * 0.64f);
    juce::Point<float> needle(centre.x + std::cos(angle) * radius * 0.82f,
                              centre.y + std::sin(angle) * radius * 0.82f);
    g.setColour(juce::Colour(0xff9e3328));
    g.drawLine(centre.x + 1.0f, centre.y + 1.0f, needle.x + 1.0f, needle.y + 1.0f, 2.6f);
    g.setColour(juce::Colour(0xff29251d));
    g.drawLine(centre.x, centre.y, needle.x, needle.y, 1.7f);
    g.setColour(juce::Colour(0xff51422d));
    g.fillEllipse(juce::Rectangle<float>(7.0f, 7.0f).withCentre(centre));
    g.setColour(juce::Colour(0xff665338));
    g.setFont(juce::Font(8.0f, juce::Font::bold));
    g.drawText("VU", face.removeFromBottom(13.0f), juce::Justification::centred);
}

AutoAiutoAudioProcessorEditor::AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setLookAndFeel(&vintageLook);

    const juce::String ids[] = {"gainAttack", "hold", "decay", "gainRelease", "maxatt", "selectivity"};
    const juce::String labels[] = {"ATTACK", "HOLD", "DECAY", "RELEASE", "MAX ATTENUATION", "SELECTIVITY"};
    const double mins[] = {1, 0, 1, 1, 6, -30};
    const double maxs[] = {1000, 2000, 3000, 5000, 80, 40};

    for (int i = 0; i < 6; ++i)
    {
        auto& label = controlLabels[(size_t)i];
        label.setText(labels[i], juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setFont(juce::Font(11.0f, juce::Font::bold));
        label.setColour(juce::Label::textColourId, cream);
        addAndMakeVisible(label);

        auto& slider = controls[(size_t)i];
        addAndMakeVisible(slider);
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 78, 20);
        slider.setRange(mins[i], maxs[i]);
        slider.setValue(processor.parameters.getRawParameterValue(ids[i])->load(), juce::dontSendNotification);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(i >= 4 ? " dB" : " ms");
        slider.setColour(juce::Slider::rotarySliderFillColourId, brass);
        slider.onValueChange = [this, i, ids]
        {
            if (auto* parameter = processor.parameters.getParameter(ids[i]))
                parameter->setValueNotifyingHost(parameter->convertTo0to1((float)controls[(size_t)i].getValue()));
        };
    }

    addAndMakeVisible(output);
    output.setButtonText("AUTOMATION");
    output.setClickingTogglesState(true);
    output.setColour(juce::ToggleButton::textColourId, cream);
    output.onClick = [this]
    {
        if (auto* parameter = processor.parameters.getParameter("enabled"))
            parameter->setValueNotifyingHost(output.getToggleState() ? 1.0f : 0.0f);
    };

    addAndMakeVisible(resetWeights);
    resetWeights.setButtonText("RESET WEIGHTS");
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
        names[(size_t)i].setColour(juce::Label::textColourId, cream);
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
        weight.onValueChange = [this, i]
        {
            const auto id = "weight" + juce::String(i + 1);
            if (auto* parameter = processor.parameters.getParameter(id))
                parameter->setValueNotifyingHost(parameter->convertTo0to1((float)weights[(size_t)i].getValue()));
            weightValues[(size_t)i].setText(juce::String((int)std::round(weights[(size_t)i].getValue())) + "%",
                                            juce::dontSendNotification);
        };

        weightValues[(size_t)i].setText(juce::String((int)std::round(savedWeight)) + "%", juce::dontSendNotification);
        weightValues[(size_t)i].setJustificationType(juce::Justification::centred);
        weightValues[(size_t)i].setFont(juce::Font(10.0f, juce::Font::bold));
        weightValues[(size_t)i].setColour(juce::Label::textColourId, cream);
        addAndMakeVisible(weightValues[(size_t)i]);

        // Diagnostic readout: gain the DSP computed for this mic and the CC
        // value it is sending. Amber text means the mic is in the dominant cohort.
        gainReadouts[(size_t)i].setText("--", juce::dontSendNotification);
        gainReadouts[(size_t)i].setJustificationType(juce::Justification::centred);
        gainReadouts[(size_t)i].setFont(juce::Font(10.0f, juce::Font::bold));
        gainReadouts[(size_t)i].setColour(juce::Label::textColourId, mutedCream);
        addAndMakeVisible(gainReadouts[(size_t)i]);

        auto& mute = muteButtons[(size_t)i];
        mute.setButtonText("MUTE");
        mute.setClickingTogglesState(true);
        const auto muteId = "mute" + juce::String(i + 1);
        const bool savedMute = processor.parameters.getRawParameterValue(muteId)->load() > 0.5f;
        mute.setToggleState(savedMute, juce::dontSendNotification);
        mute.onClick = [this, i]
        {
            const auto id = "mute" + juce::String(i + 1);
            if (auto* parameter = processor.parameters.getParameter(id))
                parameter->setValueNotifyingHost(muteButtons[(size_t)i].getToggleState() ? 1.0f : 0.0f);
        };
        addAndMakeVisible(mute);
    }

    setSize(1120, 650);
    startTimerHz(15);
}

void AutoAiutoAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.fillAll(juce::Colour(0xff27291f));

    // Olive-grey hammertone powder-coat base with fine, irregular stippling.
    g.setColour(panel);
    g.fillRoundedRectangle(bounds.reduced(7.0f), 12.0f);
    juce::Random random(0xA170A170);
    for (int i = 0; i < 3600; ++i)
    {
        const float px = 9.0f + random.nextFloat() * (getWidth() - 18.0f);
        const float py = 9.0f + random.nextFloat() * (getHeight() - 18.0f);
        const float radius = 0.35f + random.nextFloat() * 1.05f;
        const bool highlight = random.nextBool();
        g.setColour((highlight ? juce::Colour(0xffa4a17a) : juce::Colour(0xff252c20)).withAlpha(0.12f + random.nextFloat() * 0.18f));
        g.fillEllipse(px, py, radius, radius);
    }

    // Subtle worn perimeter and four recessed fasteners.
    g.setColour(juce::Colour(0xffb7a47b).withAlpha(0.7f));
    g.drawRoundedRectangle(bounds.reduced(7.0f), 12.0f, 2.0f);
    g.setColour(juce::Colour(0xff24251e));
    g.drawRoundedRectangle(bounds.reduced(12.0f), 9.0f, 1.0f);

    for (auto point : {juce::Point<float>(31, 31), juce::Point<float>((float)getWidth()-31, 31),
                       juce::Point<float>(31, (float)getHeight()-31), juce::Point<float>((float)getWidth()-31, (float)getHeight()-31)})
    {
        g.setColour(juce::Colour(0xff202119));
        g.fillEllipse(point.x-12, point.y-12, 24, 24);
        g.setColour(juce::Colour(0xffa98b5a));
        g.drawEllipse(point.x-10, point.y-10, 20, 20, 1.5f);
        g.setColour(juce::Colour(0xffc4b28a));
        g.drawLine(point.x-5, point.y, point.x+5, point.y, 1.8f);
    }

    g.setColour(cream);
    g.setFont(juce::Font(30.0f, juce::Font::bold));
    g.drawText("AUTO AIUTO", 58, 20, 350, 42, juce::Justification::left);
    g.setFont(juce::Font(12.0f, juce::Font::bold));
    g.setColour(mutedCream);
    g.drawText("8-CHANNEL AUTOMATION GENERATOR", 60, 61, 470, 20, juce::Justification::left);
    g.setColour(cream);
    g.drawText("FABIO PERTILE", getWidth()-245, 35, 185, 24, juce::Justification::right);

    // Raised metal frames around channel bank and control bay.
    g.setColour(juce::Colour(0xffd1bd8a).withAlpha(0.85f));
    g.drawRoundedRectangle(juce::Rectangle<float>(24, 96, 820, 520), 8.0f, 1.5f);
    g.drawRoundedRectangle(juce::Rectangle<float>(858, 96, 238, 520), 8.0f, 1.5f);
    g.setColour(juce::Colour(0xff25291e).withAlpha(0.75f));
    g.drawLine(34, 103, 834, 103, 1.0f);
}

void AutoAiutoAudioProcessorEditor::resized()
{
    // Eight evenly spaced channel strips, each with a vertical meter and
    // its matching Weight fader immediately to the right.
    const int left = 32;
    const int stripWidth = 100;
    for (int i = 0; i < 8; ++i)
    {
        const int x = left + i * 101;
        names[(size_t)i].setBounds(x, 108, 94, 24);
        meters[(size_t)i].setBounds(x + 7, 145, 80, 125);
        weights[(size_t)i].setBounds(x + 25, 285, 50, 205);
        weightValues[(size_t)i].setBounds(x + 24, 492, 52, 22);
        gainReadouts[(size_t)i].setBounds(x, 518, 94, 22);
        muteButtons[(size_t)i].setBounds(x + 8, 548, 82, 34);
    }

    // Six vintage rotary controls arranged in three rows in the right-hand bay.
    const int knobX[] = {870, 982, 870, 982, 870, 982};
    const int knobY[] = {145, 145, 300, 300, 455, 455};
    const int knobW[] = {102, 102, 102, 102, 102, 102};
    const int knobH[] = {102, 102, 102, 102, 102, 102};
    for (int i = 0; i < 6; ++i)
    {
        controlLabels[(size_t)i].setBounds(knobX[i]-5, knobY[i]-27, knobW[i]+10, 22);
        controls[(size_t)i].setBounds(knobX[i], knobY[i], knobW[i], knobH[i]);
    }
    output.setBounds(900, 574, 150, 30);
    resetWeights.setBounds(660, 28, 150, 30);
}

void AutoAiutoAudioProcessorEditor::timerCallback()
{
    const auto activity = processor.getActivity();
    const auto gains = processor.getGainDb();
    const auto ccs = processor.getSentCc();
    const auto dominant = processor.getDominantFlags();
    for (int i = 0; i < 8; ++i)
    {
        const auto channel = (size_t)i;
        meters[channel].setLevel(activity[channel]);
        gainReadouts[channel].setText(juce::String(gains[channel], 1) + " dB  CC" + juce::String(ccs[channel]),
                                      juce::dontSendNotification);
        gainReadouts[channel].setColour(juce::Label::textColourId, dominant[channel] ? amber : mutedCream);
    }
}
