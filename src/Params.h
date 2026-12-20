#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// All parameter IDs and the parameter layout live here so the processor,
// the engine, RIDDIMIZE and the GUI agree on one list.
namespace ID
{
    // 01 source / 02 engine
    inline constexpr const char* mode    = "mode";     // 0 Grain, 1 Resynth x4, 2 FM Source, 3 PD Chain
    inline constexpr const char* scan    = "scan";
    inline constexpr const char* copies  = "copies";
    inline constexpr const char* spread  = "spread";
    inline constexpr const char* detune  = "detune";
    inline constexpr const char* grain   = "grain";
    inline constexpr const char* fm      = "fm";
    inline constexpr const char* ratio   = "ratio";
    inline constexpr const char* fold    = "fold";
    inline constexpr const char* pdSine  = "pdSine";   // PD CHAIN: sine -> square phase distortion

    // sample voice: region, playback, tuning
    inline constexpr const char* regStart  = "regStart";
    inline constexpr const char* regEnd    = "regEnd";
    inline constexpr const char* playSpeed = "playSpeed";
    inline constexpr const char* smpOct    = "smpOct";
    inline constexpr const char* smpSemi   = "smpSemi";
    inline constexpr const char* smpFine   = "smpFine";
    inline constexpr const char* tuneMode  = "tuneMode";

    // amp envelope
    inline constexpr const char* ampA    = "ampA";
    inline constexpr const char* ampD    = "ampD";
    inline constexpr const char* ampS    = "ampS";
    inline constexpr const char* ampR    = "ampR";
    inline constexpr const char* fadeIn  = "fadeIn";
    inline constexpr const char* fadeOut = "fadeOut";

    // mute / solo
    inline constexpr const char* mainMute = "mainMute";
    inline constexpr const char* mainSolo = "mainSolo";
    inline constexpr const char* subMute  = "subMute";
    inline constexpr const char* subSolo  = "subSolo";

    // 03 sub
    inline constexpr const char* subLevel  = "subLevel";
    inline constexpr const char* subOct    = "subOct";
    inline constexpr const char* subShape  = "subShape";
    inline constexpr const char* xover     = "xover";
    inline constexpr const char* subFollow = "subFollow";

    // 04 rhythm
    inline constexpr const char* rate     = "rate";
    inline constexpr const char* length   = "length";
    inline constexpr const char* swing    = "swing";
    inline constexpr const char* gate     = "gate";
    inline constexpr const char* shape    = "shape";
    inline constexpr const char* target   = "target";
    inline constexpr const char* depth    = "depth";
    inline constexpr const char* amtCut   = "amtCut";
    inline constexpr const char* amtFm    = "amtFm";
    inline constexpr const char* retrig   = "retrig";
    inline juce::String stepOn  (int i) { return "stepOn"  + juce::String (i); }
    inline juce::String stepVal (int i) { return "stepVal" + juce::String (i); }

    // 06 fx
    inline constexpr const char* fltOn    = "fltOn";
    inline constexpr const char* fltType  = "fltType";
    inline constexpr const char* fltCut   = "fltCut";
    inline constexpr const char* fltRes   = "fltRes";
    inline constexpr const char* fltKey   = "fltKey";
    inline constexpr const char* fltPost  = "fltPost";
    inline constexpr const char* drvOn    = "drvOn";
    inline constexpr const char* drvType  = "drvType";
    inline constexpr const char* drvAmt   = "drvAmt";
    inline constexpr const char* drvHp    = "drvHp";
    inline constexpr const char* flgOn    = "flgOn";
    inline constexpr const char* flgTime  = "flgTime";
    inline constexpr const char* flgFb    = "flgFb";
    inline constexpr const char* flgMix   = "flgMix";
    inline constexpr const char* flgTune  = "flgTune";
    inline constexpr const char* chOn     = "chOn";
    inline constexpr const char* chDepth  = "chDepth";
    inline constexpr const char* chMix    = "chMix";
    inline constexpr const char* ottOn    = "ottOn";
    inline constexpr const char* ottDepth = "ottDepth";
    inline constexpr const char* ottTime  = "ottTime";
    inline constexpr const char* clipOn   = "clipOn";
    inline constexpr const char* clipCeil = "clipCeil";
    inline constexpr const char* eqFreq   = "eqFreq";
    inline constexpr const char* eqGain   = "eqGain";

