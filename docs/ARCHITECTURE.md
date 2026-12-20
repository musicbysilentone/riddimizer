# Architecture

```
MIDI ──► Engine (mono voice) ──main──► FxChain ──L/R──► LR4 high-pass @ X-OVER ──┐
            │  step sequencer        cutoff mod ▲                                  ├─► auto level ► out gain ► soft limit
            │  fills                                                               │
            └──sub (sine/tri, mono, no FX)─────────────────────────────────────────┘
```

| File | Role |
|---|---|
| `src/Params.h` | Every parameter ID and the `AudioProcessorValueTreeState` layout. |
| `src/SampleData.*` | Sample loading and analysis (DNA), wavetable building, built-in sample. |
| `src/Engine.*` | The mono voice: GRAIN / RESYNTH / FM SOURCE oscillators, sub, rhythm sequencer, fills. |
| `src/Fx.*` | Effect chain: SVF/comb filter, oversampled drive, flanger, chorus, 3-band OTT, tame EQ, soft clip. |
| `src/Updater.*` | Daily GitHub Releases check, installer download + launch. |
| `src/Riddimize.*` | DNA-guided, seeded patch generator with per-block locks. |
| `src/PluginProcessor.*` | Glue: parameter snapshot + macros, MIDI splitting, sample hand-off, state, history, A/B. |
| `src/PluginEditor.*`, `src/gui/*` | Black/green UI on a fixed 1280×940 canvas, scaled to the window. |
| `tests/RenderTest.cpp` | Offline render + state + screenshot test (run in CI on Linux). |

## Sample analysis (`SampleData::fromAudio`)

Runs on a background thread when a file is dropped.

1. Mix to mono, cap at 30 s, trim silence, normalise to 0.9 peak.
2. **Attack**: time from 10 % to 90 % of a 5 ms peak envelope.
3. **Spectral stats** (2048-point Hann FFT, hop 1024): spectral centroid (*brightness*), spectral flatness, positive spectral flux. The 8 biggest, well-separated flux peaks become **hotspots** that RIDDIMIZE uses as scan positions.
4. **Root pitch**: YIN (threshold 0.15, parabolic refinement) on the 12 loudest windows; median of confident estimates (30–1200 Hz). *Noise* = ½ mapped flatness + ½ (1 − YIN confidence).
5. **RESYNTH frames**: 64 positions across the sample. At each, one period (`sr / root`) is taken from an upward zero crossing, the last quarter is cross-faded with the previous period so the loop is seamless, and the result is resampled to 2048 points.
6. `Wavetable::build` FFTs each frame and stores 11 band-limited mip levels (1023, 512, … 1 harmonics); the oscillator picks the level from the played frequency, so the wavetable doesn't alias.

The new `SampleData` goes to the audio thread through a `SpinLock`-guarded hand-off; the old one is released on the message thread (timer), never on the audio thread.

## Engine (`Engine::render`)

Per sample:

- **Clock**: beats since note-on (RETRIG on, or host stopped) or host PPQ. Steps are grouped in pairs so swing moves every second step.
- **Step**: on/off + value; `mod = value × shape(frac)`. The amp gate opens for `gate × step length` with 1.5 ms attack / 6 ms release.
- **Routing**: the main target gets `mod × depth × (0.5 + WUB)`; the secondary amounts (+CUTOFF, +FM) are always added. The cutoff modulation is passed to the FX chain as a per-sample multiplier.
- **Oscillators**:
  - *RESYNTH*: N copies read the wavetable at `frame = scan × 63`, each with phase offset `spread × k`, detune spread ±DETUNE, plus phase modulation from a soft square at `RATIO × f`.
  - *GRAIN*: N streams × 2 Hann grains at 50 % overlap; read rate `f / root × srcRate / sr`; grains restart at the (modulated) scan position with a small jitter, offset per stream by SPREAD.
  - *FM SOURCE*: N band-limited square carriers phase-modulated by a single grain stream of the sample.
- **Fold**: `sin(π/2 · (1 + 4·fold) · x)`.
- **Sub**: sine → 90°-aligned triangle morph, at `note × 2^octave`, mono.
- **Fills**: gunshot (+24 st → 0 with 25 ms decay + FM burst, forced gate 180 ms), stop (smooth mute), reverse (reads backwards), bend (−12 st over one beat).

## FX chain (`FxChain::process`)

