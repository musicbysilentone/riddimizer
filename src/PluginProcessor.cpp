#include "PluginProcessor.h"
#include "PluginEditor.h"

// Transparent below -2 dBFS, then bends smoothly into a 0 dBFS ceiling.
static inline float softLimit (float x) noexcept
{
    constexpr float knee = 0.8f;
    const float a = std::abs (x);
    if (a <= knee) return x;
    const float y = knee + (1.0f - knee) * std::tanh ((a - knee) / (1.0f - knee));
    return x < 0.0f ? -y : y;
}

namespace
{
    constexpr float kLevelTargetDb = -16.0f;   // RMS target for level match
}

RiddimProcessor::RiddimProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RIDDIMIZER", createParameterLayout())
{
    auto s = SampleData::createBuiltIn();
    uiSample = s;
    pending = s;
    startTimerHz (10);
}

RiddimProcessor::~RiddimProcessor() { stopTimer(); }

bool RiddimProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void RiddimProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    engine.prepare (sr, kChunk);
    fx.prepare (sr, kChunk);
    mdist.prepare (sr, kChunk);
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) kChunk, 2 };
    mainHp.prepare (spec);
    mainHp.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
    mainHpFreq = -1.0f;
    work.setSize (5, kChunk);
    appliedLevelDb = learnedDb.load();
}

//==============================================================================
void RiddimProcessor::readParams (EngineParams& e, FxParams& f, OutParams& o) const
{
    const float grit = pf (ID::grit), metal = pf (ID::metal), squash = pf (ID::squash);

    e.mode = (int) pf (ID::mode);
    e.scan = pf (ID::scan);
    e.copies = (int) pf (ID::copies);
    e.spread = pf (ID::spread);
    e.detune = pf (ID::detune);
    e.grainMs = pf (ID::grain);
    e.fm = juce::jlimit (0.0f, 1.5f, pf (ID::fm) + (grit - 0.5f) * 0.4f);
    e.ratio = pf (ID::ratio);
    e.fold = pf (ID::fold);
    e.pdSine = pf (ID::pdSine);
    e.regStart = pf (ID::regStart);
    e.regEnd = pf (ID::regEnd);
    e.playSpeed = pf (ID::playSpeed);
    e.sampleSemis = 12.0f * pf (ID::smpOct) + pf (ID::smpSemi) + pf (ID::smpFine) * 0.01f;
    e.tuneMode = (int) pf (ID::tuneMode);
    e.ampA = pf (ID::ampA);
    e.ampD = pf (ID::ampD);
    e.ampS = pf (ID::ampS);
    e.ampR = pf (ID::ampR);
    e.fadeIn = pf (ID::fadeIn);
    e.fadeOut = pf (ID::fadeOut);
    e.subLevelDb = pf (ID::subLevel);
    e.subOct = (int) pf (ID::subOct);
    e.subShape = pf (ID::subShape);
    e.subFollow = pf (ID::subFollow) > 0.5f;
    e.rate = (int) pf (ID::rate);
    e.length = (int) pf (ID::length);
    e.swing = pf (ID::swing);
    e.gate = pf (ID::gate);
    e.shape = (int) pf (ID::shape);
    e.target = (int) pf (ID::target);
    e.depth = pf (ID::depth);
    e.amtCut = pf (ID::amtCut);
    e.amtFm = pf (ID::amtFm);
    e.retrig = pf (ID::retrig) > 0.5f;
    for (int i = 0; i < kMaxSteps; ++i)
    {
        e.stepOn[(size_t) i] = pf (ID::stepOn (i)) > 0.5f;
        e.stepVal[(size_t) i] = pf (ID::stepVal (i));
    }
    e.wub = pf (ID::wub);
    e.flow = pf (ID::flow);

    f.fltOn = pf (ID::fltOn) > 0.5f;
    f.fltType = (int) pf (ID::fltType);
    f.fltCut = pf (ID::fltCut);
    f.fltRes = juce::jlimit (0.0f, 1.0f, pf (ID::fltRes) + (f.fltType == 3 ? (metal - 0.5f) * 0.4f : 0.0f));
    f.fltKey = pf (ID::fltKey) > 0.5f;
    f.fltPost = pf (ID::fltPost) > 0.5f;
    f.drvOn = pf (ID::drvOn) > 0.5f;
    f.drvType = (int) pf (ID::drvType);
    f.drvDb = juce::jlimit (0.0f, 48.0f, pf (ID::drvAmt) + (grit - 0.5f) * 24.0f);
    f.drvHp = pf (ID::drvHp);
    f.flgOn = pf (ID::flgOn) > 0.5f;
    f.flgTimeMs = pf (ID::flgTime);
    f.flgFb = juce::jlimit (-0.97f, 0.97f, pf (ID::flgFb) * (0.6f + 0.8f * metal));
    f.flgMix = juce::jlimit (0.0f, 1.0f, pf (ID::flgMix) * (0.5f + metal));
    f.flgTune = pf (ID::flgTune) > 0.5f;
    f.chOn = pf (ID::chOn) > 0.5f;
    f.chDepth = pf (ID::chDepth);
    f.chMix = pf (ID::chMix);
    f.ottOn = pf (ID::ottOn) > 0.5f;
    f.ottDepth = juce::jlimit (0.0f, 1.0f, pf (ID::ottDepth) + (squash - 0.5f));
    f.ottTime = pf (ID::ottTime);
    f.clipOn = pf (ID::clipOn) > 0.5f;
    f.clipCeilDb = pf (ID::clipCeil);
    f.eqFreq = pf (ID::eqFreq);
    f.eqGainDb = pf (ID::eqGain);
    f.noteHz = engine.currentNoteHz() * (e.tuneMode == 0 ? std::exp2 (e.sampleSemis / 12.0f) : 1.0f);

    o.xover = pf (ID::xover);
    o.outDb = pf (ID::outGain);
    o.autoLvl = pf (ID::autoLevel) > 0.5f;
    const bool mainMute = pf (ID::mainMute) > 0.5f, mainSolo = pf (ID::mainSolo) > 0.5f;
    const bool subMute = pf (ID::subMute) > 0.5f, subSolo = pf (ID::subSolo) > 0.5f;
    const bool anySolo = mainSolo || subSolo;
    o.mainOn = ! mainMute && (! anySolo || mainSolo);
    o.subOn = ! subMute && (! anySolo || subSolo);
    o.mdOn = pf (ID::mdOn) > 0.5f;
    o.mdType = (int) pf (ID::mdType);
    o.mdDrive = pf (ID::mdDrive);
    o.mdTone = pf (ID::mdTone);
    o.mdMix = pf (ID::mdMix);
}

void RiddimProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // pick up a freshly analysed sample
    {
        const juce::SpinLock::ScopedTryLockType tl (swapLock);
        if (tl.isLocked() && pending != nullptr && retired == nullptr)
        {
            retired = std::move (current);
            current = std::move (pending);
            pending = nullptr;
            engine.setSample (current.get());
        }
    }

    // GUI fill buttons
    const int gf = guiFills.load();
    if (gf != appliedGuiFills)
    {
        for (int f = 0; f < kNumFills; ++f)
            if (((gf ^ appliedGuiFills) >> f) & 1) engine.setFill (f, (gf >> f) & 1);
        appliedGuiFills = gf;
    }

    EngineParams ep; FxParams fp; OutParams op;
    readParams (ep, fp, op);

    HostTime ht;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) ht.bpm = *b;
            if (auto q = pos->getPpqPosition()) ht.ppq = *q;
            ht.playing = pos->getIsPlaying();
        }
    ht.bpm = juce::jlimit (40.0, 300.0, ht.bpm);
    lastBpm.store (ht.bpm);

    if (std::abs (op.xover - mainHpFreq) > 0.1f) { mainHp.setCutoffFrequency (op.xover); mainHpFreq = op.xover; }

    const int total = buffer.getNumSamples();
    const int nCh = buffer.getNumChannels();
    auto midiIt = midi.cbegin();
    const float outGain = dsp::dbToGain (op.outDb);
    const float levelSmooth = 1.0f - std::exp (-1.0f / (0.05f * (float) sr));
    const float levelTarget = op.autoLvl ? learnedDb.load() : 0.0f;
    const float mainG = op.mainOn ? 1.0f : 0.0f, subG = op.subOn ? 1.0f : 0.0f;
    if (! engine.isSounding()) appliedLevelDb = levelTarget; // new level lands between notes, never mid-note
    float pk[2] { 0.0f, 0.0f };

    for (int chunkStart = 0; chunkStart < total; chunkStart += kChunk)
    {
        const int n = std::min (kChunk, total - chunkStart);
        float* mainP = work.getWritePointer (0);
        float* subP  = work.getWritePointer (1);
        float* cutP  = work.getWritePointer (2);
        float* L = work.getWritePointer (3);
        float* R = work.getWritePointer (4);

        int pos = 0;
        while (pos < n)
        {
            int next = n;
            while (midiIt != midi.cend())
            {
                const auto meta = *midiIt;
                const int at = meta.samplePosition - chunkStart;
                if (at > pos) { next = std::min (n, at); break; }
                const auto msg = meta.getMessage();
                if (msg.isNoteOn()) engine.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
                else if (msg.isNoteOff()) engine.noteOff (msg.getNoteNumber());
                else if (msg.isPitchWheel()) engine.pitchBend (msg.getPitchWheelValue());
                else if (msg.isAllNotesOff() || msg.isAllSoundOff()) engine.allNotesOff();
                ++midiIt;
            }
            if (next > pos) engine.render (ep, ht, chunkStart, mainP, subP, cutP, pos, next - pos);
            pos = next;
        }

        fx.process (fp, mainP, cutP, L, R, n);

        for (int i = 0; i < n; ++i)
        {
            L[i] = mainHp.processSample (0, L[i]) * mainG + subP[i] * subG;
            R[i] = mainHp.processSample (1, R[i]) * mainG + subP[i] * subG;
        }
        if (op.mdOn) mdist.process (L, R, n, op.mdType, op.mdDrive, op.mdTone, op.mdMix);

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];

            appliedLevelDb += levelSmooth * (levelTarget - appliedLevelDb);

            const float g = outGain * dsp::dbToGain (appliedLevelDb);
            l = softLimit (l * g);
            r = softLimit (r * g);
            pk[0] = std::max (pk[0], std::abs (l));
            pk[1] = std::max (pk[1], std::abs (r));

            if (nCh >= 2)
            {
                buffer.setSample (0, chunkStart + i, l);
                buffer.setSample (1, chunkStart + i, r);
            }
            else if (nCh == 1) buffer.setSample (0, chunkStart + i, 0.5f * (l + r));
        }
    }
    for (int c = 2; c < nCh; ++c) buffer.clear (c, 0, total);

    for (int c = 0; c < 2; ++c)
        peak[(size_t) c].store (std::max (pk[c], peak[(size_t) c].load() * 0.9f));
}

