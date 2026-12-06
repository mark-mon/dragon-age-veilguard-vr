# Licences and third-party notices

Dragon Age: The Veilguard VR (DAVGVR) by **mark-mon** (<https://github.com/mark-mon/dragon-age-veilguard-vr>),
licensed under the **GNU General Public License, version 3.0** (GPL-3.0). The full text is in [`LICENSE`](LICENSE).

    Dragon Age: The Veilguard VR (DAVGVR)
    Copyright (C) 2026 mark-mon
    Includes changes Copyright (C) 2026 Indath

    This program is free software: you can redistribute it and/or modify it under the terms of the GNU General
    Public License as published by the Free Software Foundation, version 3 of the License.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the
    implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License
    for more details.

    You should have received a copy of the GNU General Public License along with this program. If not, see
    <https://www.gnu.org/licenses/>.

Every source file in `src/` and `vrkit/` carries an `SPDX-License-Identifier: GPL-3.0-only` tag.

## Origin and contributions (GPL-3.0 section 5a)

**Project:** Dragon Age: The Veilguard VR by mark-mon - <https://github.com/mark-mon/dragon-age-veilguard-vr>
(`Copyright (C) 2026 mark-mon`, GPL-3.0).

**Derivation:**

- **Star Ocean: The Divine Force VR mod** (`so6vr`, <https://github.com/mark-mon/Star_Ocean_The_Divine_Force_VR>) -
  `src/xr_host.cpp` follows that mod's `xr_runtime.cpp` structure (OpenXR session, frame loop, swapchain hand-off).
- **Dragon Age: Inquisition VR** (<https://github.com/mark-mon/dragon-age-inquisition-vr>, GPL-3.0) - the `vrkit/`
  settings-menu layer and the general mod skeleton come from that code base, which in turn shares a code base with the
  Mass Effect: Andromeda VR mod.
- **Cheeky Foveated DLSS** (<https://github.com/ClarkCheekyKent/CheekyFoveatedDLSS>, GPL-3.0) - the foveated-DLSS
  approach is based on that project. `src/fovdlss.cpp` is an independent implementation on the public NVIDIA NGX API;
  no code was copied from it.
- **Stereo Rebuild** (`src/rebuild.cpp`, `vr_mode = rebuild`) - the method (forward splat of the drawn eye's depth into
  the other eye, then a resolve that looks each pixel up in the drawn eye, with gaps filled from the background side)
  follows **Rift Apart VR**'s "Frame Warp, Depth Based" by scubasteve2365 (<https://github.com/scubasteve2365/RiftApartVR>,
  MIT licence, notice below) as ported to **Crimson Desert VR** (<https://github.com/mark-mon/crimson-desert-vr>) and its
  1.4.x "Stereo Rebuild" (left-every-frame gap fill). The shader in `src/rebuild.cpp` was written for this mod.

      RiftApartVR - Copyright (c) 2026 scubasteve2365 - MIT License
      Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
      documentation files (the "Software"), to deal in the Software without restriction, including without limitation
      the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and
      to permit persons to whom the Software is furnished to do so, subject to the following conditions: The above
      copyright notice and this permission notice shall be included in all copies or substantial portions of the
      Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT
      LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT
      SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
      OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
      DEALINGS IN THE SOFTWARE.

**Changes by Indath (fork https://github.com/Indath/dragon-age-veilguard-vr, 2026-11-17 to 2026-12-05), merged in 1.0.4:**

- **Crash guard** (`src/crash.cpp`, `crash_guard`): survives the engine's null binding object in the descriptor fill
  (`exe+1C46C2F`) instead of dying in the render thread; logs the faulting call. Upstream `1.0.2` added an equivalent
  hook for the same bug (`crash_guard_emitter`, `src/gameguards.cpp`); 1.0.4 keeps both - the hook skips the slot first;
  the exception-based guard is off by default (`crash_guard = 1` enables it as a backstop).
- **Right-eye DLSS failure handling** (`src/slhook.cpp`, `per_eye_dlss_fallback`): counts failed right-eye DLSS
  evaluates, logs them, and falls back per eye instead of leaving the right eye black or the frame rate collapsing
  (the fps "cliffs" at high render sizes).
- **Left-eye replay rework** (`src/replay_v2.cpp`, the largest change; in 1.0.4 a second engine selected with
  `stereo_replay_engine = v2`, the original stays the default as `src/replay_classic.cpp`): left-eye inputs / depth / view constants are
  applied into the replay; new `stereo_replay_*` options (snapshot modes, snapshot epoch/rbw, eye probe, start shift,
  debug); shared exposure / luminance inputs are copied from the exact left source and never guessed, which fixes the
  white left eye on UI and post-processing graphs.
- **Periphery TAA jitter fix + centre preset knobs** (`src/fovdlss.cpp`, `fov_dlss_taa_jitter`, `fov_dlss_taa_blend`,
  `fov_dlss_centre_preset`): removes the "AA broken around characters' heads / hair" artifact at the foveated
  boundary, and the fire / fireflies / floating specks that differed between the eyes.
- **Camera offset controls** (`camera_forward`, `camera_right`, `camera_up`, 2026-11-26): moves the render camera in
  the game camera's own frame, giving a closer third-person view or an at-the-head first-person view.
- **HUD anchors** (`src/xr_host.cpp`, `src/fbview.cpp`, `hud_anchor`): experimental game-view and camera-fixed anchors
  (`FbViewHudPose*`), re-anchored after a recentre, plus the `hud_anchor` menu wiring.
- **Render-size and eye controls**: `render_max_height` (caps the eye height, since above ~4300 px the left eye and the
  stereo effect break) and `left_eye_mono` / mono-left fallback.
- **Logging**: extra `src/log.cpp` / `log.h` detail (resolver results, replay build marker, per-eye DLSS counters).
- **Licensing files**: `LICENSE`, this file, SPDX headers, `build_msvc.cmd` and the release packaging notes.

Per-change dates, measurements and the reasoning behind each fix are in [`FINDINGS.md`](FINDINGS.md) (sections dated
17-26 November and 5 December 2026) and in the fork's git history, which is the authoritative record of the diff
against upstream.

## Dear ImGui

Source: <https://github.com/ocornut/imgui> (included in `vrkit/third_party/imgui`)

```
The MIT License (MIT)

Copyright (c) 2014-2024 Omar Cornut

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

Dear ImGui bundles `imstb_rectpack.h`, `imstb_textedit.h` and `imstb_truetype.h` from
<https://github.com/nothings/stb> (MIT or public domain, Copyright (c) 2017 Sean Barrett); the licence text is at the
end of each header.

## MinHook (and the Hacker Disassembler Engine)

Source: <https://github.com/TsudaKageyu/minhook> (`third_party/minhook`, statically linked into `version.dll`)

```
MinHook - The Minimalistic API Hooking Library for x64/x86
Copyright (C) 2009-2017 Tsuda Kageyu.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

 1. Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.
 2. Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in the
    documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER
OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

MinHook contains the Hacker Disassembler Engine (HDE32/HDE64), Copyright (c) 2008-2009 Vyacheslav Patkov, also under
the 2-clause BSD licence above; the full text is in `third_party/minhook/LICENSE.txt`.

## OpenXR SDK (headers) and OpenXR loader

Source: <https://github.com/KhronosGroup/OpenXR-SDK>. Copyright (c) 2017-2025 The Khronos Group Inc.

- Headers in `third_party/openxr/include` are used at build time and are dual licensed **Apache-2.0 OR MIT**
  (see the SPDX tag at the top of each header).
- `third_party/openxr_loader/x64/bin/openxr_loader.dll` is redistributed unchanged with the releases under the
  **Apache License, Version 2.0**. The licence text is in `third_party/openxr_loader/LICENSE`
  (<https://www.apache.org/licenses/LICENSE-2.0>).

## Fonts (SIL Open Font License 1.1)

The in-headset menu embeds three fonts, compiled into the DLL as byte arrays from `src/menu_fonts.inc`:

| Font | File | Licence |
| --- | --- | --- |
| Marcellus | `third_party/fonts/Marcellus-Regular.ttf` | SIL OFL 1.1 (`third_party/fonts/OFL-Marcellus.txt`) |
| Marcellus SC | `third_party/fonts/MarcellusSC-Regular.ttf` | SIL OFL 1.1 (`third_party/fonts/OFL-MarcellusSC.txt`) |
| Cinzel | `third_party/fonts/Cinzel-Regular.ttf` | SIL OFL 1.1 (`third_party/fonts/OFL-Cinzel.txt`) |

`third_party/fonts/README.txt` lists where each font came from. The fonts are not covered by the GPL that applies to
this mod's own code, and the OFL files above must be shipped with any binary that embeds them.

## Trademarks and game files

No game code, data or assets are included in this repository or in the releases. `version.dll` is an original
implementation that runs inside the game's process; you need your own copy of Windows, the MSVC toolchain, the
OpenXR SDK and the game.

Dragon Age: The Veilguard is a trademark of Electronic Arts Inc. This project is an unofficial fan mod and is not
affiliated with or endorsed by EA or BioWare.