    // master distortion (whole sound)
    inline constexpr const char* mdOn    = "mdOn";
    inline constexpr const char* mdType  = "mdType";
    inline constexpr const char* mdDrive = "mdDrive";
    inline constexpr const char* mdTone  = "mdTone";
    inline constexpr const char* mdMix   = "mdMix";

    // macros + output
    inline constexpr const char* grit   = "grit";
    inline constexpr const char* wub    = "wub";
    inline constexpr const char* metal  = "metal";
    inline constexpr const char* squash = "squash";
    inline constexpr const char* flow   = "flow";
    inline constexpr const char* outGain   = "outGain";
    inline constexpr const char* autoLevel = "autoLevel";
}

inline constexpr int kMaxSteps = 16;

inline const juce::StringArray& modeNames()   { static juce::StringArray a { "GRAIN", "RESYNTH x4", "FM SOURCE", "PD CHAIN" }; return a; }
inline const juce::StringArray& rateNames()   { static juce::StringArray a { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }; return a; }
inline const juce::StringArray& shapeNames()  { static juce::StringArray a { "SAW DOWN", "SQUARE", "TRIANGLE", "RAMP UP", "DIP" }; return a; }
inline const juce::StringArray& targetNames() { static juce::StringArray a { "Scan position", "Cutoff", "FM amount", "Fold", "Volume only" }; return a; }
inline const juce::StringArray& fltNames()    { static juce::StringArray a { "LOWPASS", "BANDPASS", "NOTCH", "COMB" }; return a; }
inline const juce::StringArray& tuneModeNames() { static juce::StringArray a { "PITCH", "FM", "SWITCH" }; return a; }
inline const juce::StringArray& mdNames()     { static juce::StringArray a { "SOFT", "HARD", "CRUSH" }; return a; }
inline const juce::StringArray& drvNames()    { static juce::StringArray a { "TUBE", "DIODE", "FOLD" }; return a; }

