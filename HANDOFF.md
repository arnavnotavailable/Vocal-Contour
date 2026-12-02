# Contributor &amp; Maintainer Handoff

Technical guide for building, modifying, testing, and releasing **Vocal Contour**.

---

## Architecture Overview

```text
DAW Host (processBlock)
   │
   ├── playing == true ──► Cache dry input in captureBuf[2][pos]
   │                        └──► vc::Engine::process(..., true, hasPos, pos) ──► retuned audio
   │
   └── playing == false
          ├── previewPlaying == true ──► Read captureBuf[2][cur] ──► vc::Engine::process(..., true, true, cur)
          └── previewPlaying == false ─► vc::Engine::process(..., false, hasPos, pos) ──► dry pass-through
                                               │
                                               ▼ (lock-free atomics + ring history)
                                      VocalContourEditor (1200×820)
                                        ├── Header (Brand, Reference loader, Latency, Host/Preview status, Theme toggle)
                                        ├── GraphView + OverviewView (Piano-roll pitch traces, Regions, Ruler scrub)
                                        ├── Transport &amp; Region Bar (Rewind, Play/Pause, Region edit, LiveTelemetryView)
                                        └── 3-Column Rack (Vocal Contour active + Manual tune / Auto tune Coming soon)
```

---

## Repository Map

### Tracked Source &amp; Configuration
- [src/VocalContourEngine.h](src/VocalContourEngine.h) — Dependency-free C++17 DSP engine: YIN pitch analyzer, contour cleanup/smoothing/glitch rejection/edge hold, NCC pitch-mark detector, and streaming TD-PSOLA retuner.
- [src/PluginProcessor.h](src/PluginProcessor.h) &amp; [src/PluginProcessor.cpp](src/PluginProcessor.cpp) — JUCE `AudioProcessor` wrapper, 11-parameter `AudioProcessorValueTreeState` layout, async audio-file loader, timeline capture buffer (`180 s`), and XML state serialization.
- [src/PluginEditor.cpp](src/PluginEditor.cpp) &amp; [src/PluginEditor.h](src/PluginEditor.h) — Complete custom-drawn studio-red neumorphic Dark &amp; Light UI (`1200×820` design canvas scaled proportionally).
- [test/test_engine.cpp](test/test_engine.cpp) — Standalone native DSP test suite covering pitch accuracy, block-size invariance, transport seeks, regions, humanize, formant preservation, and unvoiced consonant bypass.
- [test/render_ui_preview.cpp](test/render_ui_preview.cpp) — Opt-in (`-DVC_BUILD_UI_SNAPSHOT=ON`) headless GUI snapshot renderer and preview-routing smoke check.
- [assets/](assets/) — Bundled offline fonts (`DMSerifDisplay`, `DMSans`, `DMMono`) and `2×` HiDPI UI screenshots (`ui-*.png`).
- [CMakeLists.txt](CMakeLists.txt), [installer.nsi](installer.nsi), [dist/NOTICE.txt](dist/NOTICE.txt), [update_plugin.bat](update_plugin.bat), [.github/workflows/release.yml](.github/workflows/release.yml).

### Ignored / Generated Paths
- `build/` — CMake &amp; MSVC build outputs (`VocalContour_artefacts/Release/VST3/Vocal Contour.vst3`).
- `JUCE/` — Local or `FetchContent`-downloaded JUCE tree.
- `dist/*.dll` — Built plugin binary copied locally for `installer.nsi` packaging (`dist/NOTICE.txt` stays tracked).
- `release-artifacts/` — CI-assembled `.zip`, `-setup.exe`, and `SHA256SUMS.txt`.

---

## Fast Iteration Loops

### 1. DSP Engine Iteration (`~2 s` compile &amp; run)
`src/VocalContourEngine.h` has zero JUCE dependencies. Test DSP edits directly without rebuilding JUCE:
```powershell
cl /nologo /O2 /EHsc /std:c++17 /D_USE_MATH_DEFINES test\test_engine.cpp /Fe:build\test_engine.exe
.\build\test_engine.exe
```

