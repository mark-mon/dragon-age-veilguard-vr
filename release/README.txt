Dragon Age: The Veilguard VR (DAVGVR) - version 1.0.4 (2026-12-05)
==================================================================
Native stereo VR for Dragon Age: The Veilguard (Steam, D3D12) through OpenXR: two real engine views per frame
(true 3D, not a flat screen), head tracking, the HUD on its own panel, an in-headset settings menu, and foveated
DLSS for extra performance.

REQUIREMENTS
- An OpenXR runtime (SteamVR, Virtual Desktop / VDXR, Oculus, WMR ...) and a strong NVIDIA RTX GPU (DLSS).
- In the game's graphics settings:
    Upscaling: DLSS (recommended). FSR / XeSS also give stereo; "no upscaler" (native) does NOT give stereo.
    Frame generation: OFF.   Display mode: windowed or borderless (the mod resizes the window to the VR size).
    Post Processing: Low. Medium / High / Ultra can make the left eye white in gameplay and the UI, and use much more VRAM.
    Depth of Field: OFF.   Motion Blur: OFF.   Vignette: OFF.
- Use DLSS Swapper to swap in a DLSS 4.5 DLL, because the game's included 3.7 DLL makes the right eye jaggy.
  (davgvr.log shows the DLSS version in use.)

INSTALL
1. Copy version.dll and openxr_loader.dll into the game folder:
   ...\steamapps\common\Dragon Age The Veilguard  (next to "Dragon Age The Veilguard.exe")
2. Start the game, then start your VR runtime / put the headset on. config.txt is created on the first run.
Uninstall: delete version.dll, openxr_loader.dll (and config.txt, davgvr.log, the DAVGVR folder).

CONTROLS
- Settings menu: hold L3 + R3 (both stick clicks) on the gamepad, or press Insert. D-pad / arrows to move,
  A / Enter to change, B / Backspace to go back. Changes are saved to config.txt.
- F9 recentre, F10 show / hide the HUD panel, F8 cycle mode (stereo / head-tracked mono / flat screen).

MENU HIGHLIGHTS
- Display > Render resolution "auto" + Render scale: the headset's own per-eye resolution x scale.
  Applied at the next game start (the window size is set once per launch).
- Display > Per-eye DLSS: keep ON (otherwise both eyes share a DLSS history = ghosting).
- Display > Sharpen (LumaSharpen) 0 - 5.
- Foveated DLSS > Foveated DLSS (upscaling) - ON by default: DLSS reconstructs only the centre of
  each eye (centre width / height, default 0.6), the periphery gets a cheap upscale + temporal smoothing. Big GPU saving, hard to notice in the headset.
  "Centre follows: Eye tracking" uses OpenXR eye tracking (XR_EXT_eye_gaze_interaction) on headsets that offer it.
  "Show centre border" draws the centre region in red.
  Keep "Periphery smoothing (TAA)" ON (it is the only antialiasing outside the centre; "Periphery new-frame blend"
  and "Periphery jitter fix" tune it), and "Centre DLSS preset" (game / J / K / M) if hair or foliage shimmers.
- Foveated DLSS > VRS foveated rendering: experimental, small gain (coarser shading toward the edges).
- View > Camera closer (m) / Camera up (m) / Camera right (m), default 0: moves the render camera in the game
  camera's own frame, in game metres. 1.0 - 2.0 pulls the third-person camera towards the character; ~2.2 puts it at
  the head, i.e. a first-person view (the head / hair mesh is then in front of the eye and your body is visible when
  you look down). The game keeps its own camera for aiming, interaction and cutscene framing, so large values put the
  reticle / interaction rays off what you see, and cutscene cameras get the same shift.
- HUD: panel size / distance / height, world- or head-anchored. Cutscene letterbox bars are removed from the panel.
- Frame pacing "Game" (default) lets SteamVR reprojection / motion smoothing work at the game's real frame rate;
  Frame limit (refresh / N, default 2) gives a steady cadence for frame generation tools.

