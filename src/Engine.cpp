#include "Engine.h"
#include <algorithm>

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    scanS.prepare ((float) sr, 1.0f);
    fmS.prepare ((float) sr, 1.0f);
    foldS.prepare ((float) sr, 1.0f);
    held.reserve (128);
    reset();
}

void Engine::reset()
{
    held.clear();
    gateHeld = false;
    stage = Stage::Idle;
    noteEnv = stepEnv = 0.0f;
    stopGain = 1.0f;
    fillDown.fill (false);
    gunT = 10.0; bendT = 0.0; fillBend = 0.0f;
    restartNote();
}

void Engine::restartNote()
{
    beatsSinceNote = 0.0;
    scanTravel = 0.0;
    phase.fill (0.0);
    modPhase = 0.0;
    tunePhase = 0.0;
    sinePhase = 0.0;
    sqPhase = 0.0;
    subPhase = 0.0;
    rng.setSeed (1234); // same grain jitter on every note -> repeatable sound
    for (auto& stream : grains)
    {
        stream[0].active = false;
        stream[1].active = false;
    }
}

void Engine::noteOn (int n, float)
{
    if (n >= kFillBaseNote && n < kFillBaseNote + kNumFills) { setFill (n - kFillBaseNote, true); return; }
    held.erase (std::remove (held.begin(), held.end(), n), held.end());
    held.push_back (n);
    note = n;
    lastNoteNum.store (n);
    noteHz = juce::MidiMessage::getMidiNoteInHertz (n);
    gateHeld = true;
    stage = Stage::Attack;
    restartNote();
}

void Engine::noteOff (int n)
{
    if (n >= kFillBaseNote && n < kFillBaseNote + kNumFills) { setFill (n - kFillBaseNote, false); return; }
    held.erase (std::remove (held.begin(), held.end(), n), held.end());
    if (held.empty())
    {
        gateHeld = false;
        stage = Stage::Release;
    }
    else
    {
        note = held.back();
        noteHz = juce::MidiMessage::getMidiNoteInHertz (note);
    }
}

void Engine::pitchBend (int v) { bendSemis = (float) (v - 8192) / 8192.0f * wheelRange; }

void Engine::allNotesOff()
{
    held.clear();
    gateHeld = false;
    stage = Stage::Release;
    fillDown.fill (false);
}

void Engine::setFill (int f, bool down)
{
    if (f < 0 || f >= kNumFills) return;
    if (f == FillGunshot && down && ! fillDown[(size_t) f]) gunT = 0.0;
    if (f == FillBend && down) bendT = 0.0;
    fillDown[(size_t) f] = down;
}

static inline float stepShape (int shape, float frac) noexcept
{
    switch (shape)
    {
        case 0: return 1.0f - frac;                          // saw down
        case 1: return 1.0f;                                 // square
        case 2: return 1.0f - std::abs (2.0f * frac - 1.0f); // triangle
        case 3: return frac;                                 // ramp up
        default:                                             // DIP: LFO 1 of the Serum patch SQUARE 4 (12):
        {                                                    // jump up, linear fall to 0.5, then drop to 0
            static constexpr float xs[] { 0.0f, 0.0227f, 0.6425f, 0.8729f, 1.0f };
            static constexpr float ys[] { 0.0f, 1.0f, 0.5043f, 0.0045f, 0.0f };
            for (int i = 0; i < 4; ++i)
                if (frac <= xs[i + 1]) return ys[i] + (ys[i + 1] - ys[i]) * (frac - xs[i]) / (xs[i + 1] - xs[i]);
            return 1.0f;
        }
    }
}

