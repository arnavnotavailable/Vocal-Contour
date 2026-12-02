<div align="center">

# Vocal Contour

**Real-time pitch contour matching VST3 plugin for Windows**

C++17 &middot; JUCE &middot; TD-PSOLA &middot; Studio-Red Neumorphic Dark &amp; Light UI

</div>

---

Vocal Contour analyzes a clean solo reference vocal and retunes a live mixer channel in real time so its pitch contour, phrasing, and vibrato follow the reference—with per-region match overrides, formant preservation, unvoiced consonant bypass, and instant retuned auditioning when the DAW is stopped.

## Visual Showcase

| Dark theme (Active retuning) | Light theme (Active retuning) |
| :---: | :---: |
| ![Vocal Contour Dark Active](assets/ui-dark-active.png) | ![Vocal Contour Light Active](assets/ui-light-active.png) |

| Onboarding (Empty state) | Bypassed (`Match 0%`) |
| :---: | :---: |
| ![Vocal Contour Dark Empty](assets/ui-dark-empty.png) | ![Vocal Contour Dark Bypassed](assets/ui-dark-bypassed.png) |

### Visual Legend

- **Reference curve (red line):** Cleaned and smoothed pitch contour extracted from your loaded reference vocal.
- **As sung (muted gray trace):** Live input pitch detected from the DAW mixer channel before correction.
- **Result (high-contrast white / ink trace):** Output pitch after Vocal Contour retuning.
- **Match regions (red-tinted bands):** Timeline ranges with an independent match percentage (`0%–100%`) and smooth `Slide` crossfades at the edges.
- **Status LED (top-right pill):** Green when the DAW host is playing, studio red when previewing the retuned main track inside the plugin, amber when prompting to play once in the DAW first, and muted when stopped.
- **Manual tune &amp; Auto tune panels:** Upcoming suite stages shown as non-interactive `Coming soon` previews.

---

## Features

- **Real-time TD-PSOLA pitch matching:** YIN pitch tracking with full-rate refinement, octave-error repair, glitch rejection, edge hold, and phase-aligned overlap-add synthesis (`210 ms` host-compensated latency).
- **Per-region overrides:** Draw or mark regions directly on the timeline to keep original takes intact (`0%`) or blend partial correction (`50%`) on specific phrases.
- **Retuned main-track preview:** Caches dry mixer-channel audio during DAW playback so pressing **Play** (`Space`) when the host is stopped auditions the **live retuned main track** with all current knob and region edits.
- **Precision alignment &amp; tone:** `Ref start` and millisecond `Nudge` alignment boxes, `Formant` preservation, `Humanize` vibrato/drift retention, `Keep target's octave`, and automatic `Bypass unvoiced consonants` detection (`s`, `t`, `sh`, `f`).
- **Offline Dark &amp; Light themes:** Espresso walnut (`#181512`) and warm parchment (`#ede5d9`) surfaces rendered natively in JUCE with embedded `DM Serif Display`, `DM Sans`, and `DM Mono` fonts.

---

## Controls &amp; Shortcuts

### Parameters

| Control | Range | Default | Purpose |
| :--- | :--- | :--- | :--- |
| **Match** (`strength`) | `0% – 100%` | `100%` | Global pitch contour match strength (power button toggles `0%` / saved value) |
| **Smooth** (`smooth`) | `0 – 120 ms` | `40 ms` | Gaussian smoothing applied to the reference contour |
| **Glitch** (`glitch`) | `Off – 200 ms` | `80 ms` | Rejects short pitch tracking spikes and dropouts |
| **Hold** (`hold`) | `Off – 2.00 s` | `0.60 s` | Bridges unvoiced gaps at note edges |
| **Formant** (`formant`) | `0% – 100%` | `100%` | Preserves vocal timbre when shifting pitch |
| **Humanize** (`human`) | `Off – 100%` | `0%` | Retains the target take's natural vibrato and drift |
| **Ref start** (`offset`) | `0.000 – 600 s` | `0.000 s` | Project offset where the reference vocal begins |
| **Nudge** (`nudge`) | `-500 – +500 ms` | `0 ms` | Fine millisecond alignment offset |
| **Region** (per region) | `0% – 100%` | `0%` | Match amount inside the selected timeline region |
| **Slide** (`fade`) | `0 – 1000 ms` | `200 ms` | Crossfade duration entering and leaving regions |
| **Keep target's octave** | `Off / On` | `Off` | Shifts reference into the target take's octave |
| **Bypass unvoiced consonants** | `Off / On` | `On` | Passes sibilants and breaths through untouched |