DEFAULT SETTINGS (what you get without changing anything; all are in the menu and in config.txt)
  View      Mode: Stereo (3D)                 World scale: 1.00 (life size)
            Level camera: on                  Pose latency: 1 frame          Swap eyes: off
            Camera closer / up / right: 0 m (the game's own camera)
  HUD       HUD on its own panel: on          Panel: 1.40 m wide, 1.50 m away, 0.05 m below eye level, world-anchored
  Display   Render resolution: auto (headset's per-eye size)                 Render scale: 1.00
            Frame pacing: Game (real fps)     Frame limit: 2 (= 45 fps @ 90 Hz)   Per-eye DLSS: on
            Sharpen (LumaSharpen): 0 (off)
  Foveated  Foveated DLSS: ON                                                Centre follows: image centre
            Centre width / height: 0.60 / 0.60                               Periphery smoothing (TAA): on
            Periphery DLSS (2nd pass): off    Show centre border: off
            VRS foveated rendering: off       VRS full-detail size 0.60, 2x2 size 2.00, 4x4 outside: off
  Menu      1.00 m away, 0.80 m wide, world-anchored; open with L3 + R3 held 0.3 s or Insert; Veilguard style
  Flat mode Virtual screen 3.2 m wide, 2.5 m away
  Debug     Effects crash guard: on
  (Upgrading from a test build? Delete config.txt once to get these defaults - an existing file is kept.)

1.0.4: crash, DLSS-failure and periphery fixes contributed by Indath; a second left-eye replay engine to try
(Debug > Left-eye replay engine: Classic / v2, restart needed) - v2 may help with a white or stale left eye at high
render sizes or after menus. Report which one works better for you.

RECOMMENDED SETUP: N/2 + OFXR-BRIDGE (the defaults are set up for this)
This game is far too heavy for a native 90 fps in VR (two full views per frame). What plays well:
- Frame limit 2: the game runs at exactly half the headset refresh (45 fps at 90 Hz) with a steady cadence.
  On a 5090 this gave 45 fps at ~70 % GPU, versus 36 fps at 98 % GPU unlimited (the unlimited game and the VR
  compositor fight over the GPU).
- OFXR-Bridge frame generation 2x on top -> 90 fps in the headset. (Without it, SteamVR Motion Smoothing / Oculus
  ASW can fill the gaps instead - Frame pacing must stay on "Game" for either.)
- Foveated DLSS on, render scale 1.0 to start; then raise the render scale while GPU use stays below ~85 % at
  45 fps (missed frames show more with frame generation). Stay at or below ~1.25 - see known issues.
- Changing the Frame limit while playing once crashed the game - set it before loading a save.

KNOWN ISSUES / CAVEATS
- POST PROCESSING MUST STAY ON LOW. At Medium or above the left eye can turn white in both the UI and gameplay, and
  VRAM use rises sharply. The mod replays the game's own final post-processing chain for the left eye; the game has
  no supported "off" level, so Low (plus Depth of Field / Motion Blur / Vignette off) is the intended setting.
- TOO HIGH A RENDER RESOLUTION CAN BREAK THE STEREO EFFECT. Above roughly 4300 pixels of height per eye (e.g. render
  scale 1.3 on a ~3400 px-tall headset) the left eye's picture comes out shifted and the 3D effect falls apart.
  If the depth looks wrong or one eye looks offset / smeared at the edge, LOWER the render scale (1.25 was fine
  on an RTX 5090 at 5000 px per eye) and restart the game.
- A render resolution / scale change needs a game restart.
- Native (no upscaler) mode has no stereo - use DLSS (best), FSR or XeSS.
- Eye-tracked foveation was only tested with a simulated gaze (no eye-tracking headset here).
- It is a heavy game: two full views per frame. Use foveated DLSS, a DLSS performance mode and the render scale to
  find your balance.

MENU LOOK (1.0.3)
The VR settings menu is styled after the game's own menus (violet panel, copper lines, the violet diamond marker).
Its fonts are Marcellus and Cinzel (SIL Open Font License, see OFL-*.txt) - stand-ins for the game's own lettering.
menu_theme = plain in config.txt brings back the previous plain menu.

CRASH GUARD (1.0.2)
Debug > "Effects crash guard" (default on): the game's effects system can hand an empty resource slot to one of its
own functions and crash to desktop (seen twice in VR, a few minutes into play). The guard skips that slot instead -
at worst one effect draws with stale data for a frame. davgvr.log shows "guard: ... skipped" when it has stepped in.

GAME UPDATES / OTHER STORES (1.0.1)
The game functions the mod needs are found by byte signatures when the game starts (not fixed addresses), so a game
patch or the EA app version should keep working without a mod update. The results are cached per game build in
DAVGVR\offsets.txt. If a patch changes those functions too much, davgvr.log says "resolver: ... signature matched 0
times" and VR falls back to head-tracked mono (or the view hooks stay off) instead of crashing - please send the log.

LOGS / BUG REPORTS
davgvr.log in the game folder (plus anything in the DAVGVR folder after a "Debug > Dump ..." menu action).

LICENCE AND SOURCE CODE
Dragon Age: The Veilguard VR is free software under the GNU General Public License, version 3.0 (GPL-3.0).
    Dragon Age: The Veilguard VR (DAVGVR)
    Copyright (C) 2026 mark-mon
    Includes changes Copyright (C) 2026 Indath (https://github.com/Indath/dragon-age-veilguard-vr)
- The full licence text is in LICENSE in this zip and in the source repository.
- The complete source code of this build is the matching release tag (vX.Y.Z) at
  https://github.com/mark-mon/dragon-age-veilguard-vr   (build.sh, build_msvc.cmd or CMake - see README.md).
- Bundled third-party code and assets:
    MinHook - BSD 2-Clause, Copyright (C) 2009-2017 Tsuda Kageyu (and the Hacker Disassembler Engine,
              Copyright (c) 2008-2009 Vyacheslav Patkov), built into version.dll.
    OpenXR loader - Apache License 2.0, Copyright (c) The Khronos Group Inc. (openxr_loader.dll).
    Dear ImGui - MIT, Copyright (c) 2014-2024 Omar Cornut, built into version.dll.
    Marcellus, Marcellus SC and Cinzel fonts - SIL Open Font License 1.1, embedded in version.dll.
  The licence texts are in THIRD_PARTY_NOTICES.md and in the licenses folder of this zip.
- No game files are included. Dragon Age: The Veilguard is a trademark of Electronic Arts Inc. This is an
  unofficial fan mod; it is not affiliated with or endorsed by EA or BioWare.

