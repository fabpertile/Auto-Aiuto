#include "SpeechActivityDetector.h"

#include <fvad.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>

namespace autoaiuto::dsp
{
void SpeechActivityDetector::FvadDeleter::operator()(Fvad* p) const noexcept
{
    if (p != nullptr)
        fvad_free(p);
}

SpeechActivityDetector::SpeechActivityDetector() = default;
SpeechActivityDetector::~SpeechActivityDetector() = default;

bool SpeechActivityDetector::prepare(double newHostSampleRate, int mode)
{
    reset();

    if (!std::isfinite(newHostSampleRate) || newHostSampleRate < 8000.0
        || newHostSampleRate > 384000.0 || mode < 0 || mode > 3)
        return false;

    const auto samplesPerTenMs = static_cast<int>(std::llround(newHostSampleRate * 0.010));
    if (samplesPerTenMs <= 0)
        return false;

    try
    {
        inputFrame.assign(static_cast<size_t>(samplesPerTenMs), 0.0f);
    }
    catch (const std::bad_alloc&)
    {
        inputFrame.clear();
        return false;
    }

    Fvad* instance = fvad_new();
    if (instance == nullptr)
    {
        inputFrame.clear();
        return false;
    }

    if (fvad_set_sample_rate(instance, vadSampleRate) != 0
        || fvad_set_mode(instance, mode) != 0)
    {
        fvad_free(instance);
        inputFrame.clear();
        return false;
    }

    vad.reset(instance);
    inputFrameSamples = samplesPerTenMs;
    inputFramePosition = 0;
    aggressiveness = mode;
    hostSampleRate = newHostSampleRate;
    speechDetected = false;
    return true;
}

void SpeechActivityDetector::reset()
{
    vad.reset();
    inputFrame.clear();
    inputFrameSamples = 0;
    inputFramePosition = 0;
    hostSampleRate = 0.0;
    speechDetected = false;
    vadFrame.fill(0);
}

bool SpeechActivityDetector::process(const float* samples, int numSamples) noexcept
{
    if (!isPrepared() || samples == nullptr || numSamples <= 0)
        return speechDetected;

    for (int i = 0; i < numSamples; ++i)
    {
        const float sample = std::isfinite(samples[i]) ? samples[i] : 0.0f;
        inputFrame[static_cast<size_t>(inputFramePosition++)] = sample;

        if (inputFramePosition == inputFrameSamples)
        {
            analyseFrame();
            inputFramePosition = 0;
        }
    }

    return speechDetected;
}

void SpeechActivityDetector::analyseFrame() noexcept
{
    // Convert each exact 10 ms host frame to the 160-sample, 16 kHz format
    // required by WebRTC VAD. Linear interpolation is used only for this
    // analysis copy; the plug-in's audio path remains untouched.
    const double sourceStep = static_cast<double>(inputFrameSamples - 1)
                            / static_cast<double>(vadFrameSamples - 1);

    for (int i = 0; i < vadFrameSamples; ++i)
    {
        const double sourcePosition = static_cast<double>(i) * sourceStep;
        const int index0 = std::min(static_cast<int>(sourcePosition), inputFrameSamples - 1);
        const int index1 = std::min(index0 + 1, inputFrameSamples - 1);
        const float fraction = static_cast<float>(sourcePosition - static_cast<double>(index0));
        const float interpolated = inputFrame[static_cast<size_t>(index0)]
                                 + (inputFrame[static_cast<size_t>(index1)]
                                 - inputFrame[static_cast<size_t>(index0)]) * fraction;
        const float bounded = std::max(-1.0f, std::min(1.0f, interpolated));
        vadFrame[static_cast<size_t>(i)] = static_cast<int16_t>(std::lrint(bounded * 32767.0f));
    }

    const int result = fvad_process(vad.get(), vadFrame.data(), vadFrame.size());
    if (result >= 0)
        speechDetected = (result == 1);
    else
        speechDetected = false;
}
} // namespace autoaiuto::dsp
