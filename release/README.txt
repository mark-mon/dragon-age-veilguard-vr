Dragon Age: The Veilguard VR (DAVGVR) - version 1.0.4 (2026-12-10)
==================================================================
Native stereo VR for Dragon Age: The Veilguard (Steam, D3D12) through OpenXR: two real engine views per frame
(true 3D, not a flat screen), or the much faster Stereo Rebuild (the game draws one eye per frame and the other is
rebuilt from depth), head tracking, the HUD on its own panel, an in-headset settings menu, and foveated DLSS for extra
performance.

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
- F9 recentre, F10 show / hide the HUD panel, F8 cycle mode (stereo or rebuild / head-tracked mono / flat screen).

MENU HIGHLIGHTS
- View > Mode: Stereo (3D) - the game renders both eyes - or Stereo Rebuild (faster) - see STEREO REBUILD below.
  Switches live.
- Display > Render resolution "auto" + Render scale: the headset's own per-eye resolution x scale. Applied live
  (about a second after you stop changing it; the game window is resized).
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
- Frame pacing "Game" (default) lets SteamVR reprojection / motion smoothing work at the game's real frame rate.
- Display > Frame limit (refresh / N, default 1): holds the game to exactly the headset refresh (1) or half / a third
  of it (2 / 3, for frame generation), in step with the display. 0 = off judders in VR even at a high fps.

DEFAULT SETTINGS (what you get without changing anything; all are in the menu and in config.txt)
  View      Mode: Stereo (3D)                 World scale: 1.00 (life size)
            Rebuild: alternate eyes off, DLSS per eye off
            Level camera: on                  Pose latency: 1 frame          Swap eyes: off
            Camera closer / up / right: 0 m (the game's own camera)
  HUD       HUD on its own panel: on          Panel: 1.40 m wide, 1.50 m away, 0.05 m below eye level, world-anchored
  Display   Render resolution: auto (headset's per-eye size)                 Render scale: 1.00
            Frame pacing: Game (real fps)     Frame limit: 1 (= 90 fps @ 90 Hz)   Per-eye DLSS: on
            Sharpen (LumaSharpen): 0 (off)
  Foveated  Foveated DLSS: ON                                                Centre follows: image centre
            Centre width / height: 0.60 / 0.60                               Periphery smoothing (TAA): on
            Periphery DLSS (2nd pass): off    Show centre border: off
            VRS foveated rendering: off       VRS full-detail size 0.60, 2x2 size 2.00, 4x4 outside: off
  Menu      1.00 m away, 0.80 m wide, world-anchored; open with L3 + R3 held 0.3 s or Insert; Veilguard style
  Flat mode Virtual screen 3.2 m wide, 2.5 m away
  Debug     Effects crash guard: on
  (Upgrading from a test build? Delete config.txt once to get these defaults - an existing file is kept.)

NEW IN 1.0.4
- Stereo Rebuild (View > Mode > Stereo Rebuild): roughly 2-3x the frame rate of native stereo.
- Render resolution / scale changes apply live (no restart).
- Frame limit default 1 (full headset refresh) instead of 2.
- Crash, DLSS-failure and periphery fixes contributed by Indath; a second left-eye replay engine for native stereo to
  try (Debug > Left-eye replay engine: Classic / v2, restart needed) - v2 may help with a white or stale left eye at
  high render sizes or after menus. Stereo Rebuild always uses the classic engine.

STEREO REBUILD (1.0.4)
The game renders ONE view per frame with full post-processing and one DLSS pass; the other eye is rebuilt from that
image and its depth. Areas the drawn eye cannot see (just behind the edge of a near object) are filled in.
- On a 5090 at render scale 1.2: 90 fps where native stereo had to drop to 45. Dev PC, same scene: ~226 vs ~67 fps.
- View > "Rebuild: alternate eyes": off = the left eye is drawn every frame, the right always rebuilt. On = left and
  right are drawn on alternate frames (both eyes get real pixels every other frame; the rebuilt eye fills its gaps
  from its own previous frame).
- View > "Rebuild: DLSS per eye" (alternate only): each eye keeps its own DLSS history. Fast-moving characters may
  trail a little; compare both.
- Debug > "Rebuild: tint filled gaps" shows which pixels were filled in.
- Needs DLSS (the depth comes from the DLSS inputs); without it the image is shown in both eyes (mono).
- Small artifacts can show at the edges of near objects (hair, hands) - that is the trade for the speed.
- If you picked the v2 replay engine, switching to Stereo Rebuild needs a game restart (head-tracked mono until then).

RECOMMENDED SETUP
- Stereo Rebuild + Frame limit 1: full headset refresh on a strong GPU. Raise the render scale while it holds 90.
- Native stereo (two full views per frame) is much heavier: Frame limit 2 (a steady 45 fps at 90 Hz; on a 5090 45 fps at
  ~70 % GPU versus 36 fps at 98 % unlimited) plus OFXR-Bridge frame generation 2x -> 90 fps in the headset. Without
  it, SteamVR Motion Smoothing / Oculus ASW can fill the gaps - Frame pacing must stay on "Game" for either.
- Foveated DLSS on, render scale 1.0 to start; then raise it while GPU use stays below ~85 %. Stay at or below ~1.25
  in native stereo - see known issues.
- Frame limit 0 (off) is for measuring only: an uncapped game delivers frames out of step with the headset and
  judders even at a high fps.

KNOWN ISSUES / CAVEATS
- POST PROCESSING MUST STAY ON LOW. At Medium or above the left eye can turn white in both the UI and gameplay, and
  VRAM use rises sharply. The mod replays the game's own final post-processing chain for the left eye; the game has
  no supported "off" level, so Low (plus Depth of Field / Motion Blur / Vignette off) is the intended setting.
- TOO HIGH A RENDER RESOLUTION CAN BREAK THE STEREO EFFECT. Above roughly 4300 pixels of height per eye (e.g. render
  scale 1.3 on a ~3400 px-tall headset) the left eye's picture comes out shifted and the 3D effect falls apart.
  If the depth looks wrong or one eye looks offset / smeared at the edge, LOWER the render scale (1.25 was fine
  on an RTX 5090 at 5000 px per eye). (Native stereo; render_max_height caps auto at 4300 px.)
- Native (no upscaler) mode has no stereo - use DLSS (best), FSR or XeSS. Stereo Rebuild needs DLSS.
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
    Stereo Rebuild method after Rift Apart VR's depth-based frame warp (MIT, scubasteve2365), shader written for
              this mod.
  The licence texts are in THIRD_PARTY_NOTICES.md and in the licenses folder of this zip.
- No game files are included. Dragon Age: The Veilguard is a trademark of Electronic Arts Inc. This is an
  unofficial fan mod; it is not affiliated with or endorsed by EA or BioWare.

