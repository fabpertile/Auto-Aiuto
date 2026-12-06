#include "PluginEditor.h"
#include "VintageArt.h"

namespace
{
const juce::Colour panel(0xff555b3b);
const juce::Colour panelDark(0xff343a29);
const juce::Colour cream(0xfff0ecdc);
const juce::Colour mutedCream(0xffc4c6bc);
const juce::Colour brass(0xffb9bcbc);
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

void AutoAiutoLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    const auto bounds = label.getLocalBounds().toFloat();
    const bool inSliderBox = dynamic_cast<juce::Slider*>(label.getParentComponent()) != nullptr;
    if (inSliderBox || label.getProperties().contains("window"))
    {
        vintage::drawWindow(g, bounds.reduced(1.5f, 1.5f));
        g.setColour(label.findColour(juce::Label::textColourId));
        g.setFont(juce::Font(inSliderBox ? 13.0f : 11.5f, juce::Font::bold));
        g.drawText(label.getText(), label.getLocalBounds(), juce::Justification::centred, false);
        return;
    }
    vintage::drawEngraved(g, label.getText(), bounds, label.getJustificationType(),
                          label.findColour(juce::Label::textColourId), label.getFont());
}

void AutoAiutoLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float startAngle, float endAngle,
                                             juce::Slider& s)
{
    vintage::drawKnob(g, juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height),
                      sliderPos, startAngle, endAngle, (uint32_t) (reinterpret_cast<uintptr_t>(&s) >> 4));
}

void AutoAiutoLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                             float sliderPos, float, float,
                                             juce::Slider::SliderStyle style, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height);
    if (style == juce::Slider::LinearVertical)
    {
        const float trackW = 12.0f;
        auto track = juce::Rectangle<float>(bounds.getCentreX() - trackW * 0.5f,
                                            bounds.getY() + 5.0f, trackW, bounds.getHeight() - 10.0f);
        vintage::drawFaderSlot(g, track);
        for (int i = 0; i <= 10; ++i)
        {
            const float yy = track.getY() + track.getHeight() * (float)i / 10.0f;
            g.setColour(cream.withAlpha(i % 5 == 0 ? 0.8f : 0.5f));
            const float len = i % 5 == 0 ? 7.0f : 4.0f;
            g.drawLine(track.getRight() + 4.0f, yy, track.getRight() + 4.0f + len, yy, 1.0f);
        }
        auto cap = juce::Rectangle<float>(bounds.getWidth() * 0.80f, 24.0f)
                      .withCentre({bounds.getCentreX(), sliderPos});
        vintage::drawFaderCap(g, cap);
    }
    else
        juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
}

namespace
{
juce::Colour lampFor(const juce::String& text)
{
    if (text.contains("MUTE") && ! text.contains("RESET")) return juce::Colour(0xffff4a30);   // red
    if (text.contains("AUTOMATION"))                       return juce::Colour(0xff55e060);   // green
    return juce::Colour(0xffffa83a);                                                          // amber
}
}

void AutoAiutoLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                                 const juce::Colour&, bool hovered, bool down)
{
    vintage::drawPlate(g, button.getLocalBounds().toFloat().reduced(2.5f), button.getToggleState(), hovered, down,
                       lampFor(button.getButtonText()));
}

void AutoAiutoLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool down)
{
    vintage::drawLegend(g, button.getLocalBounds(), button.getButtonText(),
                        button.getToggleState() || down, lampFor(button.getButtonText()));
}

void AutoAiutoLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                                       bool highlighted, bool down)
{
    // Draw the automation switch directly. Avoid JUCE's default tick-box path,
    // which is the path implicated by the Nuendo editor-construction crash.
    const auto lamp = lampFor(button.getButtonText());
    vintage::drawPlate(g, button.getLocalBounds().toFloat().reduced(2.5f), button.getToggleState(), highlighted, down, lamp);
    vintage::drawLegend(g, button.getLocalBounds(), button.getButtonText(), button.getToggleState() || down, lamp);
}

void AutoAiutoLevelMeter::setLevel(float linear)
{
    const float oldLevel = levelDb, oldPeak = peakDb;
    levelDb = linear > 0.000001f ? juce::Decibels::gainToDecibels(linear) : -60.0f;
    levelDb = juce::jlimit(-60.0f, 0.0f, levelDb);
    if (levelDb >= peakDb) { peakDb = levelDb; peakHoldTicks = 20; }       // ~1.3 s hold at 15 Hz
    else if (peakHoldTicks > 0) --peakHoldTicks;
    else peakDb = juce::jmax(levelDb, peakDb - 3.0f);

    // The ladder has 2 dB segments; repaint only when a lit segment can actually change.
    constexpr float segmentDb = 2.0f;
    const auto segment = [](float db) { return (int) std::floor((db + 60.0f) / segmentDb); };
    if (segment(levelDb) != segment(oldLevel) || segment(peakDb) != segment(oldPeak))
        repaint();
}

