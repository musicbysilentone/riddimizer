#include "Sq4Processor.h"
#include "Sq4Editor.h"

namespace
{
    constexpr int kChunk = 256;

    juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout l;
        auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { sq4id::pd, 1 }, "Phase Distortion", NormalisableRange<float> (0.0f, 1.0f), 0.598f, pct));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { sq4id::dist, 1 }, "Distortion", NormalisableRange<float> (0.0f, 2.0f), 1.0f, pct));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { sq4id::clean, 1 }, "Clean", NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return std::abs (v - 0.5f) < 0.005f ? String ("AUTO") : String (roundToInt (v * 100.0f)) + "%"; })));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { sq4id::out, 1 }, "Output", NormalisableRange<float> (-36.0f, 12.0f), 0.0f,
                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
        return l;
    }
}

Sq4Processor::Sq4Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SQ4", layout())
{
    auto s = SampleData::createBuiltIn();
    uiSample = s;
    pending = s;
    startTimerHz (10);
}

void Sq4Processor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& v : voices) v.prepare (sr);
    fx.prepare (sr);
    work.setSize (5, kChunk);
}

sq4::Params Sq4Processor::readParams (double bpm) const
{
    sq4::Params p;
    p.pd = apvts.getRawParameterValue (sq4id::pd)->load();
    p.dist = apvts.getRawParameterValue (sq4id::dist)->load();
    p.clean = apvts.getRawParameterValue (sq4id::clean)->load();
    p.bpm = bpm;
    return p;
}

void Sq4Processor::noteOn (int n)
{
    if (current == nullptr) return;
    sq4::Voice* best = nullptr;
    for (auto& v : voices) if (v.isActive() && v.getNote() == n) { best = &v; break; }
    if (best == nullptr) for (auto& v : voices) if (! v.isActive()) { best = &v; break; }
    if (best == nullptr)
    {
        best = &voices[0];
        for (auto& v : voices) if (v.age < best->age) best = &v;   // steal the oldest
    }
    best->age = ++ageCounter;
    best->start (n, current.get());
}

void Sq4Processor::noteOff (int n)
{
    for (auto& v : voices) if (v.isActive() && v.getNote() == n) v.stop (true);
}

void Sq4Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    {
        const juce::SpinLock::ScopedTryLockType tl (swapLock);
        if (tl.isLocked() && pending != nullptr && retired == nullptr)
        {
            for (auto& v : voices) v.stop (false);   // voices point at the old sample
            retired = std::move (current);
            current = std::move (pending);
            pending = nullptr;
        }
    }

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = juce::jlimit (40.0, 300.0, *b);
    const auto p = readParams (bpm);
    const float out = juce::Decibels::decibelsToGain (apvts.getRawParameterValue (sq4id::out)->load());

    // preview button (C2)
    const int pv = previewState.exchange (0);
    if (pv == 1) { noteOn (kPreviewNote); previewHeld = true; }
    if (pv == 2 && previewHeld) { noteOff (kPreviewNote); previewHeld = false; }

    const int total = buffer.getNumSamples();
    auto it = midi.cbegin();
    float pk = 0.0f;
    for (int start = 0; start < total; start += kChunk)
    {
        const int n = std::min (kChunk, total - start);
        work.clear();
        int pos = 0;
        while (pos < n)
        {
            int next = n;
            while (it != midi.cend())
            {
                const auto meta = *it;
                const int at = meta.samplePosition - start;
                if (at > pos) { next = std::min (n, at); break; }
                const auto m = meta.getMessage();
                if (m.isNoteOn()) noteOn (m.getNoteNumber());
                else if (m.isNoteOff()) noteOff (m.getNoteNumber());
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v.stop (true);
                ++it;
            }
            for (auto& v : voices)
                v.render (p, work.getWritePointer (0) + pos, work.getWritePointer (1) + pos,
                          work.getWritePointer (2) + pos, work.getWritePointer (3) + pos, work.getWritePointer (4) + pos, next - pos);
            pos = next;
        }
        // global FX follow the newest voice's LFO position
        float lfo = 0.0f;
        { const sq4::Voice* nv = nullptr; for (auto& v : voices) if (v.isActive() && (nv == nullptr || v.age > nv->age)) nv = &v; lfo = nv ? nv->currentLfo() : 0.0f; }
        fx.process (p, lfo, work.getWritePointer (0), work.getWritePointer (1), work.getWritePointer (2), work.getWritePointer (3), work.getWritePointer (4), n);
        for (int c = 0; c < std::min (2, buffer.getNumChannels()); ++c)
            for (int i = 0; i < n; ++i)
            {
                const float v = work.getSample (c, i) * out;
                buffer.setSample (c, start + i, v);
                pk = std::max (pk, std::abs (v));
            }
    }
    peak.store (std::max (pk, peak.load() * 0.9f));
}

