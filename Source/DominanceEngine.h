#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>

// Relative-level dominance detector for AUTO AIUTO.
// This is intentionally not an acoustic-noise gate or speech classifier.
// It compares the eight microphone feeds against one another.
class DominanceEngine
{
public:
    static constexpr std::size_t channelCount = 8;

    struct Result
    {
        std::array<bool, channelCount> dominant{};
        std::array<float, channelCount> smoothedLevels{};
        int leader = -1;
        int dominantCount = 0;
    };

    void reset() noexcept
    {
        levels.fill(0.0f);
        leader = -1;
    }

    Result process(const std::array<float, channelCount>& blockRms,
                   int blockSamples,
                   double sampleRate,
                   float selectivityDb,
                   float takeoverMarginDb = 0.5f) noexcept
    {
        Result result;
        if (blockSamples <= 0 || sampleRate <= 0.0)
            return result;

        // Smooth the measured relative levels, not the audio. Fast attack
        // recognises a new speaker; a slower release bridges syllable gaps.
        constexpr float attackMs = 4.0f;
        constexpr float releaseMs = 55.0f;
        const float attack = coefficient(attackMs, blockSamples, sampleRate);
        const float release = coefficient(releaseMs, blockSamples, sampleRate);

        for (std::size_t c = 0; c < channelCount; ++c)
        {
            const float input = std::max(0.0f, blockRms[c]);
            const float coeff = input > levels[c] ? attack : release;
            levels[c] = input + coeff * (levels[c] - input);
        }

        int strongest = -1;
        float strongestLevel = 0.0f;
        for (std::size_t c = 0; c < channelCount; ++c)
        {
            if (levels[c] > strongestLevel)
            {
                strongestLevel = levels[c];
                strongest = static_cast<int>(c);
            }
        }

        constexpr float minimumLinearLevel = 1.0e-9f;
        if (strongest < 0 || strongestLevel <= minimumLinearLevel)
        {
            leader = -1;
            result.smoothedLevels = levels;
            return result;
        }

        if (leader < 0 || leader >= static_cast<int>(channelCount)
            || levels[static_cast<std::size_t>(leader)] <= minimumLinearLevel)
        {
            leader = strongest;
        }
        else if (strongest != leader)
        {
            const float incumbentDb = gainToDb(levels[static_cast<std::size_t>(leader)]);
            const float challengerDb = gainToDb(strongestLevel);
            if (challengerDb >= incumbentDb + std::max(0.0f, takeoverMarginDb))
                leader = strongest;
        }

        const float leaderLevel = levels[static_cast<std::size_t>(leader)];
        const float floor = leaderLevel * dbToGain(-std::max(0.0f, selectivityDb));

        for (std::size_t c = 0; c < channelCount; ++c)
        {
            if (levels[c] > minimumLinearLevel && levels[c] >= floor)
            {
                result.dominant[c] = true;
                ++result.dominantCount;
            }
        }

        result.leader = leader;
        result.smoothedLevels = levels;
        return result;
    }

    static float sharedGainDb(int dominantCount) noexcept
    {
        if (dominantCount <= 1)
            return 0.0f;
        return -10.0f * std::log10(static_cast<float>(dominantCount));
    }

private:
    static float coefficient(float milliseconds, int samples, double sr) noexcept
    {
        const float seconds = milliseconds * 0.001f;
        return std::exp(-static_cast<float>(samples) /
                        (static_cast<float>(sr) * seconds));
    }

    static float gainToDb(float gain) noexcept
    {
        return 20.0f * std::log10(std::max(gain, 1.0e-12f));
    }

    static float dbToGain(float db) noexcept
    {
        return std::pow(10.0f, db / 20.0f);
    }

    std::array<float, channelCount> levels{};
    int leader = -1;
};