### 2. Headless UI Iteration &amp; Screenshot Verification
Build `VocalContourSnapshot` once (links JUCE + `PluginEditor.cpp`), then iterate on `PluginEditor.cpp` and inspect rendered `2×` PNGs in `assets/` without launching a DAW:
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64 -DVC_BUILD_UI_SNAPSHOT=ON
cmake --build build --config Release --target VocalContourSnapshot -j 2
.\build\VocalContourSnapshot_artefacts\Release\VocalContourSnapshot.exe assets
```

### 3. Full VST3 Build
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target VocalContour_VST3 -j 2
```

---

## Cross-Layer Checklists

### Adding a New Parameter
1. Add the parameter ID, range, and default in `VocalContourProcessor::createLayout()` ([src/PluginProcessor.cpp](src/PluginProcessor.cpp)).
2. Add the field to `vc::Engine::Params` and read it atomically in `vc::Engine` ([src/VocalContourEngine.h](src/VocalContourEngine.h)), then forward it in `VocalContourProcessor::pushParams()`.
3. Add the UI control (`Knob`, `NumberBox`, or `NeoSwitch`) and its `SliderParameterAttachment` / `ButtonParameterAttachment` in `VocalContourEditor::Impl` ([src/PluginEditor.cpp](src/PluginEditor.cpp)).
4. Add unit coverage in [test/test_engine.cpp](test/test_engine.cpp).

### Adding a Timeline / Graph Interaction
1. Add any new `Drag` enum state in `GraphView` ([src/PluginEditor.cpp](src/PluginEditor.cpp)).
2. Handle hit-testing and cursor feedback in `GraphView::mouseMove` and `GraphView::mouseDown`.
3. Update `GraphView::applyDrag` and commit or clear state cleanly in `GraphView::mouseUp`.

---

## Key Architectural Invariants &amp; Pitfalls

- **Audio-thread lock-freedom:** Never allocate memory or block on a mutex in `processBlock` or `vc::Engine::process`. `captureBuf` is pre-allocated to `180 s` in `prepareToPlay`, and `RefPlan` / `Region` swaps use `try_lock()` plus off-thread trash rings.
- **Neumorphic shadows vs. JUCE clipping:** `juce::Component` clips painting to its own bounds. Card outer shadows are painted in `Root::paint()` behind each card, and button components reserve a `2px` margin around their visible outline so outer shadows do not clip.
- **MSVC UTF-8 string literals:** Always encode non-ASCII glyphs (`·`, `–`, `—`, `→`) via `juce::CharPointer_UTF8` rather than raw UTF-8 characters inside C++ string literals so MSVC without `/utf-8` never emits `Â·`.
- **JUCE 9 font APIs:** Use `juce::Font(juce::FontOptions(tf)).withHeight(h)` and `juce::GlyphArrangement::getStringWidth(...)` to avoid JUCE 9 deprecation/removal errors.
- **MSVC compiler heap limits:** Keep parallel MSBuild jobs low (`-j 2`) when compiling JUCE unity translation units to prevent `C1060: compiler is out of heap space`.
- **Zero-jitter graph rendering:** Vertical pitch bounds (`yLo`/`yHi`) are anchored to the full reference plan rather than the instantaneous visible window; horizontal playhead prediction is monotonic while playing; and `strokeSeries` samples at integer frame indices rather than screen pixels.
- **Empty history sentinel:** `vc::Engine::histFrame_` initializes slots to `-1`; callers like `latestHistory` must guard `f0 - d &gt;= 0`.

---

## Release Process

Releases are automated via [.github/workflows/release.yml](.github/workflows/release.yml) on tags matching:

```text
^v([0-9]+\.[0-9]+\.[0-9]+)(-(alpha|beta|rc)(\.[0-9]+)?)?$
```

Examples:
- `v1.0.0-alpha.1` &rarr; Pre-release (`Vocal Contour v1.0.0-alpha.1 (Alpha)`)
- `v1.0.0-beta.1` &rarr; Pre-release (`Vocal Contour v1.0.0-beta.1 (Beta)`)
- `v1.0.0-rc.1` &rarr; Pre-release (`Vocal Contour v1.0.0-rc.1 (RC)`)
- `v1.0.0` &rarr; Stable release (`Vocal Contour v1.0.0`)

CI enforces the tag format, syncs the base SemVer into `CMakeLists.txt`, `installer.nsi`, and `dist/NOTICE.txt`, runs `test/test_engine.cpp`, builds Release `VocalContour_VST3`, packages `.zip` + NSIS `-setup.exe` + `SHA256SUMS.txt`, and publishes the GitHub Release.