### Timeline &amp; Mouse Shortcuts

| Action | Gesture |
| :--- | :--- |
| **Play / Pause retuned main track** | Click **Play** button or press `Space` (after playing once in DAW) |
| **Rewind timeline to `0:00.0`** | Click **Rewind** (`\|◀`) button |
| **Seek / scrub playhead** | Click or drag on the top timeline ruler |
| **Create region** | Left-drag across empty space in the pitch graph (or use **Start region** / **End region**) |
| **Move region along timeline** | Left-drag or **Middle-drag** inside a region |
| **Resize region** | Drag the left or right edge of a region |
| **Adjust region match %** | Scroll mouse wheel over a region (`Shift` for fine steps) or turn **Region** knob |
| **Delete region** | Right-click a region or click **Remove** |
| **Pan timeline** | **Middle-drag** empty graph space, `Shift` + wheel, or click/drag the bottom overview strip |
| **Zoom timeline** | Mouse wheel on empty graph space, or `-` / `+` / `Fit` in toolbar |
| **Load reference vocal** | Click **Load reference** or drop a `.wav`, `.mp3`, `.flac`, `.ogg`, or `.aif`/`.aiff` file onto the window |

---

## Privacy &amp; Security

- **100% offline execution:** Zero telemetry, zero analytics, zero external network requests (`JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`, `JUCE_REPORT_APP_USAGE=0`), and bundled fonts compiled directly into the binary.
- **Local audio processing:** All pitch analysis and retuning run locally in memory; no audio or project data leaves your machine.
- **Release checksums &amp; unsigned binary notice:** GitHub Releases include `SHA256SUMS.txt`. The Windows VST3 and installer are unsigned, so Windows SmartScreen may show a prompt on first run.

---

## Installation (Windows x64)

1. Download either `VocalContour-<version>-win64-setup.exe` or `VocalContour-<version>-win64-vst3.zip` from [GitHub Releases](../../releases).
2. Run the installer, or extract `Vocal Contour.vst3` into `C:\Program Files\Common Files\VST3\`.
3. Rescan plugins in your DAW (in FL Studio: **Options &rarr; Manage plugins &rarr; Find installed plugins**) and insert **Vocal Contour** on a vocal mixer track.

---

## Building from Source

### Prerequisites

- **Windows 10/11 (x64)**
- **Visual Studio 2022** (or Build Tools 2022) with **Desktop development with C++** (`cl.exe` + Windows SDK)
- **CMake 3.22+** (included with VS 2022 Build Tools)
- **Git** (used by CMake `FetchContent` to pull JUCE `454fe891ac` automatically if not provided locally)
- Optional: **NSIS 3.x** (`makensis`) to build `VocalContour-Setup.exe` from `installer.nsi`

### Configure, Test &amp; Build

```powershell
# 1. Run the native C++ DSP unit tests (from VS 2022 x64 Developer Command Prompt)
cl /nologo /O2 /EHsc /std:c++17 /D_USE_MATH_DEFINES test\test_engine.cpp /Fe:build\test_engine.exe
.\build\test_engine.exe

# 2. Configure & build the Release VST3 plugin
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target VocalContour_VST3 -j 2
```

If you already have a local JUCE checkout, pass `-DVOCALCONTOUR_JUCE_DIR="path/to/JUCE"` to skip `FetchContent`.

To install the locally built VST3 into `C:\Program Files\Common Files\VST3\Vocal Contour.vst3\`, run `update_plugin.bat` as Administrator.

---

## Contributing &amp; License

- Contributor architecture guide and development workflows: **[HANDOFF.md](HANDOFF.md)**
- Licensed under **AGPLv3** (matching JUCE open-source licensing); bundled DM fonts are licensed under the **SIL Open Font License 1.1** (see [dist/NOTICE.txt](dist/NOTICE.txt)).