//==============================================================================
juce::AudioBuffer<float> Sq4Processor::renderNote (int note, double noteSeconds, double tailSeconds) const
{
    auto smp = uiSample;
    const double rsr = 48000.0;
    const int noteLen = (int) (noteSeconds * rsr), total = noteLen + (int) (tailSeconds * rsr);
    juce::AudioBuffer<float> outBuf (2, total), w (5, kChunk);
    if (smp == nullptr) return outBuf;
    sq4::Voice v; sq4::Fx f;
    v.prepare (rsr); f.prepare (rsr);
    const auto p = readParams (120.0);
    const float out = juce::Decibels::decibelsToGain (apvts.getRawParameterValue (sq4id::out)->load());
    v.start (note, smp.get());
    for (int pos = 0; pos < total; pos += kChunk)
    {
        const int n = std::min (kChunk, total - pos);
        w.clear();
        if (pos <= noteLen && pos + n > noteLen)
        {
            const int a = noteLen - pos;
            v.render (p, w.getWritePointer (0), w.getWritePointer (1), w.getWritePointer (2), w.getWritePointer (3), w.getWritePointer (4), a);
            v.stop (true);
            v.render (p, w.getWritePointer (0) + a, w.getWritePointer (1) + a, w.getWritePointer (2) + a, w.getWritePointer (3) + a, w.getWritePointer (4) + a, n - a);
        }
        else v.render (p, w.getWritePointer (0), w.getWritePointer (1), w.getWritePointer (2), w.getWritePointer (3), w.getWritePointer (4), n);
        f.process (p, v.currentLfo(), w.getWritePointer (0), w.getWritePointer (1), w.getWritePointer (2), w.getWritePointer (3), w.getWritePointer (4), n);
        for (int c = 0; c < 2; ++c) outBuf.copyFrom (c, pos, w.getReadPointer (c), n, out);
    }
    return outBuf;
}

juce::File Sq4Processor::resultToWav()
{
    if (result.getNumSamples() == 0) return {};
    auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("RIDDIMIZER").getChildFile ("Renders");
    dir.createDirectory();
    const auto nm = uiSample ? uiSample->name : juce::String ("sample");
    auto file = dir.getChildFile ("SQ4 " + nm.removeCharacters ("\\/:*?\"<>|") + " C2.wav").getNonexistentSibling (false);
    // 32-bit float, like Serum's own export, so peaks above 0 dBFS survive
    juce::WavAudioFormat wav;
    if (auto os = file.createOutputStream())
        if (std::unique_ptr<juce::AudioFormatWriter> wr (wav.createWriterFor (os.get(), 48000.0, 2, 32, {}, 0)); wr != nullptr)
        {
            os.release();
            wr->writeFromAudioSampleBuffer (result, 0, result.getNumSamples());
            return file;
        }
    return {};
}

void Sq4Processor::updateResultNow()
{
    result = renderNote (kPreviewNote, 0.32, 0.5);
    sendChangeMessage();
}

void Sq4Processor::preview (bool down) { previewState.store (down ? 1 : 2); }

