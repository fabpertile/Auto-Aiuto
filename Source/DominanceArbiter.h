#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Chooses the dominant microphone and the (small) co-dominant cohort.
//
// Rules, in order of importance:
//   1. Background noise never holds dominance. A mic must be above the absolute
//      Threshold (checked by the caller when it builds `active`) and above its own
//      noise gate to take part at all.
//   2. A mic other than the current leader can only become dominant if it is as loud as
//      the leader *was* (reference level, a slowly decaying memory of the leader's
//      talking level). When the leader falls silent, quiet neighbours - bleed or noise -
//      do not inherit dominance; the leader is simply held through the pause.
//   3. At most kMaxDominant (3) mics are dominant at once.
//   4. Leadership changes use leaky-integrated votes (~200 ms) so a one-block spike
//      cannot take the lead.
//   5. Below the Single-Mic level only the leader is dominant.
//
// No JUCE dependency, so it can be unit-tested outside the plug-in.
class DominanceArbiter
{
public:
    static constexpr float kScoreTauSeconds     = 0.200f;
    static constexpr float kVoteWindowDb        = 6.0f;
    static constexpr float kTakeoverScoreGap    = 0.15f;
    static constexpr float kOverrideDb          = 10.0f;
    static constexpr float kOverrideMinScore    = 0.30f;
    static constexpr float kEligibleBelowRefDb  = 3.0f;    // "as loud as the previous dominant mic", within natural level variation
    static constexpr float kRefDecayActiveDbPerSec   = 3.0f;    // while the leader is talking
    static constexpr float kRefDecayInactiveDbPerSec = 10.0f;   // once the leader has stopped
    static constexpr float kMinPresence         = 0.30f;   // ~70 ms of sustained eligibility to join the cohort
    static constexpr int   kMaxDominant         = 3;
    static constexpr double kLeaderHoldSeconds  = 1.5;
    static constexpr float kTiny                = 1.0e-8f;

    struct Settings
    {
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
        leaderInactiveSamples = 0;
        refDb = kNoRef;
    }

    // levels: weighted linear detector levels. active: above threshold, gate open, not muted.
    void process(const Levels& levels, const Flags& active, int numSamples, const Settings& s, Flags& isDominant)
    {
        isDominant.fill(false);
        const float blockSeconds = (float) ((double) numSamples / sampleRate);
        const float k = 1.0f - std::exp(-blockSeconds / kScoreTauSeconds);

        int strongest = -1;
        float strongestLevel = 0.0f;
        for (int c = 0; c < 8; ++c)
            if (active[(size_t) c] && levels[(size_t) c] > strongestLevel) { strongestLevel = levels[(size_t) c]; strongest = c; }

        const bool leaderActive = leaderChannel >= 0 && active[(size_t) leaderChannel];

        // Reference: the leader's talking level, remembered. Decays slowly while it talks,
        // faster once it has stopped, and is cleared when the leader is released.
        if (refDb > kNoRef)
            refDb -= (leaderActive ? kRefDecayActiveDbPerSec : kRefDecayInactiveDbPerSec) * blockSeconds;
        if (leaderActive)
            refDb = std::max(refDb, toDb(levels[(size_t) leaderChannel]));

        const auto eligible = [&](int c)
        {
            if (! active[(size_t) c]) return false;
            if (leaderChannel < 0 || refDb <= kNoRef) return true;
            return toDb(levels[(size_t) c]) >= refDb - kEligibleBelowRefDb;
        };

        // Votes (leadership) and presence (cohort membership).
        for (int c = 0; c < 8; ++c)
        {
            float vote = 0.0f;
            if (strongest >= 0 && active[(size_t) c] && levels[(size_t) c] > kTiny)
            {
                const float downDb = toDb(strongestLevel) - toDb(levels[(size_t) c]);
                vote = std::min(std::max(1.0f - downDb / kVoteWindowDb, 0.0f), 1.0f);
            }
            scores[(size_t) c] += (vote - scores[(size_t) c]) * k;
            presence[(size_t) c] += ((eligible(c) ? 1.0f : 0.0f) - presence[(size_t) c]) * k;
        }

        // Leader selection.
        if (leaderChannel < 0)
        {
            // Nobody leads: the loudest active mic (already above Threshold) starts the lead.
            if (strongest >= 0)
            {
                leaderChannel = strongest;
                refDb = toDb(levels[(size_t) strongest]);
                leaderInactiveSamples = 0;
            }
        }
        else if (leaderActive)
        {
            leaderInactiveSamples = 0;
            if (strongest != leaderChannel)
            {
                int best = leaderChannel;
                for (int c = 0; c < 8; ++c)
                    if (eligible(c) && scores[(size_t) c] > scores[(size_t) best]) best = c;

                const bool wins = best != leaderChannel &&
                                  scores[(size_t) best] > scores[(size_t) leaderChannel] + kTakeoverScoreGap;
                const bool overrides = eligible(strongest) &&
                                       toDb(strongestLevel) > toDb(levels[(size_t) leaderChannel]) + kOverrideDb &&
                                       scores[(size_t) strongest] >= kOverrideMinScore;
                if (wins) leaderChannel = best;
                else if (overrides) leaderChannel = strongest;
            }
        }
        else
        {
            // The leader has dropped out (pause, breath, or it fell to background noise).
            // It is held for a while so faders do not pump, and only a mic that is as loud
            // as the leader was may take over from it.
            leaderInactiveSamples += numSamples;
            int best = -1;
            for (int c = 0; c < 8; ++c)
                if (c != leaderChannel && eligible(c) && (best < 0 || levels[(size_t) c] > levels[(size_t) best])) best = c;
            const bool leaderExcluded = levels[(size_t) leaderChannel] <= kTiny;   // muted or Weight at 0%
            if (best >= 0)
            {
                leaderChannel = best;
                leaderInactiveSamples = 0;
            }
            else if (leaderExcluded || leaderInactiveSamples >= (int64_t) std::llround(sampleRate * kLeaderHoldSeconds))
            {
                leaderChannel = -1;
                refDb = kNoRef;
            }
        }

        if (leaderChannel < 0)
            return;

        isDominant[(size_t) leaderChannel] = true;

        const float leaderDb = toDb(levels[(size_t) leaderChannel]);
        const bool singleMic = s.singleMicBelowDbfs > -59.5f && leaderDb < s.singleMicBelowDbfs;
        if (singleMic || ! leaderActive)
            return;

        // Co-dominant mics: only eligible ones (as loud as the leader was), loudest first,
        // never more than kMaxDominant in total.
        std::array<int, 8> order{};
        int count = 0;
        for (int c = 0; c < 8; ++c)
            if (c != leaderChannel && eligible(c) && presence[(size_t) c] >= kMinPresence)
                order[(size_t) count++] = c;
        std::sort(order.begin(), order.begin() + count, [&](int a, int b) { return levels[(size_t) a] > levels[(size_t) b]; });
        for (int i = 0; i < count && i < kMaxDominant - 1; ++i)
            isDominant[(size_t) order[(size_t) i]] = true;
    }

    int leader() const { return leaderChannel; }
    const std::array<float, 8>& voteScores() const { return scores; }

private:
    static constexpr float kNoRef = -200.0f;
    static float toDb(float linear) { return 20.0f * std::log10(std::max(linear, 1.0e-9f)); }

    double sampleRate = 44100.0;
    std::array<float, 8> scores{}, presence{};
    int leaderChannel = -1;
    int64_t leaderInactiveSamples = 0;
    float refDb = kNoRef;
};
