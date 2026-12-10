# Dragon Age: The Veilguard VR

Native stereo VR for **Dragon Age: The Veilguard** (Steam, D3D12) through OpenXR. It is a proxy `version.dll`
that loads next to the game.

- **True 3D:** the engine renders two views per frame. The left eye replays the game's post-processing over its own
  DLSS output. Head tracking is tied to the exact frame each pose was rendered for.
- **Stereo Rebuild:** the game renders one view per frame and the other eye is rebuilt from its image and depth
  (left every frame, or alternating eyes, optionally with per-eye DLSS) - roughly 2-3x the frame rate.
- **Upscalers:** per-eye DLSS through Streamline. FSR and XeSS also work.
- **HUD and menu:** the HUD sits on its own panel (cutscene letterbox bars removed), and there is a settings menu in
  the headset (hold L3 + R3, or press Insert).
- **Foveated DLSS:** DLSS reconstructs only the centre of each eye; the periphery gets cheap upscaling plus temporal
  smoothing. The centre can follow OpenXR eye tracking.
- **VRS foveated rendering:** experimental.
- **Extras:** LumaSharpen, frame pacing and a frame limiter for SteamVR motion smoothing or frame generation.

## Download / install

Get the latest `DAVGVR_*.zip` from [Releases](../../releases). Copy `version.dll` and `openxr_loader.dll` into the game
folder (next to `Dragon Age The Veilguard.exe`), start the game, then your VR runtime.
Use DLSS Swapper to swap in a DLSS 4.5 DLL, because the game's included 3.7 DLL makes the right eye jaggy.
Full player notes are in [release/README.txt](release/README.txt). They cover:
- requirements: DLSS / FSR / XeSS upscaling, frame generation off
- controls
- the menu and default settings
- known issues

**Recommended setup:** Stereo Rebuild with frame limit 1 (the default: the game held to the headset refresh) for full
refresh on a strong GPU. Native stereo is much heavier: frame limit 2 (a steady 45 fps at 90 Hz) plus OFXR-Bridge 2x
frame generation. Foveated DLSS is on, starting at render scale 1.0. In the game's graphics
settings keep **Post Processing at Low** (Medium and above can white out the left eye and raise VRAM use sharply),
with Depth of Field, Motion Blur and Vignette off.

**Caveat:** too high a render resolution (roughly above 4300 px of eye height) breaks the left eye and the stereo
effect in native stereo. If depth looks wrong, lower the render scale (it applies live).

## Game updates

The engine functions the mod hooks or calls (view building and the RenderView helpers) are found by wildcard byte
signatures at start-up (`src/resolver.cpp`), not fixed addresses. Each signature must match exactly once. Results
are cached per exe build (size and timestamp) in `DAVGVR\offsets.txt`. A failed signature disables only that
feature and is logged. `tools/siggen*.py` regenerate signatures from an exe memory image.

## Building

The source was cross-built from Linux with clang-cl + lld-link against an MSVC / Windows SDK sysroot. `build.sh`
expects a toolchain wrapper at `$TC/build.sh`; the default is `/home/claude/tc`. Output goes to
`dist/version.dll`, `dist/version.pdb` and `dist/openxr_loader.dll`. The sources also build with MSVC: compile
everything listed in `build.sh` into a DLL with `src/exports.def`.

**Windows / Visual Studio:** open an *x64 Native Tools Command Prompt* and run `build_msvc.cmd` → `dist\version.dll`
(and `dist\openxr_loader.dll`). With CMake instead: `cmake -B build-cmake -A x64` then
`cmake --build build-cmake --config Release` → `build-cmake\dist\version.dll`.

### What goes into a release zip

Because the zip ships binaries, it must carry the licence material with it (GPL-3.0 §6, BSD-2 binary clause,
Apache-2.0 §4, SIL OFL 1.1). A `DAVGVR_X.Y.zip` contains:

| File | From |
| --- | --- |
| `version.dll` | `dist/version.dll` |
| `openxr_loader.dll` | `third_party/openxr_loader/x64/bin/openxr_loader.dll` |
| `README.txt` | `release/README.txt` |
| `LICENSE` | repository root (GPL-3.0) |
| `THIRD_PARTY_NOTICES.md` | repository root |
| `licenses/LICENSE-APACHE-2.0.txt` | `third_party/openxr_loader/LICENSE` |
| `licenses/OFL-Marcellus.txt`, `OFL-MarcellusSC.txt`, `OFL-Cinzel.txt` | `third_party/fonts/` |

Tag the commit the DLLs were built from (`vX.Y`) and attach the zip to that tag's release, so the corresponding
source is always one click away.

## Layout

| Path | Contents |
|---|---|
| `src/` | The mod. `fbview.cpp` (engine views and stereo poses), `replay.cpp` (left-eye post-process replay), `slhook.cpp` (Streamline / DLSS), `fovdlss.cpp` (foveated DLSS), `vrs.cpp`, `xr_host.cpp` (OpenXR), `menu.cpp` |
| `vrkit/` | Settings menu (Dear ImGui), Veilguard-styled (fonts in `third_party/fonts`, SIL OFL) |
| `third_party/` | MinHook, OpenXR headers, OpenXR loader (x64), menu fonts (OFL) |
| `tools/` | Reverse-engineering helpers |
| `build.sh`, `build_msvc.cmd`, `CMakeLists.txt` | Build scripts (Linux cross build, Visual Studio, CMake) |
| `LICENSE`, `THIRD_PARTY_NOTICES.md` | Licence (GPL-3.0) and third-party notices |
| `FINDINGS.md` | Development notes: engine structures, every fix and test |

## Licence

Free software under the **GNU General Public License, version 3.0** (GPL-3.0); the full text is in [LICENSE](LICENSE),
the notices for everything bundled with it in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

    Dragon Age: The Veilguard VR (DAVGVR)
    Copyright (C) 2026 mark-mon
    Includes changes Copyright (C) 2026 Indath

**Contributions merged in 1.0.4** from [Indath's fork](https://github.com/Indath/dragon-age-veilguard-vr): right-eye
DLSS failure handling with per-eye fallback, the periphery TAA jitter fix and centre-preset choice, `render_max_height`,
crash diagnostics (thread breadcrumbs, crash-safe logging), camera offset and experimental HUD anchors, `left_eye_mono`,
the MSVC / CMake build files, and the reworked left-eye replay as a second engine (`stereo_replay_engine = v2`,
`src/replay_v2.cpp`; the original is `src/replay_classic.cpp`, the default).

**Corresponding source.** Every release is built from a tagged commit (`vX.Y.Z`); that tag is the exact source of the
DLLs in the release zip.

## Credits

- [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2)
- [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK) (Apache-2.0)
- [Dear ImGui](https://github.com/ocornut/imgui) (MIT)
- Marcellus, Marcellus SC and Cinzel fonts (SIL Open Font License 1.1)
- The foveated DLSS idea comes from [Cheeky Foveated DLSS](https://github.com/ClarkCheekyKent/CheekyFoveatedDLSS).
  This is an independent implementation on the public NGX API.

Dragon Age: The Veilguard is a trademark of Electronic Arts Inc. This project is an unofficial fan mod, not
affiliated with or endorsed by EA or BioWare. No game files are included.
