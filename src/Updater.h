#pragma once
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <array>

// Checks GitHub Releases for a newer RIDDIMIZER (at most once a day), downloads
// the installer for this platform and opens it.
class Updater : public juce::ChangeBroadcaster
{
public:
    enum class State { Idle, Checking, UpToDate, Available, Downloading, Ready, Failed };

    static constexpr const char* kRepo = "musicbysilentone/riddimizer";

    Updater();
    void checkIfDue();            // once per 24 h
    void checkNow();
    void downloadAndInstall();

    State getState() const { return state; }
    juce::String getLatestVersion() const { return latestVersion; }
    juce::String getMessage() const { return message; }

    static juce::String currentVersion();
    static bool isNewer (const juce::String& candidate, const juce::String& current);

private:
    State state = State::Idle;
    juce::String latestVersion, assetUrl, assetName, message;
    juce::ApplicationProperties props;

    void setState (State s, const juce::String& msg = {});
    JUCE_DECLARE_WEAK_REFERENCEABLE (Updater)
};
