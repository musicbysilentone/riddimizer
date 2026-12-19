#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SampleData.h"

// Which blocks RIDDIMIZE may change.
struct RiddimLocks
{
    bool engine = false;  // 01 source mode + 02 engine
    bool sub    = false;
    bool rhythm = false;
    bool fx     = false;
};

// Builds a new patch from the sample's DNA. Same seed + same sample = same patch.
void riddimize (juce::AudioProcessorValueTreeState& state, const SampleData& dna,
                juce::uint32 seed, const RiddimLocks& locks);