// pos = normalised read position in the sample (already mapped into the region)
float Engine::renderGrain (const EngineParams& p, double freq, double pos, float fmAmt, int copies, int dir)
{
    if (sample == nullptr || sample->audio.size() < 4) return 0.0f;
    const auto& a = sample->audio;
    const double Ls = (double) a.size();
    const double rBase = freq / sample->rootHz * sample->sampleRate / sr;
    const int G = juce::jmax (16, (int) (p.grainMs * 0.001 * sr));
    const float modv = squareTable().read (0.0f, modPhase, 7);

    float sum = 0.0f;
    for (int k = 0; k < copies; ++k)
    {
        const float det = copies > 1 ? ((float) k / (float) (copies - 1) * 2.0f - 1.0f) * p.detune : 0.0f;
        const double rk = rBase * std::pow (2.0, det / 1200.0) * (1.0 + fmAmt * 0.5 * modv);
        for (int j = 0; j < 2; ++j)
        {
            auto& g = grains[(size_t) k][(size_t) j];
            if (! g.active || g.age >= g.len)
            {
                g.age = (! g.active && j == 1) ? G / 2 : 0;
                g.active = true;
                g.len = G;
                const double spreadOff = (double) k * p.spread / 90.0 * 0.05 * Ls;
                const double jitter = (rng.nextDouble() - 0.5) * 0.004 * Ls;
                g.pos = pos * (Ls - 1.0) + spreadOff + jitter;
                if (dir < 0) g.pos += G * rk;
            }
            double rp = std::fmod (g.pos, Ls);
            if (rp < 0) rp += Ls;
            const auto i0 = (size_t) rp;
            const auto i1 = (i0 + 1) % a.size();
            const float fr = (float) (rp - (double) i0);
            const float v = a[i0] + fr * (a[i1] - a[i0]);
            const float w = 0.5f - 0.5f * std::cos (2.0f * dsp::kPi * (float) g.age / (float) g.len);
            sum += v * w;
            g.pos += dir * rk;
            ++g.age;
        }
    }
    return 0.7f * sum / std::sqrt ((float) copies);
}

