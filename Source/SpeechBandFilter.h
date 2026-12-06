#pragma once
#include <cmath>

// Detector-side speech-band weighting. The audio itself is never filtered; this only
// shapes what the activity detector listens to.
//
//   out = HPF(120 Hz) + 1.0 * BP(1 kHz .. 5 kHz)
//
// Low-frequency room and stand rumble and proximity-heavy bleed are rolled off, and
// the consonant/presence region that separates a direct voice from bleed gets +6 dB.
// No JUCE dependency.
class SpeechBandFilter
{
public:
    static constexpr float kHighPassHz = 120.0f;
    static constexpr float kBandLowHz  = 1000.0f;
    static constexpr float kBandHighHz = 5000.0f;
    static constexpr float kBandGain   = 1.0f;

    void prepare(double sampleRate)
    {
        const double nyquistSafe = sampleRate * 0.45;
        hp.setHighPass(kHighPassHz, sampleRate);
        bandHp.setHighPass(kBandLowHz, sampleRate);
        bandLp.setLowPass((float) std::fmin((double) kBandHighHz, nyquistSafe), sampleRate);
        reset();
    }

    void reset() { hp.z1 = hp.z2 = bandHp.z1 = bandHp.z2 = bandLp.z1 = bandLp.z2 = 0.0f; }

    float process(float x)
    {
        const float low = hp.process(x);
        const float band = bandLp.process(bandHp.process(x));
        return low + kBandGain * band;
    }

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        void setCoefficients(float nb0, float nb1, float nb2, float na0, float na1, float na2)
        {
            b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
        }
        void setHighPass(float f, double sr)
        {
            const double w = 2.0 * 3.14159265358979323846 * (double) f / sr, c = std::cos(w);
            const double alpha = std::sin(w) / (2.0 * 0.70710678);
            setCoefficients((float) ((1 + c) / 2), (float) -(1 + c), (float) ((1 + c) / 2),
                            (float) (1 + alpha), (float) (-2 * c), (float) (1 - alpha));
        }
        void setLowPass(float f, double sr)
        {
            const double w = 2.0 * 3.14159265358979323846 * (double) f / sr, c = std::cos(w);
            const double alpha = std::sin(w) / (2.0 * 0.70710678);
            setCoefficients((float) ((1 - c) / 2), (float) (1 - c), (float) ((1 - c) / 2),
                            (float) (1 + alpha), (float) (-2 * c), (float) (1 - alpha));
        }
        float process(float x)
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    Biquad hp, bandHp, bandLp;
};