// Length of one step in quarter notes for each rate choice.
inline double rateToBeats (int rateIndex)
{
    static const double r[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    return r[juce::jlimit (0, 5, rateIndex)];
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto pct = [] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + "%"; };
    auto hz  = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (juce::roundToInt (v)) + " Hz"; };
    auto db  = [] (float v, int) { return String (v, 1) + " dB"; };
    auto ms  = [] (float v, int) { return String (v, 1) + " ms"; };

    auto f = [&] (const String& id, const String& name, NormalisableRange<float> r, float def,
                  std::function<String (float, int)> toText = {})
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
               AudioParameterFloatAttributes().withStringFromValueFunction (toText)));
    };
    auto c = [&] (const String& id, const String& name, const StringArray& items, int def)
    {
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def));
    };
    auto b = [&] (const String& id, const String& name, bool def)
    {
        l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto i = [&] (const String& id, const String& name, int lo, int hi, int def)
    {
        l.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def));
    };
    auto skew = [] (float lo, float hi, float centre) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r; };

    c (ID::mode, "Source Mode", modeNames(), 3);
    f (ID::scan, "Scan", { 0.0f, 1.0f }, 0.38f, pct);
    i (ID::copies, "Copies", 1, 8, 4);
    f (ID::spread, "Spread", { 0.0f, 90.0f }, 22.0f, [] (float v, int) { return String (roundToInt (v)) + juce::String (CharPointer_UTF8 ("\xc2\xb0")); });
    f (ID::detune, "Detune", { 0.0f, 50.0f }, 6.0f, [] (float v, int) { return String (v, 1) + " ct"; });
    f (ID::grain, "Grain", skew (5.0f, 200.0f, 40.0f), 40.0f, ms);
    f (ID::fm, "FM", { 0.0f, 1.0f }, 0.35f, pct);
    f (ID::ratio, "Ratio", { 0.5f, 8.0f, 0.5f }, 2.0f, [] (float v, int) { return String (v, 1) + ":1"; });
    f (ID::fold, "Fold", { 0.0f, 1.0f }, 0.2f, pct);
    f (ID::pdSine, "Sine PD", { 0.0f, 1.0f }, 0.44f, pct);

    f (ID::regStart, "Region Start", { 0.0f, 1.0f }, 0.0f, pct);
    f (ID::regEnd, "Region End", { 0.0f, 1.0f }, 1.0f, pct);
    f (ID::playSpeed, "Play Speed", { -2.0f, 2.0f }, 0.0f, [] (float v, int) { return std::abs (v) < 0.005f ? String ("Hold") : String (v, 2) + "x"; });
    i (ID::smpOct, "Sample Octave", -3, 3, 0);
    i (ID::smpSemi, "Sample Semitone", -12, 12, 0);
    c (ID::tuneMode, "Tune Mode", tuneModeNames(), 0);
    f (ID::smpFine, "Sample Fine", { -100.0f, 100.0f }, 0.0f, [] (float v, int) { return String (roundToInt (v)) + " ct"; });

    f (ID::ampA, "Attack", skew (0.5f, 2000.0f, 50.0f), 1.0f, ms);
    f (ID::ampD, "Decay", skew (1.0f, 4000.0f, 300.0f), 400.0f, ms);
    f (ID::ampS, "Sustain", { 0.0f, 1.0f }, 1.0f, pct);
    f (ID::ampR, "Release", skew (1.0f, 4000.0f, 200.0f), 30.0f, ms);
    f (ID::fadeIn, "Step Fade In", skew (0.1f, 50.0f, 5.0f), 1.5f, ms);
    f (ID::fadeOut, "Step Fade Out", skew (0.5f, 300.0f, 30.0f), 6.0f, ms);

    b (ID::mainMute, "Sample Mute", false);
    b (ID::mainSolo, "Sample Solo", false);
    b (ID::subMute, "Sub Mute", false);
    b (ID::subSolo, "Sub Solo", false);

    f (ID::subLevel, "Sub Level", { -60.0f, 6.0f }, -4.0f, db);
    i (ID::subOct, "Sub Register", -2, 0, -1);
    f (ID::subShape, "Sub Shape", { 0.0f, 1.0f }, 0.0f, [] (float v, int) { return v < 0.05f ? String ("Sine") : (v > 0.95f ? String ("Tri") : String (roundToInt (v * 100)) + "% tri"); });
    f (ID::xover, "Crossover", skew (40.0f, 300.0f, 120.0f), 120.0f, hz);
    b (ID::subFollow, "Sub Follows Bass", true);

    c (ID::rate, "Rate", rateNames(), 2);
    i (ID::length, "Steps", 1, kMaxSteps, 12);
    f (ID::swing, "Swing", { 0.5f, 0.75f }, 0.54f, pct);
    f (ID::gate, "Gate", { 0.1f, 1.0f }, 0.82f, pct);
    c (ID::shape, "Step Shape", shapeNames(), 0);
    c (ID::target, "Drives", targetNames(), 0);
    f (ID::depth, "Drive Depth", { 0.0f, 1.0f }, 0.6f, pct);
    f (ID::amtCut, "Cutoff Amount", { 0.0f, 1.0f }, 0.3f, pct);
    f (ID::amtFm, "FM Amount", { 0.0f, 1.0f }, 0.15f, pct);
    b (ID::retrig, "LFO Retrig", true);

    const bool  defOn[]  { true, false, true, true, false, false, true, true, false, true, true, false, true, false, true, false };
    const float defVal[] { 1.0f, 0.5f, 0.6f, 1.0f, 0.5f, 0.5f, 1.0f, 0.5f, 0.5f, 1.0f, 0.8f, 0.5f, 1.0f, 0.5f, 0.7f, 0.5f };
    for (int s = 0; s < kMaxSteps; ++s)
    {
        b (ID::stepOn (s),  "Step " + String (s + 1) + " On", defOn[s]);
        f (ID::stepVal (s), "Step " + String (s + 1) + " Value", { 0.0f, 1.0f }, defVal[s], pct);
    }

    b (ID::fltOn, "Filter On", true);
    c (ID::fltType, "Filter Type", fltNames(), 3);
    f (ID::fltCut, "Cutoff", skew (40.0f, 16000.0f, 1000.0f), 1800.0f, hz);
    f (ID::fltRes, "Resonance", { 0.0f, 1.0f }, 0.64f, pct);
    b (ID::fltKey, "Comb Keytrack", true);
    b (ID::fltPost, "Filter After Drive", false);

    b (ID::drvOn, "Drive On", true);
    c (ID::drvType, "Drive Type", drvNames(), 0);
    f (ID::drvAmt, "Drive", { 0.0f, 36.0f }, 18.0f, [] (float v, int) { return "+" + String (v, 1) + " dB"; });
    f (ID::drvHp, "Post HP", skew (20.0f, 400.0f, 120.0f), 120.0f, hz);

    b (ID::flgOn, "Flanger On", true);
    f (ID::flgTime, "Flange Time", skew (0.5f, 20.0f, 6.0f), 16.6f, ms);
    f (ID::flgFb, "Flange Feedback", { -0.95f, 0.95f }, -0.72f, pct);
    f (ID::flgMix, "Flange Mix", { 0.0f, 1.0f }, 0.5f, pct);
    b (ID::flgTune, "Flange Tune To Note", false);

    b (ID::chOn, "Chorus On", true);
    f (ID::chDepth, "Chorus Depth", { 0.0f, 1.0f }, 0.4f, pct);
    f (ID::chMix, "Chorus Mix", { 0.0f, 1.0f }, 0.4f, pct);

    b (ID::ottOn, "OTT On", true);
    f (ID::ottDepth, "OTT Depth", { 0.0f, 1.0f }, 0.6f, pct);
    f (ID::ottTime, "OTT Time", { 0.0f, 1.0f }, 0.35f, pct);

    b (ID::clipOn, "Clip On", true);
    f (ID::clipCeil, "Ceiling", { -12.0f, 0.0f }, -0.3f, db);
    f (ID::eqFreq, "Tame Freq", skew (1000.0f, 6000.0f, 2600.0f), 2600.0f, hz);
    f (ID::eqGain, "Tame Gain", { -12.0f, 0.0f }, -3.0f, db);

    b (ID::mdOn, "Master Dist On", false);
    c (ID::mdType, "Master Dist Type", mdNames(), 0);
    f (ID::mdDrive, "Master Dist Drive", { 0.0f, 36.0f }, 12.0f, [] (float v, int) { return "+" + String (v, 1) + " dB"; });
    f (ID::mdTone, "Master Dist Tone", skew (800.0f, 20000.0f, 5000.0f), 20000.0f, [hz] (float v, int n) { return v >= 19500.0f ? String ("OPEN") : hz (v, n); });
    f (ID::mdMix, "Master Dist Mix", { 0.0f, 1.0f }, 1.0f, pct);

    f (ID::grit,   "GRIT",   { 0.0f, 1.0f }, 0.5f, pct);
    f (ID::wub,    "WUB",    { 0.0f, 1.0f }, 0.5f, pct);
    f (ID::metal,  "METAL",  { 0.0f, 1.0f }, 0.5f, pct);
    f (ID::squash, "SQUASH", { 0.0f, 1.0f }, 0.5f, pct);
    f (ID::flow,   "FLOW",   { 0.0f, 1.0f }, 0.5f, pct);
    f (ID::outGain, "Output", { -24.0f, 12.0f }, 0.0f, db);
    b (ID::autoLevel, "Level Match", true);

    return l;
}