void AutoAiutoLevelMeter::paint(juce::Graphics& g)
{
    const auto bar = getLocalBounds().toFloat().reduced(5.0f, 0.5f);
    vintage::drawLedBar(g, bar, levelDb, peakDb);

    // Tuning markers: Threshold (white, left) and Single-mic limit (amber, right).
    const auto inner = bar.reduced(3.5f);
    const auto yFor = [&](float db) { return inner.getBottom() - inner.getHeight() * (db + 60.0f) / 60.0f; };
    const auto marker = [&](float db, juce::Colour colour, bool leftSide)
    {
        if (db < -60.0f || db > 0.0f) return;
        const float y = yFor(db);
        const float x = leftSide ? bar.getX() - 0.5f : bar.getRight() + 0.5f;
        const float d = leftSide ? -1.0f : 1.0f;
        juce::Path tri;
        tri.addTriangle(x, y, x + d * -4.5f, y - 3.5f, x + d * -4.5f, y + 3.5f);
        g.setColour(juce::Colours::black.withAlpha(0.6f));
        g.fillPath(tri, juce::AffineTransform::translation(0.5f, 0.8f));
        g.setColour(colour);
        g.fillPath(tri);
        g.setColour(colour.withAlpha(0.55f));
        g.drawLine(bar.getX() + 2.0f, y, bar.getRight() - 2.0f, y, 1.0f);
    };
    marker(thresholdMarkerDb, juce::Colour(0xfff0ecdc), true);
    marker(singleMarkerDb, amber, false);
}

