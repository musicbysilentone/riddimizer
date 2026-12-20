#include "Riddimize.h"
#include "Params.h"
#include <cstring>

namespace
{
    struct Setter
    {
        juce::AudioProcessorValueTreeState& s;
        void set (const juce::String& id, float value) const
        {
            if (auto* p = s.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 (value));
                p->endChangeGesture();
            }
        }
    };

    template <typename T>
    T pickWeighted (juce::Random& r, std::initializer_list<std::pair<T, float>> items)
    {
        float total = 0.0f;
        for (auto& it : items) total += it.second;
        float x = r.nextFloat() * total;
        for (auto& it : items) { if (x < it.second) return it.first; x -= it.second; }
        return items.begin()->first;
    }

    float range (juce::Random& r, float lo, float hi) { return lo + r.nextFloat() * (hi - lo); }

    // On/off patterns. Triplet grids have 12 steps per bar, straight ones 16.
    const char* kTriplet[] = { "101100110110", "100100101100", "110100110101", "101010100111", "100110100110" };
    const char* kStraight[] = { "1010110010101100", "1001001010010010", "1101001011010000", "1011011010110100", "1000101010001011" };
}

void riddimize (juce::AudioProcessorValueTreeState& state, const SampleData& dna, juce::uint32 seed, const RiddimLocks& locks)
{
    juce::Random r ((juce::int64) seed * 7919 + 17);
    Setter s { state };

    const bool tonal = dna.pitched && dna.noise < 0.35f;
    const bool noisy = dna.noise > 0.6f;
    const bool percussive = dna.attackMs < 15.0f && dna.durationSeconds() < 0.6;
    const bool bright = dna.brightnessHz > 2000.0f;

    // ---- 01/02 engine
    if (! locks.engine)
    {
        int mode = noisy ? 0 : (percussive ? 2 : 3);
        if (tonal && r.nextFloat() < 0.2f) mode = 1;
        if (r.nextFloat() < 0.15f) mode = r.nextInt (4);
        s.set (ID::mode, (float) mode);

        const auto& hs = dna.hotspots;
        s.set (ID::scan, hs.empty() ? range (r, 0.1f, 0.8f) : juce::jlimit (0.0f, 1.0f, hs[(size_t) r.nextInt ((int) hs.size())] + range (r, -0.03f, 0.03f)));
        s.set (ID::copies, (float) pickWeighted<int> (r, { { 2, 1 }, { 3, 1 }, { 4, 4 }, { 6, 1 } }));
        s.set (ID::spread, range (r, 10.0f, 40.0f));
        s.set (ID::detune, range (r, 0.0f, 15.0f));
        s.set (ID::grain, range (r, 20.0f, 80.0f));
        s.set (ID::fm, range (r, 0.0f, noisy ? 0.25f : 0.5f));
        s.set (ID::ratio, pickWeighted<float> (r, { { 0.5f, 1 }, { 1.0f, 2 }, { 2.0f, 2 }, { 3.0f, 1 } }));
        s.set (ID::fold, range (r, 0.0f, 0.4f));
        if (mode == 3)
        {
            // values around the SQUARE 4 (12) Serum patch
            s.set (ID::fm, range (r, 0.35f, 0.85f));      // square -> sample PD
            s.set (ID::pdSine, range (r, 0.25f, 0.65f));  // sine -> square PD
            s.set (ID::ratio, pickWeighted<float> (r, { { 2.0f, 6 }, { 1.0f, 2 }, { 4.0f, 1 } }));
            s.set (ID::copies, pickWeighted<int> (r, { { 4, 2 }, { 6, 2 }, { 7, 3 } }));
            s.set (ID::detune, range (r, 4.0f, 18.0f));
        }
    }

    // ---- 03 sub (always clean & mono; only level / octave / shape move)
    if (! locks.sub)
    {
        s.set (ID::subLevel, range (r, -8.0f, -3.0f));
        s.set (ID::subOct, dna.rootHz > 200.0 ? -2.0f : -1.0f);
        s.set (ID::subShape, range (r, 0.0f, 0.2f));
        s.set (ID::subFollow, 1.0f);
    }

    // ---- 04 rhythm
    if (! locks.rhythm)
    {
        const int rate = pickWeighted<int> (r, { { 2, 4 }, { 3, 3 }, { 1, 1.5f }, { 4, 1.5f } });
        const bool triplet = rate == 2 || rate == 4;
        const int len = triplet ? 12 : (rate == 1 ? 8 : 16);
        const char* pat = triplet ? kTriplet[r.nextInt (5)] : kStraight[r.nextInt (5)];

        s.set (ID::rate, (float) rate);
        s.set (ID::length, (float) len);
        for (int i = 0; i < kMaxSteps; ++i)
        {
            const int src = i % (int) std::strlen (pat);
            bool on = i < len && pat[src] == '1';
            // leave space right before the snare (beats 2 and 4)
            const int beforeSnare1 = triplet ? 2 : (rate == 1 ? 1 : 3);
            const int beforeSnare2 = triplet ? 8 : (rate == 1 ? 5 : 11);
            if ((i == beforeSnare1 || i == beforeSnare2) && r.nextFloat() < 0.6f) on = false;
            if (i == 0) on = true;
            s.set (ID::stepOn (i), on ? 1.0f : 0.0f);
            s.set (ID::stepVal (i), i == 0 ? 1.0f : range (r, 0.4f, 1.0f));
        }
        s.set (ID::shape, (float) pickWeighted<int> (r, { { 4, 5 }, { 0, 3 }, { 1, 1.5f }, { 2, 1 }, { 3, 0.5f } }));
        s.set (ID::target, (float) pickWeighted<int> (r, { { 0, 4 }, { 1, 3 }, { 2, 2 }, { 3, 1 } }));
        s.set (ID::depth, range (r, 0.4f, 0.9f));
        s.set (ID::amtCut, range (r, 0.1f, 0.4f));
        s.set (ID::amtFm, range (r, 0.0f, 0.25f));
        s.set (ID::swing, range (r, 0.5f, 0.58f));
        s.set (ID::gate, range (r, 0.6f, 0.95f));
        s.set (ID::retrig, 1.0f);
    }

    // ---- 06 fx
    if (! locks.fx)
    {
        const int flt = pickWeighted<int> (r, { { 3, 4 }, { 0, 3 }, { 1, 3 } });
        s.set (ID::fltOn, 1.0f);
        s.set (ID::fltType, (float) flt);
        s.set (ID::fltKey, 1.0f);
        s.set (ID::fltCut, flt == 3 ? range (r, 880.0f, 3500.0f) : range (r, 400.0f, 3000.0f));
        s.set (ID::fltRes, range (r, 0.3f, 0.75f));
        s.set (ID::fltPost, r.nextFloat() < 0.3f ? 1.0f : 0.0f);

        s.set (ID::drvOn, 1.0f);
        s.set (ID::drvType, (float) pickWeighted<int> (r, { { 0, 5 }, { 1, 3 }, { 2, 2 } }));
        s.set (ID::drvAmt, bright ? range (r, 6.0f, 14.0f) : range (r, 14.0f, 28.0f));
        s.set (ID::drvHp, range (r, 90.0f, 160.0f));

        s.set (ID::flgOn, 1.0f);
        s.set (ID::flgTune, r.nextFloat() < 0.6f ? 1.0f : 0.0f);
        s.set (ID::flgTime, pickWeighted<float> (r, { { 16.6f, 2 }, { 10.0f, 2 }, { range (r, 2.0f, 14.0f), 2 } }));
        const float fb = range (r, 0.45f, bright ? 0.7f : 0.85f);
        s.set (ID::flgFb, r.nextFloat() < 0.7f ? -fb : fb);
        s.set (ID::flgMix, range (r, 0.3f, 0.7f));

        s.set (ID::chOn, 1.0f);
        s.set (ID::chDepth, range (r, 0.2f, 0.6f));
        s.set (ID::chMix, range (r, 0.2f, 0.6f));

        s.set (ID::ottOn, 1.0f);
        s.set (ID::ottDepth, range (r, 0.4f, 0.8f));
        s.set (ID::ottTime, range (r, 0.2f, 0.5f));

        s.set (ID::clipOn, 1.0f);
        s.set (ID::clipCeil, -0.3f);
        s.set (ID::eqFreq, range (r, 2000.0f, 3000.0f));
        s.set (ID::eqGain, range (r, -5.0f, -2.0f));
    }

    // macros back to neutral so the new patch is heard as generated
    for (auto* id : { ID::grit, ID::wub, ID::metal, ID::squash, ID::flow })
        s.set (id, 0.5f);
}
