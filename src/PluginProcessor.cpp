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
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) kChunk, 2 };
    mainHp.prepare (spec);
    mainHp.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
    mainHpFreq = -1.0f;
    work.setSize (5, kChunk);
    rmsState = 0.0f;
}

//==============================================================================
void RiddimProcessor::readParams (EngineParams& e, FxParams& f, float& xover, float& outDb, bool& autoLvl) const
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
    f.noteHz = engine.currentNoteHz();

    xover = pf (ID::xover);
    outDb = pf (ID::outGain);
    autoLvl = pf (ID::autoLevel) > 0.5f;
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

    EngineParams ep; FxParams fp; float xover, outDb; bool autoLvl;
    readParams (ep, fp, xover, outDb, autoLvl);

    HostTime ht;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) ht.bpm = *b;
            if (auto q = pos->getPpqPosition()) ht.ppq = *q;
            ht.playing = pos->getIsPlaying();
        }
    ht.bpm = juce::jlimit (40.0, 300.0, ht.bpm);

    if (std::abs (xover - mainHpFreq) > 0.1f) { mainHp.setCutoffFrequency (xover); mainHpFreq = xover; }

    const int total = buffer.getNumSamples();
    const int nCh = buffer.getNumChannels();
    auto midiIt = midi.cbegin();
    const float outGain = dsp::dbToGain (outDb);
    const float rmsCoef = std::exp (-1.0f / (0.3f * (float) sr));
    const float agCoef = std::exp (-1.0f / (0.5f * (float) sr));
    const float agFast = std::exp (-1.0f / (0.03f * (float) sr));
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
            float l = mainHp.processSample (0, L[i]) + subP[i];
            float r = mainHp.processSample (1, R[i]) + subP[i];

            const float e = 0.5f * (l * l + r * r);
            rmsState = e + rmsCoef * (rmsState - e);
            if (autoLvl)
            {
                const float rmsDb = 10.0f * std::log10 (rmsState + 1.0e-12f);
                if (rmsDb > -50.0f)
                {
                    const float target = juce::jlimit (-18.0f, 12.0f, -16.0f - rmsDb);
                    const float k = target < autoGainDb ? agFast : agCoef; // duck fast, rise slowly
                    autoGainDb = target + k * (autoGainDb - target);
                }
            }
            else autoGainDb *= agCoef;

            const float g = outGain * dsp::dbToGain (autoGainDb);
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
void RiddimProcessor::pushToAudio (std::shared_ptr<const SampleData> s)
{
    uiSample = s;
    const juce::SpinLock::ScopedLockType sl (swapLock);
    pending = std::move (s);
}

void RiddimProcessor::timerCallback()
{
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
    sendChangeMessage();
}

juce::String RiddimProcessor::getPatchName() const
{
    const auto nm = uiSample ? uiSample->name : juce::String ("—");
    return nm + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + "seed " + juce::String (seed).paddedLeft ('0', 4);
}

void RiddimProcessor::selectAB (int slot)
{
    if (slot == abSlot) return;
    abSlots[(size_t) abSlot] = apvts.copyState();
    if (! abSlots[(size_t) slot].isValid()) abSlots[(size_t) slot] = apvts.copyState();
    apvts.replaceState (abSlots[(size_t) slot].createCopy());
    abSlot = slot;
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
    }
    sendChangeMessage();
}

juce::AudioProcessorEditor* RiddimProcessor::createEditor() { return new RiddimEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RiddimProcessor(); }
