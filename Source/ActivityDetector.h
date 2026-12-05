#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Per-microphone level detector with an adaptive noise floor and an activity gate.
//
// Why this exists: a raw block peak cannot tell speech from background noise, so
// whichever microphone happens to have the loudest noise in a block looks like a
// talker. This detector smooths the level, learns each channel's own noise floor
// and only reports a microphone as active while it is clearly above that floor.
//
// No JUCE dependency, so it can be compiled and tested outside the plug-in.
class ActivityDetector
{
public:
    // Tuning constants. Level smoothing is fast to rise and slow to fall so that
    // word onsets are caught quickly while syllable gaps do not read as silence.
    static constexpr float kAttackSeconds       = 0.005f;   // level rises with a 5 ms time constant
    static constexpr float kReleaseSeconds      = 0.150f;   // level falls with a 150 ms time constant
    static constexpr float kFloorRiseDbPerSec   = 1.0f;     // noise floor creeps upward at most this fast
    static constexpr float kOpenAboveFloorDb    = 8.0f;     // gate opens this far above the noise floor
    static constexpr float kCloseAboveFloorDb   = 4.0f;     // gate stays open until level drops below this
    static constexpr float kGateHoldSeconds     = 0.300f;   // gate stays open this long after dropping below close level
    static constexpr float kMinActiveLevel      = 1.6e-5f;  // about -96 dBFS: never active below this
    static constexpr float kFloorMinLevel       = 1.0e-5f;  // about -100 dBFS: lowest noise floor tracked

    void prepare(double newSampleRate)
    {
        // State survives repeated prepareToPlay calls at the same sample rate so the
        // learned noise floor is not thrown away every time the host restarts audio.
        if (newSampleRate != sampleRate)
        {
            sampleRate = newSampleRate;
            reset();
        }
    }

    void reset()
    {
        primed = false;
        gateOpen = false;
        holdRemainingSamples = 0;
        smoothedLevel = 0.0f;
        noiseFloor = kFloorMinLevel;
    }

    // blockRms is the RMS of the current block; numSamples is the block length.
    // All time constants are applied per block, so behaviour does not depend on
    // the host's buffer size.
    void process(float blockRms, int numSamples)
    {
        if (sampleRate <= 0.0 || numSamples <= 0)
            return;

        const float blockSeconds = (float) ((double) numSamples / sampleRate);

        if (! primed)
        {
            smoothedLevel = blockRms;
            noiseFloor = std::max(blockRms, kFloorMinLevel);
            primed = true;
        }
        else
        {
            const float tau = blockRms > smoothedLevel ? kAttackSeconds : kReleaseSeconds;
            const float coefficient = std::exp(-blockSeconds / tau);
            smoothedLevel = blockRms + (smoothedLevel - blockRms) * coefficient;
        }

        // Minimum tracker: drops to a new low immediately, rises only slowly, and
        // never rises above the level itself.
        if (smoothedLevel < noiseFloor)
            noiseFloor = std::max(smoothedLevel, kFloorMinLevel);
        else
        {
            constexpr float nepersPerDb = 0.11512925f;   // ln(10) / 20
            const float rise = std::exp(kFloorRiseDbPerSec * nepersPerDb * blockSeconds);
            noiseFloor = std::min(smoothedLevel, noiseFloor * rise);
        }

        const float openLevel = std::max(noiseFloor * dbToGain(kOpenAboveFloorDb), kMinActiveLevel);
        const float closeLevel = std::max(noiseFloor * dbToGain(kCloseAboveFloorDb), kMinActiveLevel * 0.5f);
        const auto holdSamples = (int64_t) std::llround(sampleRate * (double) kGateHoldSeconds);

        if (smoothedLevel >= openLevel || (gateOpen && smoothedLevel >= closeLevel))
        {
            gateOpen = true;
            holdRemainingSamples = holdSamples;
        }
        else if (gateOpen)
        {
            holdRemainingSamples -= numSamples;
            if (holdRemainingSamples <= 0)
                gateOpen = false;
        }
    }

    float level() const { return smoothedLevel; }
    float floorLevel() const { return noiseFloor; }
    bool isActive() const { return gateOpen; }

private:
    static float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }

    double sampleRate = 0.0;
    bool primed = false;
    bool gateOpen = false;
    int64_t holdRemainingSamples = 0;
    float smoothedLevel = 0.0f;
    float noiseFloor = kFloorMinLevel;
};
