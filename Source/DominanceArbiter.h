#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Chooses the dominant microphone and the co-dominant cohort.
//
// Voting: every block each active mic casts a vote of 1.0 if it is the loudest and
// fading to 0 as it falls below the loudest. Votes run through a leaky integrator
// (~200 ms), so a mic must be loud *consistently* to hold a high score. A bleed spike,
// a cough or a single loud word on a neighbouring mic cannot take the lead on its own.
//
// Leadership changes hands only when a challenger's score beats the incumbent's by a
// margin, or when it is far louder than the incumbent (shouting over / incumbent gone).
//
// Cohort: the leader plus every active mic within Selectivity dB of it that has also
// accumulated a minimum score. Below the Single-Mic threshold level the cohort is the
// leader alone.
//
// No JUCE dependency, so it can be unit-tested outside the plug-in.
class DominanceArbiter
{
public:
    static constexpr float kScoreTauSeconds   = 0.200f;
    static constexpr float kVoteWindowDb      = 6.0f;
    static constexpr float kTakeoverScoreGap  = 0.15f;
    static constexpr float kOverrideDb        = 10.0f;
    static constexpr float kMinPresence       = 0.30f;   // ~70 ms of sustained presence inside the Selectivity window
    static constexpr float kOverrideMinScore  = 0.30f;
    static constexpr double kArrayIdleSeconds = 1.5;
    static constexpr float kTiny              = 1.0e-8f;

    struct Settings
    {
        float selectivityDb = 1.0f;
        float singleMicBelowDbfs = -60.0f;   // at or below -59.5 the single-mic limit is off
    };

    using Levels = std::array<float, 8>;
    using Flags = std::array<bool, 8>;

    void prepare(double newSampleRate) { sampleRate = newSampleRate; reset(); }

    void reset()
    {
        scores.fill(0.0f);
        presence.fill(0.0f);
        leaderChannel = -1;
        idleSamples = 0;
    }

    // levels: weighted linear detector levels. active: detector gate (and not muted/zero weight).
    void process(const Levels& levels, const Flags& active, int numSamples, const Settings& s, Flags& isDominant)
    {
        isDominant.fill(false);
        const float blockSeconds = (float) ((double) numSamples / sampleRate);
        const float k = 1.0f - std::exp(-blockSeconds / kScoreTauSeconds);

        int strongest = -1;
        float strongestLevel = 0.0f;
        for (int c = 0; c < 8; ++c)
            if (active[(size_t) c] && levels[(size_t) c] > strongestLevel) { strongestLevel = levels[(size_t) c]; strongest = c; }

        // Votes and leaky integration.
        for (int c = 0; c < 8; ++c)
        {
            float vote = 0.0f;
            if (strongest >= 0 && active[(size_t) c] && levels[(size_t) c] > kTiny)
            {
                const float downDb = toDb(strongestLevel) - toDb(levels[(size_t) c]);
                vote = std::min(std::max(1.0f - downDb / kVoteWindowDb, 0.0f), 1.0f);
            }
            scores[(size_t) c] += (vote - scores[(size_t) c]) * k;

            // Presence: has this mic been inside the Selectivity window of the loudest mic?
            const bool inWindow = strongest >= 0 && active[(size_t) c] &&
                levels[(size_t) c] >= strongestLevel * std::pow(10.0f, -s.selectivityDb / 20.0f);
            presence[(size_t) c] += ((inWindow ? 1.0f : 0.0f) - presence[(size_t) c]) * k;
        }

        if (strongest >= 0)
        {
            idleSamples = 0;
            const bool incumbentValid = leaderChannel >= 0 && active[(size_t) leaderChannel];
            if (! incumbentValid)
                leaderChannel = strongest;
            else if (strongest != leaderChannel)
            {
                int best = leaderChannel;
                for (int c = 0; c < 8; ++c)
                    if (active[(size_t) c] && scores[(size_t) c] > scores[(size_t) best]) best = c;

                const bool wins = best != leaderChannel &&
                                  scores[(size_t) best] > scores[(size_t) leaderChannel] + kTakeoverScoreGap;
                const bool overrides = toDb(strongestLevel) > toDb(levels[(size_t) leaderChannel]) + kOverrideDb &&
                                       scores[(size_t) strongest] >= kOverrideMinScore;
                if (wins)
                    leaderChannel = best;
                else if (overrides)
                    leaderChannel = strongest;
            }
        }
        else
        {
            // Nobody clearly active: hold the leader through breaths and short pauses.
            idleSamples += numSamples;
            const bool leaderExcluded = leaderChannel >= 0 && levels[(size_t) leaderChannel] <= kTiny;
            if (leaderExcluded || idleSamples >= (int64_t) std::llround(sampleRate * kArrayIdleSeconds))
                leaderChannel = -1;
        }

        if (leaderChannel < 0)
            return;

        const float leaderLevel = levels[(size_t) leaderChannel];
        const bool singleMic = s.singleMicBelowDbfs > -59.5f && toDb(leaderLevel) < s.singleMicBelowDbfs;
        if (! singleMic)
        {
            const float floorLevel = leaderLevel * std::pow(10.0f, -s.selectivityDb / 20.0f);
            for (int c = 0; c < 8; ++c)
                if (active[(size_t) c] && levels[(size_t) c] >= floorLevel && presence[(size_t) c] >= kMinPresence)
                    isDominant[(size_t) c] = true;
        }
        isDominant[(size_t) leaderChannel] = true;
    }

    int leader() const { return leaderChannel; }
    const std::array<float, 8>& voteScores() const { return scores; }

private:
    static float toDb(float linear) { return 20.0f * std::log10(std::max(linear, 1.0e-9f)); }

    double sampleRate = 44100.0;
    std::array<float, 8> scores{}, presence{};
    int leaderChannel = -1;
    int64_t idleSamples = 0;
};