//==============================================================================
juce::String RiddimProcessor::renderName (int what)
{
    static const char* names[] { "GUNSHOT", "STOP", "REVERSE", "BEND", "LOOP" };
    return names[juce::jlimit (0, 4, what)];
}

juce::AudioBuffer<float> RiddimProcessor::renderOffline (int what, bool applyOutputGain)
{
    auto smp = uiSample;
    if (smp == nullptr) return juce::AudioBuffer<float> (2, 0);
    const double rsr = sr > 0.0 ? sr : 48000.0;
    const double bpm = lastBpm.load();
    const int noteNum = engine.lastNote();

    EngineParams ep; FxParams fp; OutParams op;
    readParams (ep, fp, op);
    ep.retrig = true;
    fp.noteHz = (float) juce::MidiMessage::getMidiNoteInHertz (noteNum) * std::exp2 (ep.sampleSemis / 12.0f);

    double beats = 4.0;
    if (what == FillGunshot) beats = 1.0;
    else if (what == FillStop) beats = 2.0;
    else if (what == 4) beats = juce::jmax (1.0, std::ceil (ep.length * rateToBeats (ep.rate) - 1.0e-6));
    const int noteSamples = (int) (beats * 60.0 / bpm * rsr);
    const int tail = (int) (rsr * (ep.ampR * 0.001 + 0.15));
    const int total = noteSamples + tail;

    Engine e; FxChain f; MasterDist md;
    juce::dsp::LinkwitzRileyFilter<float> hp;
    e.prepare (rsr, kChunk); f.prepare (rsr, kChunk); md.prepare (rsr, kChunk);
    juce::dsp::ProcessSpec spec { rsr, (juce::uint32) kChunk, 2 };
    hp.prepare (spec); hp.setType (juce::dsp::LinkwitzRileyFilterType::highpass); hp.setCutoffFrequency (op.xover);
    e.setSample (smp.get());

    HostTime ht; ht.bpm = bpm; ht.playing = false;
    juce::AudioBuffer<float> out (2, total), w (5, kChunk);
    const float g = applyOutputGain ? dsp::dbToGain (op.outDb + (op.autoLvl ? learnedDb.load() : 0.0f)) : 1.0f;

    e.noteOn (noteNum, 1.0f);
    if (what >= 0 && what < kNumFills && what != FillStop) e.setFill (what, true);

    for (int pos = 0; pos < total; pos += kChunk)
    {
        const int n = std::min (kChunk, total - pos);
        if (pos <= noteSamples && pos + n > noteSamples)
        {
            // split exactly at note-off
            const int a = noteSamples - pos;
            if (a > 0) e.render (ep, ht, 0, w.getWritePointer (0), w.getWritePointer (1), w.getWritePointer (2), 0, a);
            e.noteOff (noteNum);
            for (int fl = 0; fl < kNumFills; ++fl) e.setFill (fl, false);
            e.render (ep, ht, 0, w.getWritePointer (0), w.getWritePointer (1), w.getWritePointer (2), a, n - a);
        }
        else
        {
            if (what == FillStop && pos >= noteSamples / 2) e.setFill (FillStop, true);
            e.render (ep, ht, 0, w.getWritePointer (0), w.getWritePointer (1), w.getWritePointer (2), 0, n);
        }
        float* L = w.getWritePointer (3);
        float* R = w.getWritePointer (4);
        f.process (fp, w.getReadPointer (0), w.getReadPointer (2), L, R, n);
        const float* sub = w.getReadPointer (1);
        for (int i = 0; i < n; ++i)
        {
            L[i] = hp.processSample (0, L[i]) * (op.mainOn ? 1.0f : 0.0f) + sub[i] * (op.subOn ? 1.0f : 0.0f);
            R[i] = hp.processSample (1, R[i]) * (op.mainOn ? 1.0f : 0.0f) + sub[i] * (op.subOn ? 1.0f : 0.0f);
        }
        if (op.mdOn) md.process (L, R, n, op.mdType, op.mdDrive, op.mdTone, op.mdMix);
        for (int i = 0; i < n; ++i)
        {
            out.setSample (0, pos + i, applyOutputGain ? softLimit (L[i] * g) : L[i]);
            out.setSample (1, pos + i, applyOutputGain ? softLimit (R[i] * g) : R[i]);
        }
    }

    return out;
}

