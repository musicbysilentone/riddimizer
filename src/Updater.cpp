#include "Updater.h"

#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "0.0.0"
#endif

namespace
{
    juce::String platformAssetSuffix()
    {
       #if JUCE_MAC
        return "-macOS-Installer.pkg";
       #elif JUCE_WINDOWS
        return "-Windows-Setup.exe";
       #else
        return {};
       #endif
    }

    juce::URL::InputStreamOptions options()
    {
        return juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                   .withExtraHeaders ("User-Agent: RIDDIMIZER-Updater\r\nAccept: application/vnd.github+json")
                   .withConnectionTimeoutMs (10000);
    }
}

Updater::Updater()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "RIDDIMIZER";
    o.folderName = "RIDDIMIZER";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    props.setStorageParameters (o);
}

juce::String Updater::currentVersion() { return JucePlugin_VersionString; }

bool Updater::isNewer (const juce::String& candidate, const juce::String& current)
{
    auto parts = [] (juce::String v)
    {
        v = v.trim().trimCharactersAtStart ("vV");
        juce::StringArray a; a.addTokens (v, ".", {});
        std::array<int, 3> n { 0, 0, 0 };
        for (int i = 0; i < 3 && i < a.size(); ++i) n[(size_t) i] = a[i].getIntValue();
        return n;
    };
    return parts (candidate) > parts (current);
}

void Updater::setState (State s, const juce::String& msg)
{
    state = s;
    message = msg;
    sendChangeMessage();
}

void Updater::checkIfDue()
{
    if (state != State::Idle) return;
    auto* settings = props.getUserSettings();
    const auto last = settings != nullptr ? settings->getValue ("lastUpdateCheck").getLargeIntValue() : 0;
    const auto latestKnown = settings != nullptr ? settings->getValue ("latestKnownVersion") : juce::String();
    const auto now = juce::Time::currentTimeMillis();
    if (now - last < 24LL * 3600 * 1000)
    {
        // checked recently: still offer an update we already know about
        if (latestKnown.isNotEmpty() && isNewer (latestKnown, currentVersion()))
            checkNow();
        return;
    }
    checkNow();
}

void Updater::checkNow()
{
    if (platformAssetSuffix().isEmpty() || state == State::Checking || state == State::Downloading) return;
    setState (State::Checking);
    juce::WeakReference<Updater> weak (this);
    juce::Thread::launch ([weak]
    {
        const juce::URL url ("https://api.github.com/repos/" + juce::String (kRepo) + "/releases/latest");
        juce::String body;
        if (auto in = url.createInputStream (options())) body = in->readEntireStreamAsString();

        juce::String version, assetUrl, assetName;
        const auto json = juce::JSON::parse (body);
        if (auto* obj = json.getDynamicObject())
        {
            version = obj->getProperty ("tag_name").toString().trimCharactersAtStart ("vV");
            if (auto* assets = obj->getProperty ("assets").getArray())
                for (auto& a : *assets)
                {
                    const auto name = a.getProperty ("name", {}).toString();
                    if (name.endsWith (platformAssetSuffix()))
                    {
                        assetName = name;
                        assetUrl = a.getProperty ("browser_download_url", {}).toString();
                    }
                }
        }

        juce::MessageManager::callAsync ([weak, version, assetUrl, assetName]
        {
            auto* u = weak.get();
            if (u == nullptr) return;
            if (version.isEmpty()) { u->setState (State::Idle); return; } // offline or no release yet: stay quiet
            if (auto* s = u->props.getUserSettings())
            {
                s->setValue ("lastUpdateCheck", juce::Time::currentTimeMillis());
                s->setValue ("latestKnownVersion", version);
                s->saveIfNeeded();
            }
            u->latestVersion = version;
            u->assetUrl = assetUrl;
            u->assetName = assetName;
            if (isNewer (version, currentVersion()) && assetUrl.isNotEmpty()) u->setState (State::Available);
            else u->setState (State::UpToDate);
        });
    });
}

void Updater::downloadAndInstall()
{
    if (state != State::Available && state != State::Failed) return;
    setState (State::Downloading);
    juce::WeakReference<Updater> weak (this);
    const auto url = assetUrl, name = assetName;
    juce::Thread::launch ([weak, url, name]
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
        file.deleteFile();
        bool ok = false;
        if (auto in = juce::URL (url).createInputStream (options().withConnectionTimeoutMs (30000)))
        {
            juce::FileOutputStream out (file);
            if (out.openedOk())
            {
                out.writeFromInputStream (*in, -1);
                out.flush();
                ok = out.getStatus().wasOk() && file.getSize() > 100000;
            }
        }
        juce::MessageManager::callAsync ([weak, ok, file]
        {
            auto* u = weak.get();
            if (u == nullptr) return;
            if (ok && file.startAsProcess())
                u->setState (State::Ready, "Installer opened. Finish it, then restart your DAW.");
            else
                u->setState (State::Failed, "Download failed. Get it from github.com/" + juce::String (kRepo) + "/releases");
        });
    });
}
