#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

struct Fvad;

namespace autoaiuto::dsp
{
/**
    Per-microphone speech activity detector.

    This is the first isolated detector stage for the DSP rebuild. It wraps
    the established WebRTC VAD engine (via libfvad), accepts mono float audio
    at the host sample rate, and produces a speech/non-speech decision every
    10 ms.

    It does not decide dominance, apply gain, or control faders.
    It is deliberately not connected to the existing processor gain logic yet.
*/
class SpeechActivityDetector
{
public:
    SpeechActivityDetector();
    ~SpeechActivityDetector();

    SpeechActivityDetector(const SpeechActivityDetector&) = delete;
    SpeechActivityDetector& operator=(const SpeechActivityDetector&) = delete;

    /** Prepare for a host sample rate. Returns false if unsupported or allocation fails. */
    bool prepare(double hostSampleRate, int aggressivenessMode = 1);

    /** Clear detector history. Safe to call outside processBlock. */
    void reset();

    /**
        Feed a contiguous mono block. No heap allocation occurs here.
        Returns the most recent 10 ms VAD decision. Until the first complete
        frame has been analysed, this returns false.
    */
    bool process(const float* samples, int numSamples) noexcept;

    bool isPrepared() const noexcept { return vad != nullptr && !inputFrame.empty(); }
    bool isSpeech() const noexcept { return speechDetected; }
    double getHostSampleRate() const noexcept { return hostSampleRate; }

private:
    static constexpr int vadSampleRate = 16000;
    static constexpr int vadFrameSamples = 160; // 10 ms at 16 kHz

    void analyseFrame() noexcept;

    struct FvadDeleter
    {
        void operator()(Fvad* p) const noexcept;
    };

    std::unique_ptr<Fvad, FvadDeleter> vad;
    std::vector<float> inputFrame;
    std::array<int16_t, vadFrameSamples> vadFrame{};
    int inputFrameSamples = 0;
    int inputFramePosition = 0;
    int aggressiveness = 1;
    double hostSampleRate = 0.0;
    bool speechDetected = false;
};
} // namespace autoaiuto::dsp