void RiddimProcessor::updateLevelMatchNow()
{
    learning.store (true);
    sendChangeMessage();
    auto b = renderOffline (4, false);
    const int n = b.getNumSamples();
    if (n > 0)
    {
        double e = 0.0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < n; ++i) e += (double) b.getSample (c, i) * b.getSample (c, i);
        const double rmsDb = 10.0 * std::log10 (e / (b.getNumChannels() * (double) n) + 1.0e-12);
        learnedDb.store (rmsDb < -70.0 ? 0.0f : juce::jlimit (-18.0f, 12.0f, kLevelTargetDb - (float) rmsDb));
    }
    learning.store (false);
    sendChangeMessage();
}

juce::File RiddimProcessor::renderToWav (int what)
{
    auto out = renderOffline (what, true);
    const int total = out.getNumSamples();
    if (total == 0) return {};
    const double rsr = sr > 0.0 ? sr : 48000.0;
    const double bpm = lastBpm.load();
    const int noteNum = engine.lastNote();
    auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("RIDDIMIZER").getChildFile ("Renders");
    dir.createDirectory();
    auto noteName = juce::MidiMessage::getMidiNoteName (noteNum, true, true, 3).replace ("#", "s");
    auto file = dir.getChildFile ("RIDDIMIZER " + renderName (what) + " " + noteName + " "
                                  + juce::String (juce::roundToInt (bpm)) + "bpm seed" + juce::String (seed).paddedLeft ('0', 4) + ".wav")
                   .getNonexistentSibling (false);

    juce::WavAudioFormat wav;
    if (auto os = file.createOutputStream())
    {
        std::unique_ptr<juce::AudioFormatWriter> wr (wav.createWriterFor (os.get(), rsr, 2, 24, {}, 0));
        if (wr != nullptr)
        {
            os.release();
            wr->writeFromAudioSampleBuffer (out, 0, total);
            return file;
        }
    }
    return {};
}