void Engine::render (const EngineParams& p, const HostTime& host, int hostOffset,
                     float* main, float* sub, float* cutoffMul, int start, int num)
{
    const double beatsPerSample = host.bpm / 60.0 / sr;
    const double stepLen = rateToBeats (p.rate);
    const int length = juce::jlimit (1, kMaxSteps, p.length);
    const float swing = juce::jlimit (0.5f, 0.75f, p.swing + (p.flow - 0.5f) * 0.1f);
    const float gateFrac = juce::jlimit (0.05f, 1.0f, p.gate * (0.7f + 0.6f * p.flow));
    const float depthEff = juce::jlimit (0.0f, 1.5f, p.depth * (0.5f + p.wub));
    const int copies = juce::jlimit (1, kMaxCopies, p.copies);
    const float subGain = p.subLevelDb <= -59.9f ? 0.0f : dsp::dbToGain (p.subLevelDb);
    const float msToSamples = 0.001f * (float) sr;
    const float stepUp = 1.0f / juce::jmax (1.0f, p.fadeIn * msToSamples);
    const float stepDown = 1.0f / juce::jmax (1.0f, p.fadeOut * msToSamples);
    const float atkInc = 1.0f / juce::jmax (1.0f, p.ampA * msToSamples);
    const float decInc = (1.0f - p.ampS) / juce::jmax (1.0f, p.ampD * msToSamples);
    const float relInc = 1.0f / juce::jmax (1.0f, p.ampR * msToSamples);
    const Wavetable& sq = squareTable();
    const int dir = fillDown[FillReverse] ? -1 : 1;

    float rs = juce::jlimit (0.0f, 1.0f, std::min (p.regStart, p.regEnd));
    float re = juce::jlimit (0.0f, 1.0f, std::max (p.regStart, p.regEnd));
    if (re - rs < 0.002f) re = juce::jmin (1.0f, rs + 0.002f);
    const float span = re - rs;
    const double regionSeconds = sample ? juce::jmax (0.01, span * sample->durationSeconds()) : 1.0;
    const double sampleRatio = std::exp2 (p.sampleSemis / 12.0);

    int stepIdx = 0;
    float lastPos = rs + span * p.scan;

    for (int i = start; i < start + num; ++i)
    {
        const bool sounding = gateHeld || noteEnv > 1.0e-4f;

        // ---- clock
        const double beat = (p.retrig || ! host.playing) ? beatsSinceNote
                                                         : host.ppq + (double) (hostOffset + i) * beatsPerSample;
        if (sounding) beatsSinceNote += beatsPerSample;

        const double pair = 2.0 * stepLen;
        const double pairIndex = std::floor (beat / pair);
        const double q = beat - pairIndex * pair;
        const double d1 = pair * swing;
        int inPair; double frac;
        if (q < d1) { inPair = 0; frac = q / d1; } else { inPair = 1; frac = (q - d1) / (pair - d1); }
        stepIdx = (int) (((int64_t) pairIndex * 2 + inPair) % length);
        if (stepIdx < 0) stepIdx += length;

        const bool on = p.stepOn[(size_t) stepIdx];
        const float m = on ? p.stepVal[(size_t) stepIdx] * stepShape (p.shape, (float) frac) : 0.0f;
        const bool stepOpen = on && frac < gateFrac;

        // ---- fills
        const double dt = 1.0 / sr;
        float gunPitch = 0.0f, gunFm = 0.0f;
        bool gunActive = false;
        if (gunT < 0.25)
        {
            gunPitch = 24.0f * std::exp ((float) (-gunT / 0.025));
            gunFm = 0.6f * std::exp ((float) (-gunT / 0.05));
            gunActive = gunT < 0.18;
            gunT += dt;
        }
        if (fillDown[FillBend])
        {
            bendT += dt;
            fillBend = -12.0f * (float) juce::jmin (1.0, bendT * host.bpm / 60.0);
        }
        else fillBend *= 0.999f;
        stopGain += ((fillDown[FillStop] ? 0.0f : 1.0f) - stopGain) * 0.01f;

        // ---- note ADSR
        switch (stage)
        {
            case Stage::Attack:  noteEnv += atkInc; if (noteEnv >= 1.0f) { noteEnv = 1.0f; stage = Stage::Decay; } break;
            case Stage::Decay:   noteEnv -= decInc; if (noteEnv <= p.ampS) { noteEnv = p.ampS; stage = Stage::Sustain; } break;
            case Stage::Sustain: noteEnv = p.ampS; break;
            case Stage::Release: noteEnv -= relInc; if (noteEnv <= 0.0f) { noteEnv = 0.0f; stage = Stage::Idle; } break;
            case Stage::Idle:    noteEnv = 0.0f; break;
        }
        const float level = gunActive ? 1.0f : noteEnv;

        // ---- step gate with fade in / fade out
        const bool open = stepOpen || gunActive;
        stepEnv = open ? juce::jmin (1.0f, stepEnv + stepUp) : juce::jmax (0.0f, stepEnv - stepDown);

        // ---- modulation routing
        float scanT = p.scan, fmT = p.fm, foldT = p.fold, cutOct = 0.0f, volMod = 1.0f;
        switch (p.target)
        {
            case 0: scanT += m * depthEff * 0.5f; break;
            case 1: cutOct += m * depthEff * 4.0f; break;
            case 2: fmT += m * depthEff; break;
            case 3: foldT += m * depthEff; break;
            default: volMod = on ? juce::jlimit (0.0f, 1.0f, m * 0.8f + 0.2f) : 1.0f; break;
        }
        if (p.target != 1) cutOct += m * p.amtCut * 3.0f;
        if (p.target != 2) fmT += m * p.amtFm;
        fmT += gunFm;

        // ---- position inside the region (+ optional playback through it)
        if (sounding) scanTravel += p.playSpeed * dt / regionSeconds;
        double u = scanS.next (scanT) + scanTravel;
        if (std::abs (p.playSpeed) > 0.005f) u -= std::floor (u);
        else u = juce::jlimit (0.0, 1.0, u);
        double pos = rs + span * u;
        if (dir < 0) pos = rs + re - pos;
        lastPos = (float) pos;

        const float fmAmt = fmS.next (juce::jlimit (0.0f, 1.5f, fmT));
        const float foldAmt = foldS.next (juce::jlimit (0.0f, 1.5f, foldT));
        cutoffMul[i] = std::exp2 (cutOct);

        // ---- oscillators (sample tuning applies to the sample voice only)
        // TUNE MODE: PITCH transposes the sample, FM keeps its pitch and uses the tuning
        // as the ratio of a sine modulator, SWITCH alternates the two on every step.
        const bool tuneFm = p.tuneMode == 1 || (p.tuneMode == 2 && (stepIdx & 1));
        const double bendRatio = std::exp2 ((bendSemis + fillBend + gunPitch) / 12.0);
        const double freq = noteHz * (tuneFm ? 1.0 : sampleRatio) * bendRatio;
        float tuneMod = 0.0f;
        if (tuneFm)
        {
            tunePhase += noteHz * sampleRatio * bendRatio / sr;
            tunePhase -= std::floor (tunePhase);
            tuneMod = std::sin (2.0f * dsp::kPi * (float) tunePhase);
        }
        modPhase += freq * p.ratio / sr;
        modPhase -= std::floor (modPhase);

        float y = 0.0f;
        if (sample != nullptr)
        {
            if (p.mode == 1) // RESYNTH x4
            {
                const auto& tbl = sample->frames;
                const float frame = (float) pos * (float) (tbl.getNumFrames() - 1);
                const int lvl = Wavetable::levelFor (freq * (1.0 + p.detune / 1200.0) * (1.0 + fmAmt), sr);
                const float modv = sq.read (0.0f, modPhase, 7);
                for (int k = 0; k < copies; ++k)
                {
                    const float det = copies > 1 ? ((float) k / (float) (copies - 1) * 2.0f - 1.0f) * p.detune : 0.0f;
                    phase[(size_t) k] += dir * freq * std::exp2 (det / 1200.0) / sr;
                    const double off = p.spread / 360.0 * k;
                    y += tbl.read (frame, phase[(size_t) k] + off + fmAmt * 0.3 * modv + 0.35 * tuneMod, lvl);
                }
                y /= std::sqrt ((float) copies);
            }
            else if (p.mode == 3) // PD CHAIN: silent sine -> PD of a silent square -> PD of the sample
            {
                sinePhase += freq / sr;
                sinePhase -= std::floor (sinePhase);
                sqPhase += freq * p.ratio / sr;
                sqPhase -= std::floor (sqPhase);
                const float sine = std::sin (2.0f * dsp::kPi * (float) sinePhase);
                const float sqv = sq.read (0.0f, sqPhase + 0.5 * p.pdSine * sine, Wavetable::levelFor (freq * p.ratio * 6.0, sr));
                const auto& tbl = sample->frames;
                const float frame = (float) pos * (float) (tbl.getNumFrames() - 1);
                const double pd = 0.6 * fmAmt * sqv;
                const int lvl = Wavetable::levelFor (freq * (1.0 + p.detune / 1200.0) * (1.0 + 6.0 * fmAmt), sr);
                for (int k = 0; k < copies; ++k)
                {
                    const float det = copies > 1 ? ((float) k / (float) (copies - 1) * 2.0f - 1.0f) * p.detune : 0.0f;
                    phase[(size_t) k] += dir * freq * std::exp2 (det / 1200.0) / sr;
                    const double off = p.spread / 360.0 * k;
                    y += tbl.read (frame, phase[(size_t) k] + off + pd + 0.35 * tuneMod, lvl);
                }
                y /= std::sqrt ((float) copies);
            }
            else if (p.mode == 0) // GRAIN
            {
                y = renderGrain (p, freq * (1.0 + 0.35 * tuneMod), pos, fmAmt, copies, dir);
            }
            else // FM SOURCE: the sample modulates a square carrier
            {
                const float g = renderGrain (p, freq * p.ratio * 0.5, pos, 0.0f, 1, dir);
                const int lvl = Wavetable::levelFor (freq * (1.0 + 3.0 * fmAmt), sr);
                for (int k = 0; k < copies; ++k)
                {
                    const float det = copies > 1 ? ((float) k / (float) (copies - 1) * 2.0f - 1.0f) * p.detune : 0.0f;
                    phase[(size_t) k] += freq * std::exp2 (det / 1200.0) / sr;
                    const double off = p.spread / 360.0 * k;
                    y += sq.read (0.0f, phase[(size_t) k] + off + fmAmt * 1.5 * g + 0.35 * tuneMod, lvl);
                }
                y /= std::sqrt ((float) copies) * 1.4f;
            }
        }
        for (auto& ph : phase) ph -= std::floor (ph);

        if (foldAmt > 0.001f)
        {
            const float g = 1.0f + foldAmt * 4.0f;
            y = std::sin (0.5f * dsp::kPi * g * juce::jlimit (-2.0f, 2.0f, y));
        }

        main[i] = y * stepEnv * level * volMod * stopGain;

        // ---- sub: fixed register. Only the pitch class of the played note matters,
        // so playing an octave up or down changes the sample voice but not the sub.
        // OCTAVE picks the register: -2 = C0-B0, -1 = C1-B1 (default), 0 = C2-B2.
        const double subBase = 32.703195662574829 * std::exp2 ((double) p.subOct + 1.0);
        const double subFreq = subBase * std::exp2 ((double) (note % 12) / 12.0 + (bendSemis + fillBend) / 12.0);
        subPhase += subFreq / sr;
        subPhase -= std::floor (subPhase);
        const float sine = std::sin (2.0f * dsp::kPi * (float) subPhase);
        const float tri90 = 1.0f - 4.0f * std::abs ((float) (subPhase + 0.25 - std::floor (subPhase + 0.25)) - 0.5f);
        const float subEnv = p.subFollow ? stepEnv * level : level;
        sub[i] = (sine + p.subShape * (tri90 - sine)) * subEnv * subGain * stopGain;
    }

    uiStep.store (stepIdx);
    uiScan.store (lastPos);
}