void Sq4Processor::timerCallback()
{
    {
        std::shared_ptr<const SampleData> toFree;
        const juce::SpinLock::ScopedLockType sl (swapLock);
        toFree = std::move (retired);
        retired = nullptr;
    }
    // re-render the RESULT view shortly after the settings stop changing
    double h = 0.0; int i = 1;
    for (auto* prm : getParameters()) h += prm->getValue() * (double) (i++);
    if (std::abs (h - lastHash) > 1.0e-9) { lastHash = h; stableTicks = 0; }
    else if (++stableTicks == 2) resultDirty = true;
    if (resultDirty && ! analysing)
    {
        resultDirty = false;
        updateResultNow();
    }
}

//==============================================================================
void Sq4Processor::pushToAudio (std::shared_ptr<const SampleData> s)
{
    uiSample = s;
    {
        const juce::SpinLock::ScopedLockType sl (swapLock);
        pending = std::move (s);
    }
    resultDirty = true;
}

void Sq4Processor::loadSampleAsync (const juce::File& f)
{
    analysing = true;
    sendChangeMessage();
    juce::WeakReference<Sq4Processor> weak (this);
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

bool Sq4Processor::loadSampleSync (const juce::File& f)
{
    juce::String err;
    auto s = SampleData::fromFile (f, err);
    lastError = err;
    if (s == nullptr) return false;
    pushToAudio (s);
    return true;
}

void Sq4Processor::browseSample (int delta)
{
    if (uiSample == nullptr || ! uiSample->file.existsAsFile()) return;
    auto files = uiSample->file.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    if (files.isEmpty()) return;
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    int idx = std::max (0, files.indexOf (uiSample->file));
    idx = ((idx + delta) % files.size() + files.size()) % files.size();
    loadSampleAsync (files[idx]);
}

void Sq4Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState();
    juce::ValueTree extra ("SAMPLE");
    if (uiSample && uiSample->file != juce::File())
    {
        extra.setProperty ("path", uiSample->file.getFullPathName(), nullptr);
        if (uiSample->durationSeconds() <= 10.0)
        {
            juce::MemoryBlock mb (uiSample->audio.size() * sizeof (juce::int16));
            auto* d = static_cast<juce::int16*> (mb.getData());
            for (size_t k = 0; k < uiSample->audio.size(); ++k) d[k] = (juce::int16) juce::jlimit (-32767.0f, 32767.0f, uiSample->audio[k] * 32767.0f);
            extra.setProperty ("data", mb.toBase64Encoding(), nullptr);
            extra.setProperty ("rate", uiSample->sampleRate, nullptr);
            extra.setProperty ("name", uiSample->name, nullptr);
        }
    }
    st.removeChild (st.getChildWithName ("SAMPLE"), nullptr);
    st.appendChild (extra, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void Sq4Processor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto st = juce::ValueTree::fromXml (*xml);
    auto extra = st.getChildWithName ("SAMPLE");
    st.removeChild (extra, nullptr);
    apvts.replaceState (st);
    if (! extra.isValid()) return;
    const juce::File path (extra.getProperty ("path").toString());
    juce::MemoryBlock mb;
    if (extra.hasProperty ("data") && mb.fromBase64Encoding (extra.getProperty ("data").toString()))
    {
        const auto n = mb.getSize() / sizeof (juce::int16);
        std::vector<float> a (n);
        auto* d = static_cast<const juce::int16*> (mb.getData());
        for (size_t k = 0; k < n; ++k) a[k] = d[k] / 32767.0f;
        auto s = SampleData::fromAudio (std::move (a), (double) extra.getProperty ("rate", 48000.0), extra.getProperty ("name", "sample").toString());
        s->file = path;
        pushToAudio (s);
    }
    else if (path.existsAsFile()) loadSampleSync (path);
}

juce::AudioProcessorEditor* Sq4Processor::createEditor() { return new Sq4Editor (*this); }

#if ! RIDDIMIZER_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Sq4Processor(); }
#endif