//==============================================================================
void RiddimProcessor::pushToAudio (std::shared_ptr<const SampleData> s)
{
    uiSample = s;
    {
        const juce::SpinLock::ScopedLockType sl (swapLock);
        pending = std::move (s);
    }
    relearnLevel();
}

// Sum of every parameter that changes the sound (not mute/solo/output/level match itself).
double RiddimProcessor::soundParamHash() const
{
    double h = 0.0; int i = 1;
    for (auto* prm : getParameters())
    {
        if (auto* wp = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
        {
            const auto& id = wp->paramID;
            if (id == ID::outGain || id == ID::autoLevel || id == ID::mainMute || id == ID::mainSolo
                || id == ID::subMute || id == ID::subSolo) continue;
        }
        h += prm->getValue() * (double) (i++ % 97 + 1) * 1.000173;
    }
    return h;
}

void RiddimProcessor::timerCallback()
{
    // re-measure the level shortly after the sound stops changing (offline, applied between notes)
    const double h = soundParamHash();
    if (std::abs (h - lastParamHash) > 1.0e-9) { lastParamHash = h; paramsStableTicks = 0; }
    else if (++paramsStableTicks == 3) relearn.store (true);
    if (relearn.exchange (false)) updateLevelMatchNow();

    std::shared_ptr<const SampleData> toFree;
    {
        const juce::SpinLock::ScopedLockType sl (swapLock);
        toFree = std::move (retired);
        retired = nullptr;
    }
    // freed here on the message thread
}

void RiddimProcessor::loadSampleAsync (const juce::File& f)
{
    analysing = true;
    sendChangeMessage();
    juce::WeakReference<RiddimProcessor> weak (this);
    juce::Thread::launch ([weak, f]
    {
        juce::String err;
        auto s = SampleData::fromFile (f, err);
        juce::MessageManager::callAsync ([weak, s, err]
        {
            if (auto* p = weak.get())
            {
                p->analysing = false;
                p->lastError = err;
                if (s != nullptr) p->pushToAudio (s);
                p->sendChangeMessage();
            }
        });
    });
}

bool RiddimProcessor::loadSampleSync (const juce::File& f)
{
    juce::String err;
    auto s = SampleData::fromFile (f, err);
    lastError = err;
    if (s == nullptr) return false;
    pushToAudio (s);
    return true;
}

static juce::Array<juce::File> audioFilesNextTo (const juce::File& f)
{
    auto files = f.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    return files;
}

void RiddimProcessor::browseSample (int delta)
{
    if (uiSample == nullptr || ! uiSample->file.existsAsFile()) return;
    auto files = audioFilesNextTo (uiSample->file);
    if (files.isEmpty()) return;
    int idx = files.indexOf (uiSample->file);
    if (idx < 0) idx = 0;
    idx = ((idx + delta) % files.size() + files.size()) % files.size();
    loadSampleAsync (files[idx]);
}

juce::String RiddimProcessor::getFolderPosition() const
{
    if (uiSample == nullptr || ! uiSample->file.existsAsFile()) return {};
    auto files = audioFilesNextTo (uiSample->file);
    const int idx = files.indexOf (uiSample->file);
    return idx < 0 ? juce::String() : juce::String (idx + 1) + "/" + juce::String (files.size());
}

//==============================================================================
void RiddimProcessor::riddimizeNow()
{
    if (uiSample == nullptr) return;
    if (history.empty()) { history.push_back (apvts.copyState()); historyPos = 0; }
    seed = seed * 1664525u + 1013904223u;
    seed = (seed >> 8) % 10000u;
    riddimize (apvts, *uiSample, seed, locks);
    auto snap = apvts.copyState();
    snap.setProperty ("seed", (int) seed, nullptr);
    history.resize ((size_t) historyPos + 1);
    history.push_back (snap);
    if (history.size() > 64) history.erase (history.begin());
    historyPos = (int) history.size() - 1;
    relearnLevel();
    sendChangeMessage();
}

void RiddimProcessor::historyStep (int delta)
{
    if (history.empty()) return;
    const int np = juce::jlimit (0, (int) history.size() - 1, historyPos + delta);
    if (np == historyPos) return;
    historyPos = np;
    auto t = history[(size_t) np].createCopy();
    if (t.hasProperty ("seed")) seed = (juce::uint32) (int) t.getProperty ("seed");
    apvts.replaceState (t);
    relearnLevel();
    sendChangeMessage();
}

juce::String RiddimProcessor::getPatchName() const
{
    const auto nm = uiSample ? uiSample->name : juce::String ("-");
    return nm + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + "seed " + juce::String (seed).paddedLeft ('0', 4);
}

void RiddimProcessor::selectAB (int slot)
{
    if (slot == abSlot) return;
    abSlots[(size_t) abSlot] = apvts.copyState();
    if (! abSlots[(size_t) slot].isValid()) abSlots[(size_t) slot] = apvts.copyState();
    apvts.replaceState (abSlots[(size_t) slot].createCopy());
    abSlot = slot;
    relearnLevel();
    sendChangeMessage();
}

void RiddimProcessor::setGuiFill (int fill, bool down)
{
    int v = guiFills.load();
    v = down ? (v | (1 << fill)) : (v & ~(1 << fill));
    guiFills.store (v);
}

//==============================================================================
void RiddimProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState();
    juce::ValueTree extra ("RIDDIM");
    extra.setProperty ("seed", (int) seed, nullptr);
    extra.setProperty ("levelDb", learnedDb.load(), nullptr);
    extra.setProperty ("lockEngine", locks.engine, nullptr);
    extra.setProperty ("lockSub", locks.sub, nullptr);
    extra.setProperty ("lockRhythm", locks.rhythm, nullptr);
    extra.setProperty ("lockFx", locks.fx, nullptr);
    if (uiSample && uiSample->file != juce::File())
    {
        extra.setProperty ("samplePath", uiSample->file.getFullPathName(), nullptr);
        // embed short samples so projects survive moving between machines
        if (uiSample->durationSeconds() <= 10.0)
        {
            juce::MemoryBlock mb (uiSample->audio.size() * sizeof (juce::int16));
            auto* d = static_cast<juce::int16*> (mb.getData());
            for (size_t i = 0; i < uiSample->audio.size(); ++i)
                d[i] = (juce::int16) juce::jlimit (-32767.0f, 32767.0f, uiSample->audio[i] * 32767.0f);
            extra.setProperty ("sampleData", mb.toBase64Encoding(), nullptr);
            extra.setProperty ("sampleRate", uiSample->sampleRate, nullptr);
            extra.setProperty ("sampleName", uiSample->name, nullptr);
        }
    }
    st.removeChild (st.getChildWithName ("RIDDIM"), nullptr);
    st.appendChild (extra, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void RiddimProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto st = juce::ValueTree::fromXml (*xml);
    if (! st.isValid()) return;

    auto extra = st.getChildWithName ("RIDDIM");
    st.removeChild (extra, nullptr);
    apvts.replaceState (st);

    if (extra.isValid())
    {
        seed = (juce::uint32) (int) extra.getProperty ("seed", 427);
        locks.engine = extra.getProperty ("lockEngine", false);
        locks.sub = extra.getProperty ("lockSub", false);
        locks.rhythm = extra.getProperty ("lockRhythm", false);
        locks.fx = extra.getProperty ("lockFx", false);

        const juce::File path (extra.getProperty ("samplePath").toString());
        if (extra.hasProperty ("sampleData"))
        {
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding (extra.getProperty ("sampleData").toString()))
            {
                const auto n = mb.getSize() / sizeof (juce::int16);
                std::vector<float> a (n);
                auto* d = static_cast<const juce::int16*> (mb.getData());
                for (size_t i = 0; i < n; ++i) a[i] = d[i] / 32767.0f;
                auto s = SampleData::fromAudio (std::move (a), (double) extra.getProperty ("sampleRate", 48000.0),
                                                extra.getProperty ("sampleName", "sample").toString());
                s->file = path;
                pushToAudio (s);
            }
        }
        else if (path.existsAsFile())
        {
            loadSampleSync (path);
        }

        // a saved project keeps its learned level, so it sounds the same when reopened
        if (extra.hasProperty ("levelDb"))
        {
            learnedDb.store ((float) extra.getProperty ("levelDb"));
            relearn.store (false);
            learning.store (false);
        }
    }
    sendChangeMessage();
}

juce::AudioProcessorEditor* RiddimProcessor::createEditor() { return new RiddimEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RiddimProcessor(); }