- **Filter**: Cytomic TPT SVF (LP/BP/notch) or a damped feedback comb. With keytrack the comb frequency is `note × cutoff/440`.
- **Drive**: `juce::dsp::Oversampling` 4× (polyphase IIR). Tube = asymmetric tanh, diode = exponential, fold = sine folder. Auto make-up −0.6 × drive dB, then a 2nd-order high-pass (POST HP).
- **Flanger**: stereo delay (LFO 0.25 Hz, ±10 %, channels 90° apart) with `tanh` in the feedback path; feedback may be negative. *Tune* sets the delay to one period of the note.
- **Chorus**: 3 voices per side, 8/12/16 ms, 0.31/0.47/0.73 Hz.
- **OTT**: Linkwitz-Riley split at 88.3 Hz and 2.5 kHz (low band all-passed at 2.5 kHz to stay phase-aligned). Per band (stereo-linked, dB-domain envelope): downward ~40:1 above the threshold, upward 4:1 below `threshold − window` (windows 7 / 11.6 / 5.3 dB from the Ableton preset), attack 47.8/22.4/13.5 ms and release 282/282/133 ms scaled by TIME. DEPTH mixes against the unprocessed band sum.
- **Tame EQ** (peaking, Q 1.4) and **soft clip** `c·tanh(x/c)`.

## PD CHAIN engine (1.2)

Modelled on the Serum 2 patch "SQUARE 4 (12)": Osc A (wavetable, unison 7) is warped by *PD from Osc B*, Osc B (square, one octave up) is itself warped by *PD from a sine*, and only Osc A is audible. Here:

```
sine(f) ──PD (SINE PD × 0.5 cycles)──► square(f × SQ RATIO, band-limited) ──PD (SQ PD × 0.6 cycles)──► sample frames(f) × N copies
```

The step shape **DIP** reproduces that patch's LFO (1 → 0 at 2 %, 0.5 at 64 %, 1 at 87 % of the step). RIDDIMIZE now picks PD CHAIN for most material.

## Envelopes, region, tuning (1.1)

- **Note ADSR** (linear segments) multiplies both the sample voice and the sub; **step fades** replace the fixed 1.5 / 6 ms gate ramps.
- **Region** `[start, end]`: SCAN and its modulation move inside it; **PLAY** advances the read position at `speed / regionSeconds` per second while the note sounds and wraps at the end. Reverse mirrors the position inside the region.
- **Tune mode**: PITCH multiplies the sample voice frequency by `2^(semis/12)`. FM keeps the note frequency and adds a sine modulator at `note × 2^(semis/12)` (phase modulation, index 0.35 cycles; for GRAIN it modulates the read rate). SWITCH uses FM on odd steps.
- Grain jitter is re-seeded on every note, so a note always sounds identical.

## Output

Main path → LR4 high-pass at X-OVER → mute/solo → + sub → **master distortion** (4× oversampled soft/hard, or bit/rate crush, 1-pole tone, mix) → **level match** → output gain → soft limiter (transparent below −2 dBFS).

**Level match** never changes the gain while you play. On every patch change the message thread renders one pattern offline (same code path as the WAV export), measures its RMS and sets `−16 dBFS − RMS` (−18…+12 dB); the value is saved with the project.

**Sub register**: the sub plays the pitch class of the note in a fixed octave (`C1 × 2^(octave+1)` upwards), so transposing the played note by octaves only moves the sample voice.

## Offline renders (fills → WAV)

`renderToWav()` runs a private Engine + FxChain + master distortion on the message thread with the current parameters, the last played note and the host tempo: gunshot 1 beat, stop 2 beats (stops halfway), reverse / bend 1 bar, loop = one pattern length. The 24-bit WAV goes to `~/Music/RIDDIMIZER/Renders` and is handed to the OS drag & drop.

## Macros

Macros are offsets around 50 %, applied when the parameter snapshot is read, so they work on top of any patch:
GRIT → drive ±12 dB and FM ±0.2, WUB → modulation depth ×0.5…1.5, METAL → flanger feedback ×0.6…1.4, mix ×0.5…1.5 and comb resonance ±0.2, SQUASH → OTT depth ±0.5, FLOW → swing ±5 % and gate ×0.7…1.3.

## RIDDIMIZE

`riddimize()` uses a `juce::Random` seeded from the patch seed:

- **Engine**: tonal & pitched → RESYNTH, noisy → GRAIN, short + hard attack → FM SOURCE, with a 25 % chance of a random mode. SCAN comes from a hotspot ± 3 %.
- **Rhythm**: rate weighted towards 1/8T and 1/16, pattern from a small library (12-step triplet / 16-step straight), the step before each snare (beats 2 and 4) is muted with 60 % probability, step 1 is always on.
- **FX**: bright samples get less drive and more flanger, dark samples more drive. Comb is most likely, flanger is tuned to the note 60 % of the time with negative feedback 70 % of the time.
- **Guardrails**: the sub stays a clean mono sine, retrig stays on, macros reset to 50 %, auto level keeps loudness comparable.

Locked blocks are skipped. Each result is pushed to a 64-entry history (`<` `>` in the header).