AutoAiutoAudioProcessorEditor::AutoAiutoAudioProcessorEditor(AutoAiutoAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setLookAndFeel(&vintageLook);

    const juce::String ids[] = {"gainAttack", "hold", "decay", "gainRelease", "threshold", "singleBelow", "maxatt"};
    const juce::String labels[] = {"ATTACK", "HOLD", "DECAY", "RELEASE", "THRESHOLD", "SINGLE MIC BELOW", "MAX ATTENUATION"};
    const double mins[] = {1, 0, 1, 1, -96, -60, 6};
    const double maxs[] = {1000, 2000, 3000, 5000, 0, -6, 80};

    for (int i = 0; i < 7; ++i)
    {
        auto& label = controlLabels[(size_t)i];
        label.setText(labels[i], juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setFont(juce::Font(10.5f, juce::Font::bold).withExtraKerningFactor(0.04f));
        label.setColour(juce::Label::textColourId, cream);
        addAndMakeVisible(label);

        auto& slider = controls[(size_t)i];
        addAndMakeVisible(slider);
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 88, 24);
        slider.setRange(mins[i], maxs[i], (i == 4 || i == 5) ? 0.5 : 0.0);
        slider.setNumDecimalPlacesToDisplay(0);
        slider.setTextValueSuffix(i == 6 ? " dB" : (i >= 4 ? "" : " ms"));
        if (i == 4)
            slider.textFromValueFunction = [](double v) { return juce::String(v, 1) + " dBFS"; };
        if (i == 5)
            slider.textFromValueFunction = [](double v) { return v <= -59.5 ? juce::String("OFF") : juce::String((int) std::round(v)) + " dBFS"; };
        slider.setValue(processor.parameters.getRawParameterValue(ids[i])->load(), juce::dontSendNotification);
        slider.updateText();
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
    output.setToggleState(processor.parameters.getRawParameterValue("enabled")->load() > 0.5f, juce::dontSendNotification);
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

    addAndMakeVisible(resetMutes);
    resetMutes.setButtonText("RESET MUTES");
    resetMutes.onClick = [this]
    {
        for (int i = 0; i < 8; ++i)
        {
            const auto id = "mute" + juce::String(i + 1);
            if (auto* parameter = processor.parameters.getParameter(id))
                parameter->setValueNotifyingHost(0.0f);
            muteButtons[(size_t)i].setToggleState(false, juce::dontSendNotification);
        }
    };

    for (int i = 0; i < 8; ++i)
    {
        names[(size_t)i].setText("MIC " + juce::String(i + 1), juce::dontSendNotification);
        names[(size_t)i].setJustificationType(juce::Justification::centred);
        names[(size_t)i].setFont(juce::Font(11.0f, juce::Font::bold).withExtraKerningFactor(0.08f));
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

        // Level window: the weighted detector level in dBFS, i.e. exactly the figure the
        // Threshold and Single-mic dials are compared against. Amber = dominant.
        levelReadouts[(size_t)i].setText("--", juce::dontSendNotification);
        levelReadouts[(size_t)i].setJustificationType(juce::Justification::centred);
        levelReadouts[(size_t)i].setColour(juce::Label::textColourId, mutedCream);
        levelReadouts[(size_t)i].getProperties().set("window", true);
        addAndMakeVisible(levelReadouts[(size_t)i]);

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

    setSize(1360, 650);
    startTimerHz(15);
}

void AutoAiutoAudioProcessorEditor::paint(juce::Graphics& g)
{
    // Hammertone relic paint is generated once per display scale and cached.
    const float scale = juce::jmax(1.0f, (float) g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! panelTexture.isValid() || std::abs(scale - panelTextureScale) > 0.01f)
    {
        panelTexture = vintage::makeHammertonePanel(getWidth(), getHeight(), scale);
        panelTextureScale = scale;
    }
    g.drawImage(panelTexture, getLocalBounds().toFloat());

    for (auto point : {juce::Point<float>(31, 31), juce::Point<float>((float)getWidth()-31, 31),
                       juce::Point<float>(31, (float)getHeight()-31), juce::Point<float>((float)getWidth()-31, (float)getHeight()-31)})
        vintage::drawScrew(g, point, 8.5f, point.x * 0.037f + point.y * 0.011f);

    // Engraved, paint-filled lettering.
    const juce::Font big = juce::Font(30.0f, juce::Font::bold).withExtraKerningFactor(0.07f);
    vintage::drawEngraved(g, "AUTO AIUTO", juce::Rectangle<float>(58, 20, 380, 42), juce::Justification::left, cream.withAlpha(0.95f), big);
    vintage::drawEngraved(g, "FABIO PERTILE", juce::Rectangle<float>((float) getWidth() - 438, 20, 380, 42), juce::Justification::right, cream.withAlpha(0.95f), big);
    vintage::drawEngraved(g, "8-CHANNEL AUTOMATION GENERATOR", juce::Rectangle<float>(60, 61, 470, 20), juce::Justification::left, mutedCream,
                          juce::Font(12.0f, juce::Font::bold).withExtraKerningFactor(0.10f));

    vintage::drawRecessedBay(g, juce::Rectangle<float>(24, 96, 820, 520));
    vintage::drawRecessedBay(g, juce::Rectangle<float>(858, 96, 478, 520));
}

void AutoAiutoAudioProcessorEditor::resized()
{
    // Eight channel strips: LED ladder immediately left of its Weight fader.
    const int left = 32;
    for (int i = 0; i < 8; ++i)
    {
        const int x = left + i * 101;
        names[(size_t)i].setBounds(x, 108, 94, 24);
        meters[(size_t)i].setBounds(x + 3, 145, 30, 345);
        weights[(size_t)i].setBounds(x + 36, 145, 50, 345);
        weightValues[(size_t)i].setBounds(x + 24, 492, 52, 22);
        levelReadouts[(size_t)i].setBounds(x + 10, 516, 74, 24);
        muteButtons[(size_t)i].setBounds(x + 8, 552, 82, 34);
    }

    // Top row: Attack Hold Decay Release. Second row: Threshold, Single mic below, Max attenuation.
    // Third row: Automation.
    const int pitch = 112, bayLeft = 858, bayWidth = 478;
    const int rowLeft4 = bayLeft + (bayWidth - 4 * pitch) / 2;
    const int rowLeft3 = bayLeft + (bayWidth - 3 * pitch) / 2;
    for (int i = 0; i < 7; ++i)
    {
        const bool top = i < 4;
        const int x = top ? rowLeft4 + i * pitch : rowLeft3 + (i - 4) * pitch;
        const int y = top ? 150 : 320;
        controlLabels[(size_t)i].setBounds(x - 8, y - 26, pitch + 16, 22);
        controls[(size_t)i].setBounds(x, y, pitch, 136);
    }
    output.setBounds(bayLeft + (bayWidth - 210) / 2, 500, 210, 46);
    resetWeights.setBounds(440, 28, 140, 30);
    resetMutes.setBounds(590, 28, 140, 30);
}

void AutoAiutoAudioProcessorEditor::timerCallback()
{
    const auto activity = processor.getActivity();
    const auto dominant = processor.getDominantFlags();
    const float thresholdDb = (float) controls[4].getValue();
    const float singleDb = (float) controls[5].getValue();
    for (int i = 0; i < 8; ++i)
    {
        const auto channel = (size_t)i;
        meters[channel].setLevel(activity[channel]);
        meters[channel].setMarkers(thresholdDb, singleDb <= -59.5f ? -100.0f : singleDb);

        const bool muted = muteButtons[channel].getToggleState();
        const float weighted = activity[channel] * (float) weights[channel].getValue() * 0.01f;
        const float db = weighted > 1.0e-6f ? juce::Decibels::gainToDecibels(weighted) : -200.0f;
        levelReadouts[channel].setText(muted || db < -96.0f ? juce::String("--") : juce::String(db, 1) + " dB",
                                       juce::dontSendNotification);
        levelReadouts[channel].setColour(juce::Label::textColourId, dominant[channel] ? amber : mutedCream);
    }
}
