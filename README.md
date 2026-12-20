# RIDDIMIZER

Sample-driven **riddim dubstep bass synth** (VST3, macOS + Windows).

Drop any audio into it. RIDDIMIZER analyses the sample (its "DNA": root pitch,
noisiness, brightness, attack), turns it into an oscillator and pushes it
through a riddim-style chain: tempo-synced triplet chops, comb filter, drive,
negative-feedback flanger, chorus and OTT, with a clean mono sub underneath.
One click on **RIDDIMIZE** builds a new patch from the same sample.

![RIDDIMIZER](docs/screenshot.png)

## RIDDIMIZER SQ4

A second instrument in the same installer: a re-creation of the Serum 2 patch **SQUARE 4 (12)** in which your own sample
replaces Osc A's wavetable. Drop a sample, see the rendered C2 result right away, preview it, drag it into the DAW as WAV.
Controls: **PHASE DIST**, **DISTORTION**, **CLEAN** (tames noisy samples), **OUTPUT**. Details (Czech): [docs/SQ4.cs.md](docs/SQ4.cs.md)

## Download

Grab the latest build from **Releases** (tagged versions) or from the
**Actions** tab (every push):

| Platform | File | Installs to |
|---|---|---|
| macOS 11+ (Apple Silicon + Intel) | `RIDDIMIZER-x.y.z-macOS-Installer.pkg` | `/Library/Audio/Plug-Ins/VST3` |
| Windows 10/11 x64 | `RIDDIMIZER-x.y.z-Windows-Setup.exe` | `C:\Program Files\Common Files\VST3` |

Plain `.zip` files with just the `.vst3` bundle are attached too.

### One-command install (newest build)

macOS (Terminal):

```bash
bash -c "$(curl -fsSL https://raw.githubusercontent.com/musicbysilentone/riddimizer/main/install.sh)"
```

Windows (PowerShell as Administrator):

```powershell
irm https://raw.githubusercontent.com/musicbysilentone/riddimizer/main/install.ps1 | iex
```

The script installs the GitHub CLI if needed, asks you to log in to GitHub once,
downloads the newest successful build and runs the installer.

> The installers are **not code-signed** yet. On macOS right-click the `.pkg` →
> *Open* (or allow it in *System Settings → Privacy & Security*). On Windows
> click *More info → Run anyway* in SmartScreen.

## Quick start

1. Load RIDDIMIZER as an instrument, hold a low note (D1–G1 is the sweet spot).
2. Drag any audio file onto the waveform (or click it to browse).
3. Hit **RIDDIMIZE** until something bites. Use `<` `>` to go back through results, **LOCK** a block to keep it.
4. Shape it with the five macros: **GRIT**, **WUB**, **METAL**, **SQUASH**, **FLOW**.
5. Notes 96–99 (C6–D#6) trigger fills: gunshot, stop, reverse, bend. Drag a fill's **WAV** tab (or the pattern loop) straight into your DAW.

What's new in 1.2: the **PD CHAIN** engine (a silent sine phase-distorts a silent square, which phase-distorts the sample) and the **DIP** step shape, both taken from a Serum 2 riddim patch; level match re-measures after every sound change.

What's new in 1.1: note ADSR + step fades, sample region / play speed / tuning with **TUNE MODE** (pitch, FM or switching per step),
browsing samples in a folder, mute/solo for the sample and the sub, master distortion, fills rendered to WAV,
**LEVEL MATCH** (learns a patch's loudness, then keeps it fixed) and built-in update checks.

### Updates

The plugin checks GitHub Releases once a day. When a newer version exists, an **UPDATE x.y.z**
button appears in the header; it downloads the installer for your system and opens it. Restart your DAW afterwards.

Full manual (Czech): [docs/USER_GUIDE.cs.md](docs/USER_GUIDE.cs.md) · How it works: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

## Building from source

Requirements: CMake ≥ 3.22, a C++20 compiler (Xcode 15+, Visual Studio 2022, GCC 12+). JUCE 9.0.7 is fetched automatically.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Riddimizer_VST3
```

The plugin ends up in `build/Riddimizer_artefacts/Release/VST3/RIDDIMIZER.vst3`.

Options:

- `-DJUCE_DIR=/path/to/JUCE` – use a local JUCE checkout instead of downloading
- `-DRIDDIMIZER_STANDALONE=ON` – also build a standalone app
- `-DRIDDIMIZER_BUILD_TESTS=ON` – build `RiddimizerRenderTest`, an offline test that renders every engine mode and several RIDDIMIZE seeds to WAV, checks for NaN/silence/clipping, round-trips the plugin state and saves an editor screenshot

Installers locally: `installer/macos/build_pkg.sh <vst3> <version> <outdir>` (macOS) or Inno Setup with `installer/windows/riddimizer.iss` (Windows).

## Releases

Every push builds and tests on GitHub Actions. To publish a release (this is also what the
in-plugin updater looks for): **Actions → Build → Run workflow → tick "Publish a GitHub release"**.
It builds everything, tags `v<version from CMakeLists.txt>` and attaches both installers.
Pushing a version tag such as `1.0` or `v1.0.0` does the same:

```bash
git tag 1.0 && git push origin 1.0
```

## License notes

RIDDIMIZER is built on [JUCE](https://juce.com), which is dual-licensed (AGPLv3 or
a commercial/personal JUCE licence), and on the Steinberg VST3 SDK. Choose a
licence for this repository that is compatible with how you plan to distribute
the plugin.
