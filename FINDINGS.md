# Dragon Age: The Veilguard VR (DAVGVR) - findings

Project: D:\vrconversions\dragonageveilgard (agent\, davgvr\ source, builds\). Game: D:\SteamLibrary\steamapps\common\Dragon Age The Veilguard.
Next games in the series plan: Inquisition (Frostbite 2014, D3D11, 64-bit - closest to Mass Effect Andromeda),
Dragon Age 2 and Origins (Eclipse engine, 32-bit, D3D9 - xrbridge route). Keep game-independent code separate.

## Machines
- Dev/test PC GAMEPC5070: RTX 5070, SteamVR null driver (set by Enable-NullHmd, backup steamvr.vrsettings.davgbak), no headset.
- Final testing by the user on a separate PC with an RTX 5090. Steam account shared; user keeps Steam in offline mode.

## Executable (2026-10-29)
- `Dragon Age The Veilguard.exe`, 110 MB, Steam app 1845910, Frostbite **2021-2.3**, built 2025-01-15.
- Fixed base 0x140000000 (no DYNAMIC_BASE). SteamStub wrapper (`.bind` section, entry in .bind) but `.text` is not
  encrypted on disk (normal code statistics). Extra code section `ctr` (0xC25000 bytes) - unknown yet.
- Reflection sections `typeinfo` / `fieldinf` intact: `tools/fb21_sdk.py` dumps ~7000 types (from the disk image too;
  field type names need the runtime image).
  TypeInfoData: +0 name, +8 hash, +0xC u16 flags, +0xE u16 size, +0x10 GUID, +0x28 ?, +0x32 u16 field count,
  +0x38 runtime TypeInfo* (of the super class?), +0x40 fields. FieldInfoData 0x18: name, hash, u16 flags, u16 offset, TypeInfo*.
- D3D12 renderer lives in `Engine.Render.Core2.PlatformPcDx12.dll` (unprotected, exports DeviceInit / DeviceShutdown ...).
- Imports by name: VERSION.dll (exe and render DLL) -> **proxy = version.dll**; also DINPUT8, WINMM, dxgi, d3d11 (one call).
- Streamline (sl.interposer, DLSS, DLSS-G frame generation, Reflex, PCL), XeSS, FSR2 exports, NRD, Aftermath, DirectStorage.
- D3D12Core from System32 (no Agility SDK override in use).

## Agent route
- Launch via steam://rungameid/1845910; window up after ~2 s; BioWare logos; title "PRESS ANY BUTTON" at ~75-95 s.
- Space -> main menu with Continue highlighted -> Enter -> gameplay ~15 s later (Minrathous Streets, "Find Neve Gallus").
- Windowed 1920x1080 on this PC.

## XR bridge (D3D12) - src/xr_host.cpp (2026-10-29, written, not yet tested in game)
Game-independent; reusable for other D3D12 games (Inquisition is D3D11 -> use the SO6/MEA path there).
- XR thread ("davgvr XR") owns its own D3D11 device (d3d11.dll / dxgi.dll loaded from System32 by full path),
  created on the LUID from xrGetD3D11GraphicsRequirementsKHR, or the game's D3D12 adapter LUID when the runtime
  reports all zeros (SteamVR null driver). openxr_loader.dll is loaded from the game folder; missing loader / no
  headset never stops the game (retries every 2 s / 5 s). Frame loop at the headset rate, decoupled from the game.
- Hand-off: 3 shared textures (back buffer size + typed format), created on the XR D3D11 device with
  MISC_SHARED | SHARED_NTHANDLE and opened on the game's D3D12 device (OpenSharedHandle). Recreated at most once per
  0.5 s (SO6 lesson); old ones released only after our last copy on the game queue completed.
- Producer (render thread, Present hook, before the original Present): per-slot allocator + command list on the
  game device; back buffer PRESENT->COPY_SOURCE->PRESENT, shared texture COMMON->COPY_DEST->COMMON; recorded on the
  queue the swapchain presents on, so it runs after the game's rendering.
  Sync: queue->Wait(releaseFence, slotRelease[slot]) ; ECL(copy) ; Signal(frameFence, ++n) ; Signal(copyFence, ++c).
  XR thread: ctx4->Wait(frameFence, n) ; blit ; ctx4->Signal(releaseFence, ++r) ; slotRelease[slot] = r ; Flush.
  CPU side: the producer never picks the newest slot or the one being read; a slot whose previous copy (own
  copyFence) has not finished is skipped - the render thread never blocks.
- Swapchain -> queue: hooks on the real dxgi IDXGIFactory::CreateSwapChain (vtable slot 10),
  IDXGIFactory2::CreateSwapChainForHwnd (15) and CreateSwapChainForComposition (24) record the queue passed as the
  device. Fallback: the last DIRECT queue that called ExecuteCommandLists on the present thread (logged once).
- Colour: XR swapchain prefers R8G8B8A8_UNORM_SRGB (then BGRA sRGB; else 8-bit UNORM / R10G10B10A2 with a warning).
  Shader blit on the XR device: gamma-encoded UNORM source (R10G10B10A2 / 8-bit) is decoded to linear so the sRGB
  target re-encodes it (display matches the monitor); float sources are passed through.
- Theater: quad layer in LOCAL space, `screen_distance` (2.5), `screen_width` (3.2), `screen_height` (0.0).
  F9 recentres (screen in front of the current head yaw / position). `vr_enabled = 0` skips everything.
- Debug: `dump_frame = N` writes the swapchain image of the Nth new game frame; `DAVGVR\dumpscreen.trigger` the next
  one -> `DAVGVR\screen_NNN.bmp` (as submitted, display-encoded) + "mean level" in the log. `reload.trigger`
  re-applies the screen settings.
- Log lines: "xr: runtime ...", "xr: headset '...'", "xr: recommended eye size", "xr: session created; swapchain
  formats offered: ...", "xr: screen swapchain WxH format F", "xr: session state -> N", "xr: shared textures ...",
  "xr: producer ready ...", "xr: first frame handed over ...", "CreateSwapChainForHwnd: swapchain .. presents on
  queue ..", and every 10 s "xr stats: headset .. fps (.. with screen layer), new game frames ../s, xrWaitFrame .. ms
  | game frames published .., skipped .. busy / .. allocator".
- Test 005 (PC, null HMD): theater works first try - session runs, 0 skipped, colours match the monitor (dump mean ~40).

### Head-tracked output (xr_host, 2026-10-29, built, untested)
- **Recentred reference frame**: yaw-only rotation + position of the head, captured when the session starts, on F9
  and XrHostRecenter. The quad and every pose exchanged with the game side use it (recentred head looking ahead =
  origin facing -Z). `XrHostLocateEyesAt(t, views)`, `XrHostLocateEyes(views, frames)`, `XrHostPredictTime(frames)`
  return recentred poses; `XrHostHeadsetFov(fov[2])` = per-eye FOVs cached every headset frame.
- **Mono**: `XrHostSetFramePose(eyes[2])` before the frame's Present -> that back buffer is handed over with the poses
  (converted to LOCAL) and submitted as a projection layer (both views = the full image, own pose / FOV each).
  Frames without a pose are held (last head-tracked frame stays, "held" in the stats); after 10 in a row -> quad.
- **Stereo**: `XrHostPublishStereo(queue, left, right, state, eyes[2])` copies both eyes (CopyTextureRegion,
  source state -> COPY_SOURCE -> state) into a separate 2W x H shared ring ("stereo" set; the "screen" set stays at
  back buffer size, so switching modes never reallocates) -> projection layer with the two halves. The frame's
  Present then hands over nothing. Queue must be DIRECT. Work on a different queue than the previous hand-off first
  waits on our copy fence, so all fence signals stay ordered.
- One XR swapchain per set (screen / stereo). Log "xr: submitting quad (flat screen) | projection (mono) |
  projection (stereo)" on each change; stats line adds "(N stereo)" and "held N".
- Dumps: mono / flat one image; stereo the side-by-side image with "mean level left .. right ..".

## View pipeline (Frostbite 2021) - src/fbview.cpp (2026-10-29)
- `exe+29CCBC0` (per frame, job thread) -> `exe+29ABFE0 buildViews(out, matrixTable, frameCtx)`:
  out +0 entries (0x2080 each, capacity 15), +8 pointer array (entry+0x150), +0x10 count.
  Walks the registered view sources (max 15), for each: entry = zeroed, 6 RenderViews from the default
  constructor `exe+2A08AB0` + assignment `exe+2A083B0`, field defaults, then
  `exe+298C400 setupView(entry, viewIndex, r8, camParams, prevXf, curXf)` (args 5/6 on the stack), then the
  render-settings object at `*(exe+6207E90)` vtable +0x98 (applies GameRenderSettings: ForceFov, ...) and +0xA0,
  then the per-view matrix table row viewIndex*0x110 (4 rows = split-screen slots), then the pointer array.
- camParams: +0 xf, +0x48 physical lens block (+0x50 sensor 42.7x24 mm, +0x68 fovY rad used when +0xD2 != 0),
  +0x84 float2 -> view+0x90, +0x8C fovY (rad), +0xA8/+0xAC principal point (0.5, 0.5) -> view+0x104 (only in the
  fov path, +0xD2 == 0), +0xB4 near, +0xB8 aspect, +0xBC render target id -> entry+0x1F90, +0xC4 far,
  **+0xE8 viewport u16 x, y, w, h in output pixels** -> entry+0x1F88 (rescaled to render size by exe+29A3C43).
- Transforms (0x90): rows right, up, BACK, position (metres, +Y up); camera looks along -row2 (same as MEA).
- RenderView 0x540: +0 transform, +0x90 float2, +0xC0 lens, +0x100 fovY rad, +0x104 principal point, +0x110 near,
  +0x114 far, +0x118 aspect, +0x140 dirty, +0x2B0 fovX, matrices +0x2C0 / +0x340 / +0x480 / +0x4C0.
  Setters: 2A26900 fovY, 2A267C0 principal point, 2A269F0 near, 2A268E0 far, 2A26750 aspect, 2A274B0 transform,
  2A1AFA0 lens. Entry = 6 RenderViews (0x1F80) + params (+0x1F88 viewport, +0x1F90 target id, +0x1F94 index, ...).
- `exe+360CA2B` WorldRenderModule::setupViews consumes the entries (per-view render target via id +0x1F90).
- Settings: getSettings(*(exe+5F11A80), &TypeInfo) = exe+11D33A0; GameRenderSettings TypeInfo exe+6200380.
  SplitScreenTestViewMode / SplitScreenTestVrEnable / Stereo* fields are not read by any code (dead on PC).

## Head tracking (works, 2026-10-29 test 006)
- setupView hook, first view with index 0 per build = main camera. Camera = level(game camera) * head pose
  (OpenXR axes = Frostbite camera axes). fovY/aspect from the headset (symmetric, covering both eyes), written to
  cam+0x8C and cam+0x68. Previous transform = what we rendered last frame (motion vectors include head motion).
- Pose ring keyed by build serial; Present uses serial - pose_latency_frames (1). Mono projection layer.

## Native stereo (2026-10-29 tests 007-034) - two engine views + command-list replay
### Views (src/fbview.cpp)
- Appending a second view entry with the SAME view index 0: dark frame, 12-24 fps, then hang (per-view resources of
  slot 0 shared). **View index 1 (split-screen slot 1) renders fine**, ~105 builds/s vs 135 with one view (5070).
- The entry is built like the engine does: 6 RenderViews via 2A08AB0 + 2A083B0, `setupView(e1, 1, ...)`, registry
  vt+0x98 / +0xA0 (`*(exe+6207E90)`), forced update `exe+2A2A8E0(e1, exe+4E22A98, 0xF)`, matrix table row 1,
  `ptrs[1] = e1+0x150`, count = 2. Left eye = view 0, right eye = view 1.
- **The camera transform block has two matrices (+0x00 and +0x40); view matrices are built from +0x40.** Writing
  only +0x00 gave identical eyes. WriteXf writes both, ReadXf reads +0x40.
- Split-screen viewports in one target (cam+0xE8 halves) -> garbled green patch; abandoned.
### Getting the left eye out (src/replay.cpp)
- Both views render into the same full-size targets; the final stage (tonemap, UI composite, copy to the back
  buffer) runs ONCE, for the last view (right). The left eye is produced by replaying the game's own command lists:
  - In the ECL hook, DLSS outputs are found as output-size RGBA16F textures entering UAV: first in the frame = left,
    second = right. The batch is split where the left DLSS output leaves UAV and it is copied to `R.leftDlss` right
    away (later passes alias that memory - transient heaps).
  - Composite target = output-size R10G10B10A2 going COMMON->RENDER_TARGET (or a member of the known set).
  - Replay: execute [0..s), snapshot the range inputs (mode 2 = inputs only), execute [s..n); own list copies
    composite -> right eye, left DLSS -> the DLSS output, restores inputs (left copies of shared inputs preferred)
    and resource states; re-execute lists [s..compEnd]; publish (left = composite, right = saved copy).
  - Own command lists: ring of 12, fence-checked, never blocking. Clones released through a 10-frame graveyard
    (releasing in-flight clones hung the GPU).
- Replay start: s = list after the last DLSS dispatch. Starting one list early re-runs the right DLSS and both eyes
  match; with per-eye DLSS the right-eye DLSS sits in that list, so **`stereo_replay_start_shift` defaults to 1 when
  per-eye DLSS is on** (test 033 matrix: per-eye + shift 1 = clean left eye, real parallax, sharp).
### Per-eye DLSS (src/slhook.cpp)
- Shared DLSS history between the eyes ghosts the left eye (test 031). Streamline is hooked (slSetTag,
  slSetConstants, slEvaluateFeature, slGetFeatureFunction -> wrapped slDLSSSetOptions); the right eye goes to
  Streamline viewport 1 (ViewportHandle GUID begins 171B6435): tags route by a per-thread eye toggle corrected by the
  output-tag map from replay, constants by call order per frame token, evaluate swaps the ViewportHandle, options
  are copied to viewport 1.
- Test 033 (world_scale 20, Minrathous): per-eye off + shift 0 = ghosted left; per-eye off + shift 1 = clean but
  soft (history from the other eye); per-eye on + shift 0 = identical eyes; **per-eye on + shift 1 = correct**.
### Diagnostics
- Triggers in <game>\DAVGVR\: dumpscreen, reload, trace, inputs, slconst, dumpdlss (RGBA16F readback -> BMP).
- Log every 5 s: "stereo views" eye positions; replay/sl errors.

## Final stage / HUD (2026-10-29 test 036, `hudtrace.trigger`)
Last batch of the frame (ecl#33, ~79 lists), after the right view's DLSS (list 37):
- lists 39-61: post on output-size R11G11B10 (f26) targets (bloom chain 1x1 .. 1920x1080).
- lists 65-75: **UI** into an output-size **R8G8B8A8_UNORM_SRGB** (f29) target (cleared in 65, ~10 draws), plus a second
  f29 target used as intermediate (menus / blur).
- list 76-77: composite target (R10G10B10A2, f24) COMMON->RT, **one draw** = tonemapped scene + UI, then -> COMMON and
  CopyResource to the back buffer.
HUD layer (replay.cpp): UI target (test 045 readback, rt8_c0 = minimap / quest text, premultiplied alpha) = the
output-size RGBA8 texture that enters RENDER_TARGET in [replay start, composite) and is STILL a render target when the
composite list starts (that list itself makes it a shader resource; the intermediate f29 target ends as SRV and is
empty). The first rule "last RT->SRV" picked the empty intermediate (044). Game
pass: execute up to the composite list, own list copies the UI image out and overwrites it with a zeroed texture,
then the composite; the left replay does the same (blank only). XR host: third shared set "hud" (RGBA8) copied in the
same list as the eyes, own XR swapchain (sRGB, rgb decoded, alpha kept), quad layer with source alpha, premultiplied.
Config hud_layer / hud_width / hud_distance / hud_height / hud_anchor world|head / hud_premultiplied; F10 toggles.

## Keys
- F8 cycles vr_mode stereo -> head -> flat (render thread, foreground check; test 036 OK). F9 recentre. F10 HUD panel.

## Pitfall: both views can share one DLSS output texture (test 038)
The frame graph's transient allocator does not always give the two views different DLSS output textures. In test 038
(same build, same save) both views wrote the SAME RGBA16F texture: the old "second distinct texture = right" rule
found no right output (no replay range, every frame) and the texture->eye map sent both evaluates to Streamline
viewport 1 (slEvaluateFeature(vp 1) -> 20, green garbage). Fixes: right output = next output-size RGBA16F UAV write
after the left one was saved (same texture allowed); DLSS evaluate eye = call order per frame token (1st left, 2nd
right, like the constants), tag groups follow the last evaluate globally (views may run on different threads); the
texture map is only used when the two outputs differ.

## DLSS pass identification (tests 040-042)
The texture heuristic (first output-size RGBA16F entering UAV = left DLSS output) failed on some launches: another
pass matched first (041 run 1), or the right output had no barriers at all (041 run 3) -> no replay range, garbage.
Now slhook passes each DLSS evaluate's command list (SL CommandBuffer = ID3D12GraphicsCommandList*), eye (call order
per frame token) and output (ScalingOutputColor tag) to replay.cpp (ReplayNoteDlss); the list record carries it, so
the ECL hook knows exactly which list holds each view's DLSS. Left save after the left evaluate's list (or the output's
UAV exit), replay starts after the right evaluate's list (or the right output's UAV exit). Heuristic kept as fallback.

## HUD layer stability (tests 037-050)
- Switching the HUD layer on during startup (logos / title / loading: frames alternate with and without stereo) made the
  game quit a few seconds later (037, 043, 046) - no exception, no TDR event, no Application Error: Frostbite closes
  itself after a device-removed error. Now the HUD layer only engages after 200 consecutive stereo frames.
- Replay own command lists: the ring of 12 ran out with the HUD's extra lists ("own lists busy" -> frames without
  replay, HUD flicker): ring is 32 now.
- DRED (src/dred.cpp, config dred = 1): auto breadcrumbs + page fault + context enabled before any device exists;
  on a removed device (Present result or polled every 30 Presents) the unfinished command lists with the ops around
  the failing one and the page-fault allocations are logged ("dred:" lines). Our own lists / textures are named
  ("davgvr replay list N", "davgvr xr copy N", "davgvr hud copy", ...).

## Render resolution (src/window_size.cpp, test 051)
- The game renders at its window's client size (borderless windowed; swapchain follows WM_SIZE via ResizeBuffers).
  The window procedure is subclassed (WM_GETMINMAXINFO allows > monitor size, WM_WINDOWPOSCHANGING keeps the size) and
  the client area is set to the target once, on the window thread (posted message), after 600 presents in stereo.
- render_resolution = auto (16:9 at the headset's recommended eye height x render_scale) | WxH | game.
  Null HMD recommends 2748x2880 per eye -> auto x0.5 = 2560x1440: applied at the title screen, stereo + HUD layer fine
  (~100 fps on the 5070). 3200x1800 applied later IN GAME: right eye fine, LEFT EYE BLACK (not investigated) -> the
  size is applied only once per launch; later changes need a game restart.
- Every per-size resource re-creates itself (left DLSS copy, right eye, HUD copy, XR shared sets / swapchains).

## In-headset settings menu (stage 7, src/menu.cpp + vrkit/, test 053)
- vrkit (sharedtools) on the XR thread's own D3D11 device: MenuInit on the first headset frame, MenuFrame every
  frame (vrkit draws with its own device-context state), CopyResource of the R8G8B8A8_TYPELESS menu texture into an
  R8G8B8A8_UNORM_SRGB XR swapchain (usage TRANSFER_DST), quad layer last (on top), source alpha, premultiplied.
- Placement: vrkit QuadPlacer, world-anchored by default (captures head heading/position in LOCAL when it opens);
  head pose = midpoint of the two located eyes.
- Options are config keys; onChange writes every option into the in-memory Config (now mutex-protected, Set()) and
  calls XrHostApplyConfig + FbViewApplyConfig, so the menu reuses the normal apply paths. vr_mode is re-synced from
  the live mode (F8) whenever the menu is closed. Bools are saved as true / false (hud_layer accepts both).
- Build: vrkit + imgui sources, d3d11.lib d3dcompiler.lib (ImGui DX11 backend). DLL 2.2 MB.

## Crash fix 1 (2026-10-30, user's 5090 + Index-class HMD "lighthouse", recommended eye 3980x3424 -> 6086x3424)
- C0000374 heap corruption, detected in g_state.clear() (ReplayOnPresent) ~1 s after the HUD panel engaged. The game
  renders on several DIRECT queues ("composite rendered on queue A" then "... queue B" within 5 ms, test 056), from
  more than one thread; ReplayOnExecute / ReplayOnPresent shared their frame state without a lock.
- Fix: one recursive mutex around ReplayOnExecute and ReplayOnPresent (recursive: XrHostPublishStereo's own
  ExecuteCommandLists re-enters the hook). A filter "only the queue that renders the composite" broke stereo (test 055:
  it locked onto a start-up queue) and was removed.
- Both builds rebuilt: NOMENU=1 ./build.sh -> dist_nomenu (stage 6), ./build.sh -> dist (stage 7 with the menu).
- 2026-10-30 later: the user's 5090 BLUESCREENED with fix 1 (0-byte log). Suspects: DRED forced on (driver-side
  allocation tracking) at ~6086x3424 per eye. Fix 2: DRED default off (dred = 1 to enable), log committed to disk
  once a second by a below-normal-priority thread (FlushFileBuffers; log lines still only fflush to the CRT/OS cache).

## Fix 3 (2026-10-30): projection aspect, resize caches, game pacing, GPU timing (tests 057-059)
- The engine ignores cam+0xB8 aspect for the projection: it uses the viewport (16:9 render target). RenderView +0x118
  shows the requested aspect, but the images keep normal proportions in 16:9. So the submitted per-eye FOV is now
  fovY plus horizontal tan = tanY * viewport aspect (config fov_from_viewport, default 1). Before: Index-class HMD
  (L -47.8/+42.2, +-42.5) eye images squeezed 1.48x horizontally = weak depth. Null HMD (90x90): 121.3 deg submitted.
- Resource description cache (by address) now lives one frame; an output size change resets every per-resource replay
  cache. First in-game resize now keeps both eyes; a SECOND resize in a session still blacks the left eye (057), so
  the size is still applied once per launch (render_resolution_live = 1 to test).
- xr_pacing = game (default): XR thread waits (<= 100 ms) for a new published frame before xrWaitFrame; pose prediction
  extrapolates from the time of the last xrWaitFrame. xr stats then show headset fps = game fps (059: 67.5 = 67.5).
- GPU timing (059, 5070, 2560x1440/eye, per frame): left DLSS save 0.04 ms, left input copies 0.19 (77 MB), snapshots
  0.24 (77 MB), game post for the right eye 0.70, restore 0.32 (77 MB), left replay 0.67, XR hand-off 0.09; frame
  period 15.3 ms. The mod's own stereo work is ~1.6 ms (~10%): the cost is the engine's second full view.
- Fix 4 (test 060): frame limiter (src/limiter.cpp) in the Present hook: cadence = headset period (XrHostDisplayPeriodNs)
  x game_fps_divider, high-resolution waitable timer + 0.6 ms spin; restarts the cadence when the game falls behind.
  Dev PC: divider 2 -> 45.0 fps, 3 -> 30.0 fps, xr stats new game frames equal. For OFXR-Bridge 2x / 3x.
- Fix 5 (2026-10-30 evening): fix 3's fov_from_viewport was WRONG. User log 19:58 "proj check": view-projection x scale
  0.905 = 1/tan(47.8 deg) and RenderView fovX 1.668 rad = 2 atan(tan(42.5) * 1.203): the engine DOES use the aspect
  written to cam+0xB8. Reporting 116.9 deg (tanY * 16:9) stretched both eyes ~1.22x. Default back to off. The user's
  earlier "mono" (06:12) was most likely the stale resource-description cache after the auto resize (identical eyes).
  Dev dumps: disparity sign correct (near objects further right in the left eye, far ~0). Added swap_eyes (diagnostic).

## Fix 6 (2026-10-31): flat "z-3d" stereo at headset resolution (tests 061-100)
- Symptom (user, 5090, 6086x3424 per eye): depth weak / cardboard-like in game, world_scale 10 changed nothing. The user's
  log shows the engine eye cameras 0.72 m apart at world_scale 10 - camera offsets fine, the images were wrong.
- **Root cause: the output size.** Resize tests on the dev PC (same build, disparity measured on the dumps at world_scale 1
  and 4): 1920x1080, 2560x1440, 3840x2160 = correct stereo; 2048x1152, 3072x1728 (and the user's 6086x3424) = both eyes
  identical. The engine renders both views correctly at every size (left vs right DLSS outputs differ by 25-52 px on the
  ground at 3072 wide, test 078) but at the non-standard sizes the final composite does not follow the replayed left
  image: test 094 read back every output-size texture of the replay range before / after the left replay - the post
  colour (R11G11B10) holds the LEFT image after the replay, yet the composite comes out identical to the right eye.
  Exact mechanism not found yet (candidate: a copy / alternate path at non-mode sizes).
- Fix (superseded by Fix 7): render_resolution = auto snapped to the nearest verified 16:9 size (1920x1080, 2560x1440, 3840x2160);
  render_resolution_snap = 0 disables it; an explicit WxH that is not one of them logs a warning.
  5120x2880 crashed the 12 GB 5070 (test 097) - not in the list.
- Also fixed on the way:
  - crash in our left-save CopyResource (tests 065-068): list records keyed by command-list address are erased once
    executed; DLSS outputs held by reference (KeepAlive, 10 frames) - the per-eye "last tag" could name a texture the engine
    had already freed at a scene change. Streamline tags are never on the evaluate's command list (always the fallback).
  - SL tag routing by sequence only (the output-texture -> eye map went stale: transient outputs swap between views).
  - Left-input copies (post colour R11G11B10 + half-size) now taken right after the list where the LEFT view made them
    readable (after its evaluate, before later lists reuse the memory); only image inputs >= 1/4 output width, no depth
    (a depth buffer written late in the batch blackened the left eye, test 087), exposure etc. shared between the eyes.
  - Copies use CopyTextureRegion (mip 0) for the DLSS images; left-DLSS copy texture retired through the graveyard.
- Diagnostics added: dumpdlss.trigger now also writes raw_*.bin (RwithL, in*, compL, compR, range textures b*/a*) for
  offline decoding (R11G11B10 / R10G10B10A2); periodic "left inputs taken / restored" counters; "id batch / id list" lines.
- Dev PC agent: device_commit_files caches by staged path - stage every new build under a new folder name.

## Fix 7 (2026-11-01): any render size works - restore order (tests 101-109)
- The real cause of the identical eyes at "non-standard" sizes (Fix 6): **transient aliasing between a snapshot-restored
  input and a left-view input**. The restore list wrote the left post colour / left DLSS image first and then, in the same
  list, restored other inputs from their snapshots; at sizes where the frame graph places one of those inputs over the same
  memory, the snapshot (right-eye bytes) overwrote the left data. 1080p / 1440p / 2160p happened not to alias.
  Fix: restore pass 1 = state fixes + snapshot restores, pass 2 = left inputs, then the left DLSS image last.
  Test 108: 3072x1728 = full stereo (disparity scales with world_scale).
- Final-stage traces (hudtrace with dispatches / copies, tests 106 / 107) are structurally identical at 2560x1440 and
  3072x1728: the post draw into the R11G11B10 colour sits in the DLSS evaluate list right after the evaluate; replay
  starts at the next list; composite reads the post colour + bloom + UI (RGBA8) targets.
- render_resolution = auto now = the headset's recommended eye size x render_scale (any aspect); auto16x9 = old 16:9 at
  eye height; render_resolution_snap = 1 rounds to 1080p/1440p/2160p. Test 109 (null HMD 2748x2880 x 0.6 = 1648x1728,
  taller than wide): stereo correct, game HUD laid out correctly (round minimap), 60 s soak OK.
- Crash fix: Desc() / SnapIn() called GetDesc on last frame's replay inputs, which can be freed by a level load
  (test 105, VERSION+1AF51) - their descs are now stored while they are alive.
- Headset refresh: SteamVR's predicted display period jumps to 2x / 3x while it throttles; the refresh rate is now the
  shortest period seen (the limiter followed the throttled values: 33.7 / 21.3 fps at n/3 on the user's PC).
  Log: "xr: SteamVR throttled N% of headset frames" every 10 s.
- hudtrace now also logs Dispatch (counts, groups) and CopyResource / CopyTextureRegion (src -> dst) per list.

## Fix 8 (2026-11-02): noisy right eye - per-eye post history (test 114)
- User: right eye noisy / "something constantly moving", even with the head still; not on the title screen; per-eye DLSS
  off, render_scale and layout made no difference. Ruled out on the dev PC: Streamline frame tokens always carry exactly
  2 SetConstants + 2 evaluates (test 111); clipToPrevClip correct per eye, static and with simulated head yaw
  (debug_fake_head_yaw_deg, test 113); depthInverted 1, cameraMotionIncluded 1; MV / input colour / exposure tags are the
  same textures for both views (rewritten per view), depth differs.
- Cause (likely): the replayed range reads textures from the previous frame and rewrites them (temporal post history).
  The left replay runs after the right pass, so each eye read the other eye's history - a constant eye-offset mismatch.
- Fix: stereo_replay_history = 1 (default, menu Display "Per-eye post history"): history = range texture not touched
  before s this frame, first use a read, rewritten in the range, 2D >= 1/8 output width, no depth. After the right pass:
  copy -> histR, histL -> texture (left's from last frame); after the left replay: texture -> histL, histR -> texture.
  Found 3 at 1648x1728: two output-size RGBA8 (f27) + one half-size R11G11B10. GPU cost ~0.1 ms.
- Dev PC graphics settings may not enable the effect that showed it on the user's PC (dev dumps were clean either way).

## Fix 9 (2026-11-02): head-motion judder - exact frame / head-pose pairing (tests 115, 116)
- User: at a steady 45 fps (n/2) characters jump a few inches sideways when the head turns; in headset pacing (90 fps
  re-submits) the whole view sways by the same amount instead. = image submitted with the head pose of another frame.
- The old pairing took the pose ring entry "newest buildViews serial - pose_latency_frames". buildViews runs several times
  per rendered frame (other views), so that entry was essentially never the rendered frame: test 115 at n/2 with simulated
  head yaw - the rendered frame was 0 builds behind the newest in ~37% of frames and 4+ in the rest, never 1.
- Fix: Streamline SetConstants (1st call per frame token = left view) gives the camera position actually rendered;
  Evaluate(eye 0) attaches it to the command list (ReplayNoteDlssCam); fbview stores each build's left-view position
  (entry +0x30, floats 12..14) in the 64-entry pose ring; the replay publishes the ring entry with that exact position
  (FbViewStereoPosesForCam). Test 116: 450/450 frames matched, distance 0.000 (bit-exact), no fallbacks.
  Log: "fbview: frame/pose pairing by camera" every 10 s. Falls back to the latency rule if no entry matches.
- Per-view SCENE history (stereo_scene_history) attempted for the noisy right eye (noise follows the right IMAGE: swap eyes
  moves it; per-eye DLSS / post history: no change; not on the title screen) - test 115: the right view's scene spans
  several batches (its depth prepass runs before the batch with its DLSS), the swap put last frame's depth in -> broken
  right eye. Default OFF. Needs per-list swap points (first view-1 read after view 0 finished). Candidates found at
  1648x1728 output: render-size depth (f19) x2, quarter-size depth x2, render-size R11G11B10, output-size R11G11B10, RGBA16F.
- Generic (sharedtools candidate): pair submitted frames to head poses by an engine-side camera key, never by frame counts.

### Fix 9 follow-up (2026-11-02, tests 117-120)
- User on stage 12: "everything jumps" - worse. World-lock test (117): simulated yaw, 6 dumps per method, image shift of
  distant content vs yaw change of the SUBMITTED pose. Camera pairing: errors -55 / -62 / +89 px (~4-6 deg) in 3 of 5
  pairs; old latency rule: within +-11 px. Causes: (1) position-only key ties when the head turns in place -> added the
  forward vector; (2) Streamline frame tokens are a small reused ring and the lookup took the FIRST entry for a token, often
  an older frame's camera -> now the newest entry. Not yet re-verified: tests 118/119 - the game process started without a
  window and without loading the mod (EA app?), 120 found no game process.
- stage13: pose_pairing = latency (old rule) by default, camera pairing opt-in. world-lock script: scratchpad worldlock.py
  (dump pose lines "xr: dump pose" + phase correlation of the upper-centre band of the left eye).

### Fix 9 verified (2026-11-03, test 122; Smart App Control had blocked the DLL in 118-121)
- Tests 118/119 failed because Windows Smart App Control switched on and blocked the unsigned version.dll
  (0xC0E90002, CodeIntegrity events 3033/3077, "did not meet the Enterprise signing level"). User turned it off.
- World-lock test with an exact rotation model (worldlock2.py: 120x120 template at tangent x = -0.15 / 0 / +0.15, 30%
  height, predicted position after a pure yaw of the SUBMITTED pose difference, normalised cross-correlation search):
  camera pairing (with forward vector + newest-token fix): ratio measured/predicted 0.99-1.04 for all good matches;
  old latency rule: 1.13-1.15 in one pair (a wrong frame's pose), others ~1.0. Camera pairing is now the default.
- The "4 % smaller shift" from the first analysis was the linear (tangent-at-centre) approximation, not a FOV error:
  Streamline's cameraViewToClip is exactly the requested 90x90 (x scale 1.000, y 1.000) at a 1648x1728 viewport.
- Pairing stats now: rendered frame = newest build in 440 of 450 frames (n/2), the rest 1-4+ behind.
- 2026-11-03: user confirms on the 5090 + Index-class HMD - judder completely gone with stage 14.

## Fix 10 (2026-11-03): per-view scene history v2 (test 126) - for the noisy right eye
- Learned per frame from the barrier stream: phase 0 = up to the left DLSS evaluate list, phase 1 = after it up to the
  right evaluate list (the right view's work starts inside the left batch and spans several batches). Texture whose first
  access in both phases is a read and that is written in both, 2D, >= 1/16 output width = per-view history (kept 8 frames).
- Next frame: right before the list where view 1 first touches it (ECL wrapper EclWithSwaps, any batch): copy the texture
  -> H0 (left view's new), H1 (right view's own, last frame) -> texture; after the right evaluate batch: texture -> H1,
  H0 -> texture. Planned only if the first access is still a read.
- Test 126 (1648x1728): 16-18 textures, all render-size or quarter (depth f19 x6, RGBA8 x4, RGBA16F x3, R11G11B10 x2,
  R10G10B10A2, R16G16, R16): ~15 swaps + 15 restores per frame, right eye normal (no fog), stereo unchanged, ~1 ms GPU.
  Noise itself not reproducible on the dev PC (lower settings); user test pending. stereo_scene_history = true (default).

## Fix 11 (2026-11-03): right-eye DLSS inputs - tag groups routed by view identity (test 127)
- User (stage 15): per-eye scene history made no difference and broke the HUD / menus (now default OFF). The right eye
  looks like it has NO anti-aliasing (jaggies), not noise.
- User log: the two views' DLSS tag groups are recorded on DIFFERENT worker threads at the same time (same millisecond).
  Every SetTag call (one tag per call) picked its eye from the global g_nextTagEye, which only flips at an evaluate -> on a
  many-core CPU a group could be split between viewports 0 and 1: the right eye's DLSS got mixed inputs -> no stable
  history -> aliased. The dev PC (fewer cores) never interleaves, which is why it never reproduced.
- Fix: a group's eye is decided once at its first tag (depth, type 0) from depth texture -> eye, learned in replay.cpp from
  GPU execution order (1st DLSS evaluate executed in a frame = left view); kept for the group and its evaluate on that
  thread (thread_local t_grpEye). Fallback before learning: old order rule. Log every 10 s: "sl: tag groups by depth
  texture N, by order N | evaluates where the group's eye differs from the call order N" and "replay: evaluates whose
  recorded eye differs from the GPU order N" - non-zero counts on the user's PC = the old routing was wrong that often.
- Test 127 (dev PC): all groups routed by depth, 0 differences, stereo unchanged.

### Fix 11 FAILED on the user's PC (stage 16) - reverted (2026-11-04, test 130)
- User: stage 16 lost stereo ("flat screen with head tracking"). Log: 0 stereo replays,
  "evaluates whose recorded eye differs from the GPU order 413", "depth->eye relearned 827".
- Cause: on the user's 5090 the two views' depth textures swap every frame (the engine
  ping-pongs them), so routing by depth texture identity flip-flops and both evaluates
  land on the same eye. Depth identity is NOT a stable view key.
- Stage 17 (test 132 on dev PC: 650 stereo replays / 10 s, SPLIT 0): routing back to stage 14 (per-call g_nextTagEye, evaluate eye = token order).
  The tag-group logic stays only as a diagnostic: the 10 s report line
  "sl: DLSS tag groups N, SPLIT between the eyes' viewports N, evaluated on the other eye ..."
  tells whether concurrent tag recording mixes the eyes' DLSS inputs (aliased right eye theory).
- Per-eye scene history: menu label now "(experimental)", default off.

### Stage 17 user log + stage 18 (2026-11-04, test 133)
- User log (stage 17): SPLIT 0 -> tag groups are NOT split across threads (concurrency theory ruled out). But
  "evaluated on the other eye than they were tagged for" = 450 of 900 groups every 10 s (dev PC: 0): one group per frame
  is tagged under the other eye's "next eye" state -> the right viewport may hold stale / wrong inputs.
- Stage 18: config stereo_dlss_tag_routing = order | per_type (menu, live). per_type: k-th tag of each buffer type ->
  eye k&1, resync at the right evaluate. Report "sl: tags per buffer type left/right" (types 0 depth, 1 mvec, 3 colour,
  4 output, 13 exposure). Dev PC: 50/50 for all types in both modes, stereo kept (test 133).
- LumaSharpen (sharedtools\vrkit\lumasharpen.md) in the D3D11 eye blit (psDecode / psPass, not HUD), linear sampler
  s1, cbuffer b0 {sharpen, texel}. lumasharpen = 0..5 (menu), live. Dev PC dump: edge gradient 8.3 -> 13.1 at 1.5.
- DLSS OFF = no stereo (user): replay range + left output come from the Streamline DLSS evaluate. Game folder has
  libxess.dll (hookable) and Streamline; FSR / TAA are in the exe -> need a non-DLSS anchor.

## Fix 12 (2026-11-04): stereo without DLSS (tests 134-138)
- Upscaler setting: Documents\BioWare\Dragon Age The Veilguard\settings\ProfileOptions_profile,
  GstRender.UI_TemporalUpsampleMethod (2 = DLSS; 0 = native TAA at full size; 1 and 3 = the game's built-in upscalers,
  render 824x864 -> 1648x1728 on the dev PC; libxess.dll never loaded in any run). Tests restore the file.
- With DLSS off: 0 stereo replays (replay range came only from the Streamline evaluate).
- Trace (137): each view has ONE command list with the upscaler: >= 2 output-size textures enter UAV (history f10
  40>8, work f34/f28/f61), output = output-size RGBA16 (f9 typeless) that LEAVES UAV in that list without entering it
  there (method 1: f9 8>C0; method 3: f9 8>40, 40>C0). Histories f10 enter and leave in the same list.
- replay.cpp: when no Streamline was seen, such lists get synthetic dlEye (1st per frame = left), dlOut = that output,
  dlEv = UINT32_MAX (skip the evaluate-barrier search); slMode = g_slSeen || g_upSeen.
- Test 138: methods 1 and 3: 650-760 stereo replays / 10 s, HUD layer on, dumps: correct stereo, L/R sharpness equal.
- Open: method 0 (native TAA, no output-size upscale) - no anchor yet; pose pairing falls back to latency without the
  Streamline camera.

### Stage 18/19 user log (2026-11-04)
- "Right-eye DLSS inputs" per-type routing: with per-eye DLSS ON every buffer type is 450/450 in BOTH modes (and the
  user saw no difference) -> DLSS tag routing is ruled out as the cause of the aliased right eye.
- No stereo without DLSS on the user PC: the upscaler was switched in-game; g_slSeen was sticky, so barrier detection
  never started. Stage 20: SlRecent() / UpRecent() = an evaluate / barrier-found upscaler in the last 30 frames.
- Test 139: DLSS (method 2) and method 1 still 670-750 stereo replays / 10 s.
- LumaSharpen confirmed by the user ("works great").

## Fix 13 (2026-11-04): user stage 20 results + FSR judder, per-eye swapchains (tests 140-144)
- User: right-eye noise GONE with FSR and XeSS (game's own upscalers) -> the aliased right eye is DLSS-specific, not the
  replay. Judder back in FSR / XeSS (no Streamline camera). No VR with no upscaler (UI_AntiAliasing 0: no temporal pass,
  trace shows no output-size UAV upscaler list at all).
- Test 140: the view matrices the mod copies for the right view (entry +0x480 / +0x4c0 and the per-view table rows) equal
  the builder's for the left - no jitter in these (they are view matrices). Jitter question open: stage 21 test option
  stereo_dlss_right_jitter = game | zero | negate | previous (overrides the 2nd SetConstants per token, floats 80/81).
- Per-eye swapchains: g_sc[1] = left eye, g_scR = right eye, both eye-sized; the shared texture stays 2-eye (side by side
  unless > 16384). Blit shader gets a uv rect (cbuffer uvr). Dump composes both eyes. User's 4776x4108 x2 had exceeded the
  SteamVR max 8192 either way (log error). Test 142: 2 x 4120 = 8240 wide works.
- Test 141: render_scale 1.5 -> 4122 wide, the game padded its DLSS output to 4124 -> replay refused ("left DLSS output is
  4124x4320, output is 4122x4320"). Auto sizes now rounded to multiples of 8.
- Pairing without Streamline: each command list is stamped at Reset with the newest main build serial
  (FbViewNewestSerial); the left upscaler list's stamp picks the ring entry (FbViewStereoPosesForSerial). Config
  pose_pairing_stamp (default on). Test 144 (FSR, fake yaw 8 deg, n/2): stamp ratios 0.97-1.05 on all good matches;
  latency rule 1.10-1.13 / 0.93-0.95 and one 2x pair. In DLSS mode the log compares stamp vs camera pairing
  ("command-list stamp vs camera pairing").

## Fix 14 (2026-11-04): intermittent start-up exit (tests 145-150)
- User: every other launch the game closes before VR; log ends right after the swapchain vtable hooks. Dev PC test 130
  identical. No exception, no Windows crash record (145), and exit tracing (ExitProcess / TerminateProcess(self) /
  RtlExitUserProcess hooks) logged nothing -> killed outside the normal exit path.
- 146: 4/5 launches died DURING our dummy D3D12 device / DXGI factory / swapchain creation (InitThread, parallel to the
  game's own device + NGX / Streamline init). 148 (dummy creation after the game's device): 5/5 died -> the dummy
  swapchain through Streamline's DXGI proxy is the trigger, not only the parallel device init.
- Fix: hook D3D12CreateDevice right after d3d12.dll loads; on the game's first device: factory hooks, ExecuteCommandLists
  from our own queue on that device, command list hooks (ReplayInstall) - all on the game's thread. Swapchain vtable
  hooked from the game's own swapchain in the CreateSwapChain* hooks. No dummy device / swapchain (old path only if no
  game device within 120 s). 150: 5/5 launches fine, stereo on the title screen in all.
- Also: DLSS right-eye dumps from the user (stage 21): right DLSS output has ~16% less high-frequency energy than the
  saved left (laplacian 4.26 vs 5.10) - softer, not jagged; none of the right-jitter options changed the image visibly.

## Fix 15 (2026-11-04 evening): the jaggy right eye was an old DLSS DLL (user)
- User: DLSS Swapper showed the game folder's nvngx_dlss.dll was back at DLSS 3.7; swapping 310.6.0.0 back in fixed the
  right eye completely. Per-eye DLSS must stay ON. The right-jitter / input-routing tests, per-eye post history and
  per-eye scene history made no visible difference -> removed from the menu (stage 23): jitter + routing are fixed to
  "game" / "order" (config keys ignored), scene history forced off, stereo_replay_history still read from config.
- Why only the right eye: it runs on the mod's second DLSS instance (Streamline viewport 1); the 3.7 DLL evidently handled
  that instance worse than the game's own (likely preset / model differences between instances). Not investigated further.
- Stage 23 logs "sl: DLSS DLL a.b.c.d (path)" at the first evaluate (VS_FIXEDFILEINFO of the loaded nvngx_dlss.dll,
  warns below 310) and "sl: DLSS mode ..." on every DLSSOptions mode / size change. The preset actually chosen with
  "default" is decided inside the DLL and is not visible through Streamline.
- User's PC also loads an OpenXR API layer "CheekyFoveatedDLSS" (C:\Program Files\CheekyFoveatedDLSS) - note for future
  oddities.

## Fix 16 (2026-11-04): foveated DLSS (src/fovdlss.*, tests 152-158) - own implementation of Cheeky Foveated DLSS's idea
- Hook point: _nvngx.dll exports NVSDK_NGX_D3D12_CreateFeature / EvaluateFeature(_C) (under Streamline; game-independent).
  Eye of each evaluate from slhook (fovdlss::SetThreadEye) - SL calls NGX synchronously inside slEvaluateFeature.
- 152: NGX output sub-rectangles on the game's feature -> BAD00005 (invalid parameter). 153: the game's feature with a
  smaller OutWidth/OutHeight -> BAD00005 too. Working method (154): our own DLSS feature per game handle, created from
  the game's parameter block (create flags 0xB = HDR | MV low-res | depth inverted, PerfQualityValue copied - without the
  flags the centre came out darker) at crop sizes; evaluate it with Width/Height + render subrect = crop, input bases
  (colour / depth / MV / translucency / bias) offset by the crop, Output = our crop-size texture; then composite.
- Composite (compute, recorded right after the NGX evaluate on the game's list; NGX itself rebinds heaps there): centre
  DLSS inside (feathered 8 %), periphery outside. 157: a 2nd DLSS feature for the periphery (DLAA at render size) costs
  the same for presets E / F / K / M with DLSS 310.6 (~ no net gain) -> periphery = game's input colour + own TAA
  (output-size history per eye, MV reprojection with MV.Scale, 3x3 tonemapped neighbourhood clamp, blend 0.1).
- Results (dev PC, render scale 0.8 -> 2200x2304 per eye, DLSS performance, centre 0.5 x 0.5): full DLSS 55.4 fps,
  raw periphery 65.2, TAA periphery 63.9 (+15 %). No visible ghosting with simulated head yaw (158).
- Config: fov_dlss, fov_dlss_width / height, fov_dlss_periphery_taa, fov_dlss_taa_blend, fov_dlss_periphery (2nd DLSS),
  fov_dlss_periphery_preset, fov_dlss_centre_preset (letter or "game"), fov_dlss_border.

### Fix 16 follow-up: eye-tracked centre (test 159)
- xr_host: enables XR_EXT_eye_gaze_interaction when offered, checks XrSystemEyeGazeInteractionPropertiesEXT, one action
  set (pose action bound to /user/eyes_ext/input/gaze_ext/pose, profile /interaction_profiles/ext/eye_gaze_interaction),
  action space located in VIEW space each xrWaitFrame -> gaze direction -> per-eye uv (eye orientation from xrLocateViews
  in VIEW space, symmetric frustum of the larger half-tangents as fbview renders) -> fovdlss::SetEyeCenter, smoothing 0.5.
  Config fov_dlss_gaze = off | eyes | sim (circle 0.25 Hz).
- fovdlss: when the crop base moves (B0 -> B1), the centre feature gets its own crop-size MV texture = game MVs at the crop
  + (B1 - B0) converted with MV.Scale (compute pass), MV base 0. Test 159 (sim): centre moves 0.3 <-> 0.7, no smearing in
  dumps, 64 fps (fixed centre 64, no foveation 55). Null HMD: extension not offered, mode "eyes" stays centred.

## Fix 17 (2026-11-04): VRS foveated rendering (src/vrs.*, tests 160-161)
- Tier 2 shading-rate image (R8_UINT, 16 px tiles on the 5070) applied in the OMSetRenderTargets hook to passes with a
  render-size RT0 + a DSV (scene passes; render size from the last DLSS-SR evaluate); cleared again on other targets and
  at Reset. Combiners {PASSTHROUGH, MAX} (keeps any coarser rate of the game). Centre = average of both eyes' centres
  (gaze), quantised to 1/32; one cached image per centre / size / config.
- 160: building the image with our own queue (ExecuteCommandLists + fence wait) from inside the OMSetRenderTargets hook
  killed the game silently. Fix: custom heap (WRITE_COMBINE, L0) texture created in SHADING_RATE_SOURCE and filled with
  WriteToSubresource - no GPU submission.
- 161 (render 1100x1152): off 55.3 / VRS (0.5 full, 0.8 2x2, 4x4 outside) 56.6 / foveated DLSS 63.8 / both 65.0 fps.
  ~450 scene passes per eye-frame get the image. 4x4 = visible 8x8 blocks after DLSS -> defaults now 0.6 full rate,
  2x2 everywhere else, 4x4 off. The game is compute-bound (lighting / RT / DLSS); VRS only cuts pixel shading.

## Fix 18 (2026-11-05): bluescreens on live centre resize, cinematic letterbox, 1.3x left-eye shift (tests 165-169)
- User: two bugchecks 0x139/3 (nvlddmkm), BOTH while changing the foveated DLSS centre 0.6 -> 0.5 in game. fovdlss
  released the old centre feature (NGX ReleaseFeature), its output / MV-crop / TAA history textures at once, while
  command lists already recorded (queued frames + the replay) still referenced them -> GPU use-after-free. Fix: deferred
  release (FlushDead at each evaluate frees objects older than 5 s and 30 evaluates). Also pushed to sharedtools.
  (The earlier minidumps - same nvlddmkm offset per driver - may share this cause if the size was changed then too.)
- sharedtools\foveated_dlss had FF16's fix (evaluate OutWidth/OutHeight = render size under SL 2.4 -> size from create);
  merged here (logs "fovdlss: evaluate sizes" twice).
- Cinematic letterbox: in-engine cutscenes draw opaque black bars into the UI target. psHud makes a pixel transparent
  when its row is opaque black at 9 samples across, the band touches the top/bottom edge (row 0.002 / 0.998 black too)
  and the middle row is not black (fades kept). Test 169: normal HUD still shows (coverage 1.2 %), shader compiles.
- 1.3x (5176x4448 per eye, user 5090): left eye shifted. User dumps: in0 (left f26 input, restored) aligned with the
  right eye; after the left replay range texture a2 (f26) and the final left image are translated by exactly
  (+667, +667) px (ORB + RANSAC, scale 1.000); RwithL (left DLSS copy in the right DLSS output) aligned. So one replayed
  post pass reading the f26 input writes it shifted; the game's own (right) pass is fine.
  Dev PC: 5176x2224 no shift (width is not it); 2588x4448 = no replay range (portrait); 5176x4448 / 4600x4448 /
  5176x4320 run at ~1 fps and the game dies on any dump (12 GB). Above ~4300 px height the left inputs restore
  2 full-size f26 targets from one source ("X<-S, Y<-S") and the 1/4-res f26 too. Open; user asked for a 1.3x dump with
  foveated DLSS off. Live resize (render_resolution reload) is refused once per launch - each size needs a launch.
- Debug: dumplite.trigger (left inputs + compL/compR only, no range set / bmp dumps).

## Release 1.0 (2026-11-05)
- User: "make a 1.0 release with what we got". builds\release_1.0 = stage 28 binaries (version.dll, openxr_loader.dll,
  version.pdb), user README (requirements: DLSS/FSR/XeSS, frame gen off, DLSS DLL >= 310; install; controls L3+R3 or
  Insert / F8 / F9 / F10; menu; caveat: too high a render resolution (~4300+ px eye height) breaks the left eye ->
  lower render scale) and DAVGVR_1.0.zip (dlls + README). Foveated DLSS stays off by default (README recommends ON).


## Crash 17/24/25 November 2026: null binding object in the engine's descriptor fill (exe+1C46C2F)
- Three hard crashes to desktop while walking around (davgvrcrash1.log, davgvr.log twice), **byte-identical stacks**:
  `C0000005` at `exe+1C46C2F`, `info 0 0` (read at address 0), `rdx=0`, then `1C3FD8F 1C36D0C 1C424ED 1C36B28`
  (render/material code) and `23539AA 2359C59 2357066 2359B02 2359E53 23597B4 1F94A65 1F94909 11F1E10 1ABDC1A`
  (a task lambda invoked through the engine's SEH task wrapper). No frame of ours - but our hooks are jmp detours, so
  that alone proves nothing.
- Decoded the exe (the game is installed on this PC): the fault is in a small thunk `exe+1C46C20..1C46DA7` -
  `mov rax,[rdx] / call [rax+0x10] / switch (format-7) ...` - it describes a bound object into a descriptor block
  (`float4`s per format, resource pointer at +0x28, bytes at +0x40..0x42). Its caller is the "fill the render binding
  slots" function `exe+1C3F370` (3.9 KB; it caches the settings object at `exe+0x6075388`), called from the material job
  `exe+1C39060` for several descriptor blocks (`+0x1c0`, `+0x630`, `+0xd30`).
- The call sites are guarded: `cmp qword ptr [rbx+0x48], rbp / je`, with `rbp` = the **default-object sentinel** (the
  cached settings object). The crash means a slot in the material's binding block held **0** instead of that sentinel -
  the engine broke its own invariant, the guard let the null through, and the filler dereferenced it.
- The engine switched frame layout a few seconds earlier (a new output-size depth `f19` barrier in the last batch) -
  a render path it rarely runs. The faulting job runs on a thread that also runs `buildViews`; the new breadcrumbs show
  the last mod action there was `build+append`, in the same millisecond. Whether the appended second view makes that
  path reachable is unproven: the null slot is engine/material state, which the mod never writes.
- **Crash guard** (`crash.cpp`, config `crash_guard = 1`): the filler is resolved by signature (`BindFill`, matches
  exactly once) and the faulting instruction is recognised (`Rip == filler+0xF`, `rdx == 0`, a *read*, AV). The handler
  then returns from that call exactly as the engine's own "slot is default" branch does (saved rdi at `[rsp+0x20]`,
  return address at `[rsp+0x28]`), logs "crash guard: null binding object ... caller ... - skipped the fill" and lets the
  frame continue. Every other exception is still only reported, so the game's own handlers run. The first 20 hits are
  logged, then every 500th.
- Diagnostics that produced the above (kept): a fatal exception now logs the faulting instruction bytes, the faulting
  thread's role (`buildViews` / `ECL` / `present`) and the last eight mod actions on that thread with ages.
  `LogWriteCrash` never blocks on the log lock (the crashed thread may be holding it).
- Also hardened: before appending the right-eye view, `fbview.cpp` verifies that the builder's arrays really hold two
  entries (`entries[1]` readable, pointer array readable, `ptrs[0] == entry0+0x150`). A build that hands us a smaller
  buffer now renders one view for that frame instead of writing past it (rate-limited warning).
- Open: if the guard fires often, the real fix is to find what zeroes the slot (a module unbinding a texture). The
  guard's log line names the descriptor block and the calling site - together with the `.pdata` function ranges and a
  disassembler (see `out/disasm.py`-style scripts) that is enough to repeat this analysis on the next game build.


## 2026-11-25 (later): frame drops at 4312x5104, invisible right-eye DLSS failures, left inputs off
- Session log (2352 lines, 9 min, no crash): the crash guard fired **5 times** ("crash guard: null binding object ...
  skipped the fill, the game continues", hits 1-5 at 10:15:05, 10:17:12, 10:17:17, 10:18:35, 10:19:25) and the game kept
  running - the CTD is gone. Same block/caller every time (`caller exe+1C3FD8F`), so the engine still walks that path
  now and then; the fill is skipped, the frame continues.
- **Render size**: `render_resolution = auto`, `render_scale = 1.0` -> "headset eye 4312x5102 x 1.00 -> 4312x5104 per
  eye" at 10:14:37 (after the 600-present wait) = 22.0 MP/eye, **2.7x** the pixels of a 3840x2160 render, and past the
  ~4300 px fine-height caveat (Fix 18). Same session: 45 fps at 3840x2160 before that resize, 41-45 after, 34-37 in the
  open streets and 19-27 in the heavy area from 10:19:44 on. The mod's own cost stayed flat (snapshots 1.1-1.6 ms /
  ~670 MB, restore 2.1-2.6 ms, left replay 1.7 ms, hand-off 0.5 ms) against a 45 ms frame period - the game itself is
  GPU-bound at that size. No own-list busy, no frames without a replay range, no allocator skips, 0 throttling.
- **`sl: slEvaluateFeature(vp 1) -> 39`**: 20 lines at 10:16:54 and one at 10:19:38, then silence - `g_errLog` (20) was
  shared by every SL failure path, so a *continuous* failure became invisible once it hit 0. This is the right eye's
  DLSS being rejected: that view gets no reconstruction for those frames (slower, aliased). Fix: failures are counted
  (`s_evalFail`, shown in the 10 s line as "N failed evaluates (10 s) / M total"), logged without a hard cap (first 20,
  then every 200), and the next right-eye evaluate **rebuilds viewport 1's state** (options re-applied, tag-routing
  counters reset) instead of doing nothing.
- **`left inputs taken 0 / restored 0`** all session: `stereo_replay_left_inputs = false` in config.txt, not a detection
  failure. `ReplaySetLeftInputs` now logs the state ("left inputs OFF: the left replay reuses the shared inputs"), and the
  auto-resolution path warns when it lands above ~4300 px (with the size, MP and the two ways out).
- **`render_max_height` (new, 2026-11-25)**: caps the eye height of `auto` / `auto16x9` and keeps the aspect, so the
  whole width survives instead of `render_scale` shrinking both axes. With the Pimax recommendation (4312x5102) and
  `render_max_height = 4300` the size becomes 3632x4296 (15.6 MP) - the same point this PC already ran at 45 fps
  (3664x4336, 15.9 MP) - instead of 4312x5104 (22.0 MP, 20 fps in heavy areas). Explicit `render_resolution = 4312x4296`
  keeps the full width and only drops the vertical band that the ~0.99-aspect eye FOV may never have shown (18.5 MP);
  try it once and check for cropping.
- Note for next time: the 39 burst appeared while the game slowed down, not at a resize (the only resizes are the two at
  startup), so it is more likely Streamline rejecting a viewport-1 evaluation under memory/time pressure than our remap.

## 2026-11-25 evening: the fps cliffs are failed right-eye DLSS evaluates (log with the new counter)
- Session at 4312x5104 again (the *old* config.txt had no `render_max_height` line: defaults are only written for a new
  file, so the new key never reached it - fixed by making 4300 the code default and adding it to the Display menu page).
- The new 10 s counter made the real cause visible: `sl: right eye on viewport 1: ... 146 failed evaluates (10 s)` where
  146 was *all* evaluates of that window (then 141/141, 132/132, 129/129, 137/137). fps in exactly those windows: 13-20
  (8-16 in menus), and it recovered when the failures stopped (12/562 -> 0: 32-45 fps). The mod's own copies degrade in
  the same windows (`left DLSS save` 0.26 -> 7.4 ms, `restore` 2.1 -> 9.0 ms, snapshots unchanged) - the GPU is under
  memory/bandwidth pressure, so both the evaluate and our copies crawl.
- The same session showed a second self-inflicted problem: the first version of the retry re-applied the viewport-1 options
  for *every* failing frame - 4406 `re-applying ...` lines plus an option copy each, all flushed to disk. Now throttled to
  once a second.
- New behaviour: 30 consecutive right-eye failures -> per-eye DLSS OFF for 20 s (backoff 60/120/300/600 s), so the game's
  own DLSS instance handles both views (right eye may ghost) instead of every frame failing. `per_eye_dlss_fallback = 0`
  keeps per-eye DLSS strict.
- The 10 s line also counts **the game's own** (unremapped) DLSS evaluates now:
  `... | the game's own evaluates failed N (10 s) / M total`. Ours failing alone = the remap/state; both failing = the
  GPU/VRAM limit at this size. That decides whether to chase code or the render size.

## 2026-11-25 (night): "AA broken around characters' heads / hair" - periphery TAA jitter fix + preset knobs
- User (Pimax Crystal, 4090, DLSS 310.7 via Swapper, 3632x4296 per eye -> DLSS balanced 2107x2492, foveated DLSS
  centre 0.65): antialiasing breaks up around heads / hair and it is worse at lower render resolutions. The log shows
  `fov_dlss_periphery_taa = 0` **and** `fov_dlss_periphery = 0`, i.e. the outer 58 % of each eye (1 - 0.65^2) is a plain
  bilinear blow-up (1.72x per axis) of the *jittered* render: no resolve at all, and the jitter makes the edges crawl.
  Thin, high-contrast, animated geometry (hair, fur, wires) shows it first, and it scales with the upscale ratio -
  hence "worse at low resolution". The 8 % feather band around the centre blends DLSS into that, so anything sitting
  on the centre edge (heads at the sides of a third-person view) looks broken twice over.
- Real bug in the periphery TAA path itself (the option that is meant to fix this): DLSS motion vectors do **not** contain
  the sub-pixel jitter (the resolver removes it), so `puv = uv + mv` was off by (jitter_prev - jitter_cur) every frame -
  up to 0.5 render px = 0.9 output px at 1.72x. The history could never converge: soft edges plus a one-frame ghost,
  worst on hair, and no blend weight fixes it (a lower blend only smears more).
- Fix (src/fovdlss.cpp): `Jitter.Offset.X/Y` (NGX parameter, **render pixels**) is read per DLSS handle; the composite
  cbuffer carries `jit = previous - current`, and the shader reprojects with `puv = uv + m + jit / renderSize`
  (derivation: o_prev = o_cur + (mv + J_prev - J_cur) * s). State is per handle = per eye and is updated on every
  DLSS-SR evaluate, even while foveation is off, so the first TAA frame after a menu change still pairs with the
  previous rendered frame. Config `fov_dlss_taa_jitter` (default 1, menu "Periphery jitter fix"); log line
  "fovdlss: DLSS jitter (...) -> periphery TAA history shift (...) render px" confirms the units on a new PC.
- `fovdlss::SetConfig` now logs the periphery mode (DLSS / TAA jitter-corrected / none) and warns when foveated DLSS
  runs with **no** periphery AA at all (the user's config). New menu entries: "Periphery new-frame blend"
  (`fov_dlss_taa_blend`, 0.02-0.5) and "Centre DLSS preset" (`fov_dlss_centre_preset` = game | J | K | M; the presets
  differ in how thin geometry is reconstructed - J flickers more but ghosts less, K is the balanced/quality default).
  config.cpp documents the whole foveated-DLSS block.
- Validated: both compute shaders compile with fxc (cs_5_0); the complete DLL builds with MSVC 19.51 (CMake + Ninja,
  out/build_msvc -> dist). **Not yet tested in game.** If the outer area still shimmers: "Periphery DLSS (2nd pass)"
  or a larger centre (0.75-0.8). Hair inside the centre is plain DLSS quality: preset, DLSS mode and render scale are
  the only knobs there - and a DLSS DLL >= 310 stays required.

### Follow-up (user test, same evening): only the DLL's own preset (and M) reconstruct the centre
- Log (build Nov 25 2026 11:35:37, DLSS 310.7, render 2421x2864 -> 3632x4296 = 1.5x, centre 0.70): the new path runs -
  "fovdlss: ON, centre 0.70 x 0.70 of each eye, periphery TAA (jitter-corrected)", jitter -0.375/+0.438 (render px,
  inside +-0.5 as assumed) with history shifts of (-0.812 -0.333) render px ~ 1.2 output px, 0 failed evaluates,
  every centre feature created with result 1. So the periphery fix is active and sane; what the user then saw was the
  preset experiment.
- User: **every preset except "game" (and M) breaks the AA completely and makes ground / trees look wrong.** The log
  shows J (10) -> K (11) -> M (13) -> game (0), each with a successful feature create - so the override works, the
  *models* reconstruct the cropped centre badly. "game" = the app set no hint at all, and DLSS 4.5 then picks its own
  (OTA-updated) default model, which is not preset J or K: forcing a numeric preset pins an older model.
- Changes: the menu now offers only "game" and "M" (an existing J/K value from config.txt is still shown, labelled
  "not recommended"); `fovdlss::SetConfig` logs the preset with the rest of the foveated state and warns for anything
  except 0/13; the first two game DLSS-SR creates log the game's own hints and PerfQualityValue
  ("fovdlss: game DLSS-SR create: preset hints DLAA/Q/B/P/UP/UQ 0/0/0/0/0/0 ..."), which settles what "game" means
  on a future DLL.

### Bug found in the same log: `stereo_replay_left_inputs = true` was read as OFF (Fix 7 disabled)
- `fbview.cpp` read the key with `GetInt(...)`, but the in-headset menu registers it as a **Bool** option and writes
  `true` / `false`; `strtol("true")` = 0. So the user's "left inputs ON" silently became OFF: startup line
  "replay: left inputs OFF: the left replay reuses the shared inputs", then "left inputs taken 0 / restored 0" for the
  whole 30 min session (the one all of the above image comparisons were made in). Fix 7 (restore pass 2 = the left
  view's own post inputs) was **not** active - the left eye's replayed post chain read inputs already overwritten by the
  right view, which is exactly the kind of left/right difference that shows up first on high-contrast thin geometry.
- Fixed: fbview.cpp uses `GetBool("stereo_replay_left_inputs", true)` (1 / 0 in config.txt still works), menu.cpp reads
  the same. Only key with this Bool-option/Int-reader mismatch (checked every GetInt in src/).
- Diagnostic to keep an eye on: the 10 s line must say "left inputs taken N / restored N" with N > 0 (it was 0 in every
  user log so far), and the startup line must say "left inputs on: the left eye gets its own post inputs".


### Root cause of the white/purple left eye after menus: Streamline result 39 = eWarnOutOfVRAM (2026-11-25)
- The 11:35 build log reports `timing ... snapshots 0.98 (609 MB) ... restore 1.91 (609 MB)` at 3632x4296, then
  `slEvaluateFeature(vp 1) -> 39` and `the game's own slEvaluateFeature -> 39` in the same seconds. Streamline's enum
  has `39 = eWarnOutOfVRAM` (20 = eErrorMissingInputParameter), so neither the viewport nor the tag routing was broken:
  the process was out of VRAM and DLSS refused to run. Post Processing Low helped because it shrinks the frame graph;
  toggling SSR/bloom "cleared" the artifact because the engine released/reallocated its transients, temporarily
  relieving the pressure. The left eye then displayed the stale/corrupt result of the failed replay.
- Memory fixes in replay.cpp: mode 2 now snapshots only resources **the replayed lists write** (read-only inputs such as
  the saved left DLSS output are never copied); snapshot clones carry a `lastUse` and old frame-graph clones are retired
  after ~1 s instead of living for the session; on result 39 all clones not used by the current frame are retired at once.
- slhook.cpp/ReplayNoteDlssFailed: a failed evaluate is no longer treated as a valid output. `ReplayNoteDlss` records the
  tag before the call, so on failure the list's eye is cleared and replay skips that frame rather than copying the left
  image over a stale right DLSS output and replaying the post chain from it.
- Expected in the log: no `609 MB` snapshots (the number should drop by at least the saved DLSS output, ~120 MB at 4K),
  `retired N snapshot clone(s) from an old frame graph` after a menu transition, and `eWarnOutOfVRAM` named explicitly
  if memory is still tight. Result 39 no longer triggers a pointless viewport-options resync.
- Follow-up log (12:34, DLL 12:30): white recurred after a cutscene with **no 39**, at the HUD-target `null -> new`
  transition (`12:37:59`). The left-input map then showed a **guessed** source: `...<-...@l45G`. Same-size/subrect
  guessing can name another transient and is not reliable across a menu/cutscene graph change. Guessing is now removed:
  left inputs are copied only when the exact left source (`lastRead[r] > evaluate`) is visible.
- Added `ReplayForceRecover()` and Debug menu **"Recover left eye / replay"**: retires every snapshot/history clone and
  clears descriptor/state, saved-left-DLSS and per-eye DLSS mappings under the replay lock. Result 39 now triggers this
  full recovery automatically at Present, not just a partial trim.
- New menu option "Recover left eye / replay" is the definitive manual clear when an image is already stale; it rebuilds
  the replay state on the next frame without changing graphics settings or dropping stereo.

### Regression: permanent white left eye at startup with `stereo_replay_left_inputs = false` (2026-11-25)
- The 13:13 log started with `replay: left inputs OFF` and all 13 `left inputs copied` lines were empty; the 10 s
  reports said `left inputs taken 0 / restored 0`. The saved `config.txt` had `stereo_replay_left_inputs = false` from an
  earlier diagnostic, so the exact-only change was never exercised and the left replay read post inputs already
  overwritten by the right eye. This is a permanent white title/menu eye, not a transition artifact.
- Fix: per-eye left inputs are mandatory. `ReplaySetLeftInputs(0)` now logs a warning and keeps them on, the misleading
  Debug toggle was removed, and Reset replay defaults rewrites the key to true. Old configs cannot disable the path.
- Follow-up 13:21 run (left inputs correctly on, `taken 191/326/...`) still went white at startup and on every UI transition. The map copied only the two sub-resolution inputs (`1816x2148`, `908x1074`) during those spans and omitted the full-resolution input; the earlier working run copied 3-5 inputs including a full-resolution one. Exact-only had removed the fallback that supplied that input. The working run's `G` entries were therefore not merely redundant.
- Fix: left-input copies are exact-only (`E` large, `e` small). Large inputs with no exact source are now snapshotted and restored from their real pre-right content; the `M/U/G` remembered/guessed paths were removed because they could still name the wrong transient and whiten the UI. Never disable per-eye left inputs. `replay: module build <date> <time>` identifies the loaded replay code.
- History taint guard: a replay frame with no left-input copies now retires `g_histL/R` and the scene-history clones immediately, and the history is rebuilt when copies resume. Previously that frame could teach the left TAA/scene history the shared/right (white) image; it then persisted until a graphics or VRAM resize cleared the maps, which matches `recover after graphics switch`.
- UI/menu white-noise left eye (13:37/13:45 dumps): the right composite contained the menu, all visible left inputs were exact, and the HUD strip was normal; the left eye was white noise. Snapshotting every range input made this worse: 879 MB/frame, `eWarnOutOfVRAM`, and a device hang during the dump (887A0006). Reverted to snapshotting only replay-written resources. The remaining suspect is the small shared post inputs (auto-exposure/luminance). They are now copied from the exact left source (`e` mapping) but never guessed; a right-eye exposure on a UI/menu graph can blow the left replay out to white. Full-frame dumps are also unusually heavy (many 60 MB readbacks); use `Dumplite` while diagnosing.
- 13:58 lite dump: HUD/map image was correct, right eye normal (mean 2.9), left eye white (mean 249.6), small `e` inputs active, and the only large input was a remembered `M` full-resolution source. Added targeted snapshots for large inputs without an exact source and removed M/G copies. Expected snapshots ~600 MB, exact `E/e` maps only. Build marker 14:04:44.
- 14:18 dump: menu left input now exact (`E` full-res + `e` small), `compL` mean 249.2 pure white, `compR` normal, HUD correct. Large-input snapshots pushed snapshots back to 899 MB; removed them. Added small buffer snapshots, `Lsaved` in Dumplite, and a rate-limited per-eye-DLSS reset on UI-target changes (the same state changing graphics settings clears). Build 14:23:42.
- 14:38 Dumplite: `Lsaved` mean 9.7 and all `E/e` inputs normal, but `compL` is still pure white; the automatic UI per-eye reset fired twice and did not fix it. This rules out the saved DLSS image and stale per-eye routing. Added exact/snapshot handling for small 3D textures (colour-grading / tonemap LUTs), which were previously skipped entirely, plus small buffer snapshots. Build 14:41:16.
- 14:50 dump: the menu frame copied only 908x1074 and 1816x2148; the full-resolution left input was absent. `dlss_Lsaved` was normal (16.4), so the post chain whitened from a missing full-resolution input. Fix: track large inputs with no exact source (`g_missingLarge`) and snapshot/restore only those, in addition to small buffers and 3D LUTs. Build 14:54:00.
- 15:04 dump: full-res left input now present and exact, `Lsaved` normal 27.9, but `compL` still white. The white begins when the HUD layer activates and persists until an engine graph rebuild (SSR toggle). The HUD target (`ui`) was still eligible for replay snapshots/input restore; that can inject the grabbed/blanked UI/right content into the left post chain. Fix: exclude `ui` from `g_prevInputs`, snapshots and left-input copies. Build 15:09:53.
- 15:12 dump after HUD-target exclusion: inputs exact (full-res + `e` mip chain), `Lsaved` normal 12.4, `compL` still white. Root cause remains in the left post-chain/HUD interaction; mod-level recovery does not touch the engine graph. Added a guaranteed fallback: View -> `Left eye = right (mono fallback)` (`left_eye_mono`), which publishes the right eye image to both. Do not automate SSR toggling yet; engine graph rebuild cannot be triggered safely from the mod.
- 15:22 dump: no white (screen left mean 62.4 / right 31.9); the remaining character-menu purple/blue sparkle matches `fov_dlss_periphery_taa = false` with a 0.70 centre (log warns the outer 30% has no AA). Set `fov_dlss_periphery_taa = true` in config. Mono toggle now forces ReplayForceRecover on apply; `left_eye_mono` left false. Build 15:26:13.
- Stable configuration (15:34 run): game Post Processing Low, `fov_dlss_periphery_taa = true`, `fov_dlss_periphery = false`, `left_eye_mono = false`, `stereo_replay_snapshot = 2`, `fov_dlss_width/height = 0.70`. Log shows stereo mode 2, 428 stereo replays, exact left inputs, ~360-500 MB snapshots, no white and no periphery sparkle. The white was controlled by Post Processing Low; the purple/blue sparkle was the no-AA periphery (TAA off). The code input changes were not sufficient on their own.
## 2026-11-25 (night): fire / fireflies / floating specks differ between the eyes

User (15:34 run = the stable configuration above): "fire effects and fireflies, floating specks in the air and other such
effects are appearing some in one eye and some in the other eye to varying degrees".

Not the views, not the replay content. The 15:34 log shows both eyes' data arriving correctly: `fbview: frame/pose pairing
by camera` 373-411 matches per 10 s with avg distance <= 1.7 mm and 0 latency fallbacks; `sl: DLSS tag groups` SPLIT 0 and
"evaluated on the other eye" 0; 383-450 stereo replays per 10 s, all published, `left inputs copied` exact every frame
(full-resolution 3632x4296 f26 + the small mips); per-eye post history = 4 textures. The particle *geometry* is also not
involved: each view renders its own transparent/particle passes, the replay only rebuilds the post chain after the
upscaler.

What these effects have in common is that they are 1-3 pixel, very bright (HDR) and additive, i.e. exactly what a temporal
reconstruction cannot resolve consistently: the DLSS input is 1.5x smaller than the eye image (max quality; the 3840x2160
run logged input 2560x1440), the game runs 36-42 fps against a 45 target on a 90 Hz Pimax Crystal, so a firefly is
sub-pixel in the eye image AND about two thirds of the displayed frames are compositor reprojection / smart smoothing.
Whether it survives is decided per eye by:
- the centre DLSS history and jitter - independent per eye by design (`stereo_dlss_per_eye`), clamped/validated against
  each view's own neighbourhood, so one eye keeps a speck the other rejects (classic DLSS fireflies);
- our own periphery TAA (`fovdlss.cpp`, psComposite): 3x3 tonemap-space min/max clamp, blend 0.1 - a transient bright speck
  outside the 0.70 centre is clamped away in one eye and kept in the other. Same mechanism as the 15:22 periphery sparkle
  (`fov_dlss_periphery_taa`), and the `Tm()` helper is literally commented "HDR fireflies";
- the engine's shared scene-side temporal buffers: per-view scene history is hard-off (`fbview.cpp:602`), so volumetric
  fog / fire glow / denoiser / particle-lighting accumulation read the *other* view's history (Fix 10 found 16-18 such
  textures: render/quarter-size depth, RGBA16F, R11G11B10 ...);
- the runtime's per-eye reprojection of bright sprites that carry no usable depth / velocity, plus Pimax smart smoothing at
  38 fps.

Test matrix (config only, no rebuild) - each line isolates one of the four:
- A `fov_dlss = 0` (or `fov_dlss_width/height = 1.0`): no periphery TAA. Mismatch only in the outer 30 % -> our TAA.
- B `fov_dlss_taa_blend = 0.3` / `0.5`: less speck loss outside -> the clamp/blend is the knob.
- C `fov_dlss_border = 1`: shows where the DLSS centre ends, to correlate the sparkle with the region.
- D game upscaler FSR / XeSS (no Streamline): a different temporal filter -> how much is DLSS-specific.
- E `left_eye_mono = 1`: identical image in both eyes. Mismatch gone -> the left replay's inputs; only reduced -> per-eye
  reconstruction / reprojection.
- F render scale down, or frame limit 0 until 60+ fps: sharp drop -> compositor reprojection.

Code options, in order of risk:
1. (small, `fovdlss.cpp`) sparkle-preserving clamp: if the current pixel's tonemapped value is well above the 3x3 max
   (isolated bright point), bypass the clamp and blend more of the new frame in; or clamp against 5x5 min/max-variance
   instead of min/max. Config key, default off until tested (it also lets SSR speckle through in the periphery).
2. (medium, `replay.cpp`) per-view scene history v3: exclude depth (the right view's depth prepass runs before its DLSS
   batch - v1 broke the right eye for exactly that reason) and UI-like targets; plan the swap at view 1's first READ after
   view 0's last use and restore after view 1's last use. Then fog / volumetric / denoiser / particle-lighting history is
   per eye instead of cross-eye. This is the only real fix for the shared scene-history part.
3. (small, menu) an "effects heavy" profile: foveated centre 1.0 (full-eye DLSS, no periphery TAA), periphery off, render
   scale / frame limit that holds >= 45 fps.
Not fixable from the mod: the engine's own sub-pixel particle shading and the runtime's per-eye reprojection of sprites
without depth.


### Follow-up (user, same night): "fire is smaller in the left eye and larger in the right" - it is not the filters

User: none of the filters (foveated DLSS, periphery TAA, blend, per-eye DLSS, frame rate) change it at all; the fire looks
**smaller in the left eye, larger in the right eye**, "like effects/layers are being shared among left and right eye, not
duplicated, missing parts per eye". That is not a temporal-filter signature (a filter changes how crisply a sprite is
presented, not its size) - it is the signature of a **view-dependent layer that is built from the wrong eye's view state**,
i.e. the effect is being mapped through the RIGHT eye's depth / projection into the LEFT eye's colour.

Code facts that make that possible:
- `replay.cpp:975-978`: the left-input substitution **explicitly excludes depth** ("no depth buffers: the right view's
  depth is written in this batch after the left post work", test 087). Every depth-driven layer inside the replayed range
  (soft/volumetric particles, fog/volumetric composite, SSAO/SSR/contact-shadow composite, refraction/heat haze) therefore
  fades, clips and sizes itself against the RIGHT eye's depth - parts of the fire are eaten by occluders that sit at the
  right eye's screen positions, which reads as "smaller / parts missing" in the left eye.
- The engine does not even keep the two depths apart: the 15:34 log's `sl: ... depth texture changed eye 776 (10 s)` means
  **every depth texture changed eye within the 10 s window** - the views ping-pong / alias the same depth resources
  (same finding as the reverted Fix 11). By the time the left replay runs, the shared depth holds the right eye's content.
- Per-view **constant buffers are invisible to the mod**: replay.cpp hooks only Reset / ResourceBarrier / CopyResource /
  CopyTextureRegion / OMSetRenderTargets / Draw* / Dispatch / ClearRTV / CreateRTV. There is no CopyBufferRegion, no
  root-signature / descriptor bind hook, so a cbuffer never shows up in `atStart` (constant buffers have no barriers) and
  is never snapshotted - the file's own note at 1182 says buffers "stay shared with the right view". Projection / viewport /
  texel size / camera position / softness / particle-scale constants used by the replayed effect passes are the right
  eye's while the colour is the left eye's. Anything that converts world or view space to screen space with them comes out
  at a different size/offset in the left eye, and parts fall outside the right eye's frustum/clip.
- Everything the engine builds **once per frame outside the replayed range** (froxel volumetric volume for fog + fire glow,
  half-resolution effects/particle buffers) is right-eye-only and is simply reused for the left eye - "shared layers".

Type of effect: the family is view-dependent screen-space layers driven by the depth buffer and per-view constants -
volumetric lighting/fog (fire glow, lit dust/embers, light shafts), soft/volumetric transparent particles, refraction /
heat haze, and their composite. Not per-eye particle geometry (that is rendered correctly for both views).

Decisive checks (no rebuild):
- Put a solid occluder between the headset and the fire so part of the flame is behind geometry: if the SAME part is
  visible in the left eye but cut away in the right (or vice versa), the shared-depth path is confirmed.
- `dumpscreen.trigger` with the flame centred: compare the left/right crops; a scaled/shifted silhouette (not noise) is
  the shared-view-state path.
- `trace.trigger` / `hudtrace.trigger`: is the effect's pass inside [s..compEnd] (replayed -> wrong depth/constants), before
  it (per view -> different cause), or is it a compute pass over a volume that runs once per frame (parse it out of the
  range)?
- `inputs.trigger`: confirm that no depth / no views-constant buffer appears among the replay inputs (expected: only the
  colour mip chain, as in the 15:34 log).

Fix candidates, in order:
1. **Left-eye depth for the replay** (medium; same trick as `g_dlssOut[0] -> g_dlssOut[1]`): clone the left view's depth
   (+ Hi-Z mips) right after the left view's last depth write - the `g_leftSnaps` / `leftTaken` machinery already exists and
   just skips depth - and put it back over the depth resource before the left replay, restoring the right content after
   (10-frame graveyard, exact-desc clone, COPY_SOURCE/COPY_DEST only, never DEPTH_WRITE). Then every depth-driven layer in
   the range sees the left eye's geometry, which is where "smaller / missing parts" comes from.
2. **Per-view constant buffers** (medium-hard): hook `CopyBufferRegion` (and the root-signature / CBV binds for the lists in
   the range), attribute buffer writes to the phase (left / right evaluate) the way textures already are, snapshot the left
   values at the left view's point and restore them before the replay. This is the general fix for "the effect uses the
   other eye's projection/scale".
3. Per-view scene history v3 (as above) for the genuinely temporal fog/denoiser buffers.
4. If it turns out to be a once-per-frame volume, only re-dispatching it with left constants (hard) or disabling the effect
   in the game's settings will remove the mismatch.

Both 1 and 2 are testable only in the headset and must ship behind config keys with the old behaviour as default.

### Implemented (2026-11-26): both fixes behind config keys, with diagnostics

`stereo_replay_left_depth = 0|1` (menu: Debug -> "Left-eye depth for replay", default **0**)
- At the left DLSS evaluate (the moment the left view's scene depth is complete and before the right view aliases it) the
  depth Streamline tagged for the left evaluate (`dlDepth[lEval]`, state from `g_state`) is copied into a cached clone
  (`g_depthL`, exact-desc, graveyard release).
- Before the replayed range every **depth resource the range reads** (it must transition inside the range, so it is in
  `atStart`; max 4, layout must match the left copy) is saved into `g_depthSave`, overwritten with the left depth and put
  back into the state the range expects at its start. The right eye's content is restored right after the replay.
- Cost: 3 depth copies per substituted target (~0.2 ms each at 3632x4296), 60 MB clone per depth.
- Log: `depth: left view's depth <p> (<w>x<h> f<fmt> mips <n>) saved after list <l> of <n> (state <X>)` once per depth
  layout, then `depth: left <p> (..., saved 1) | range depth reads N -> M substituted`. 10 s:
  `replay: left-eye depth: N saved, N substituted into a range depth, N restored, N skipped (state / clone), N range
  depths without a matching left copy`.
- Reading it: `range depth reads 0` = the range never touches depth, so the effect is either per-view geometry or a
  once-per-frame volume (this key cannot help). `reads N -> 0 substituted` with `skipped`/`without a matching left copy`
  non-zero = the depth it reads has a different layout than the left view's depth (`stereo_replay_snapshot` clones were
  the usual cause of that before, so report the two lines).

`stereo_replay_view_consts = 0|1` (menu: Debug -> "Per-view constants (exp.)", default **0**)
- New hooks: `ID3D12GraphicsCommandList::CopyBufferRegion` (`VT12_CL_CopyBufferRegion` in vtbl12.c) and the buffer case of
  `CopyResource`. Every small buffer fill (buffer dimension, <= 2 MB) is recorded per command list with its offset/size.
- Learning (`LearnViewConsts`, at Present): a buffer that **both** views filled in the same frame (bit 1 before the right
  evaluate, bit 2 at/after it, phase from the list index vs `lEval`/`rEval`) is per-view state; kept 8 frames without the
  pattern. Log `view consts: N per-view buffer(s) learned (N new): <p>; ...`.
- Per frame: those buffers are copied out right after the left evaluate (`g_cbL`, while they still hold the left view's
  values), substituted before the range (right content saved in `g_cbR`) and restored after it. Only buffers whose
  resource state is known (`g_state`) are touched; 24 buffers / 8 MB per frame.
- Log: `view consts: N buffer(s) captured, N KB (learned N) after the left evaluate`, `view consts: N of N learned
  buffers substituted for the range (N KB)`. 10 s: `replay: view consts: N learned, N captured (N KB), N substituted,
  N restored, N skipped (state / clone)`.
- Reading it: `learned 0` = the engine does not fill constant buffers with CopyBufferRegion / CopyResource (CPU `Map`
  rings are invisible to the mod) - then this key has nothing to do, and the remaining asymmetry is the engine's own
  per-view data (or a once-per-frame pass). `skipped` high = buffers with no transition seen; they need the same
  barrier-visible treatment as the post inputs.

Test order: left depth first (cheap, one line), then view consts; both together only after each one's log has been read.
Both default 0, so an old config.txt behaves exactly as before, and switching either off drops its clones.


- Bloom-specific failure: bloom is a pyramid of small transient 2D textures; the right/UI graph aliases and overwrites them between the left evaluate and composite. With bloom off the left input copies drop to 0 MB; with bloom on one stale/white mip is upsampled into a white full-res left image, especially in UI menus. Added snapshots for every small 2D input at replay start (whole bloom pyramid, only a few MB) so the left post chain owns its mips. Build 20:17:18.

## Camera offset (2026-11-26): closer third-person / first-person placement
- New config keys `camera_forward`, `camera_right`, `camera_up` (menu View -> "Camera closer (m)" / "Camera up (m)" /
  "Camera right (m)", applied live): `ShiftBase()` in fbview.cpp moves the whole rig in the game camera's own frame,
  in game metres, forward = -row2 (towards what the game camera looks at). It is applied to `base` before ApplyPose
  and to the previous-transform fallback, so both eyes and the motion vectors stay consistent; default 0 0 0 = the
  game camera, no existing path changed. The pose ring stores the built entry's camera position, so pairing by camera
  keeps matching bit-exactly with the offset in place (the offset is in the built transform, not added later).
- The game does not expose its arm length to the view builder, so this is an absolute offset, not a scale. Estimate:
  the default third-person arm is about 2 m on a human-sized character - 1.0-1.5 for "closer", step towards ~2.2 for
  the head. Tune in game (the menu applies immediately, no restart).
- What an offset can NOT fix (why first person stays experimental): the game aims, interacts and frames dialogue /
  cutscenes with its OWN camera, so a large offset desyncs the reticle and interaction rays from what the eye sees,
  and cutscene cameras get the same shift. The character is still drawn - at head height the head / hair mesh is in
  front of the eye and the body is visible looking down. Hiding it needs a data change (mesh / material swap) or
  skipping the character's draw calls in the command-list hook; true VR first person would also want the game camera's
  yaw driven by the headset (input injection), not only used as the base frame.
- Data route, no code: the Nexus "Centered Camera" mod (mods/713) is a Frosty Mod Manager patch of game data - open its
  .fbmod in Frosty Editor to see which camera asset / fields it touches, then patch that asset's distance / offset.
  That moves the game's own camera (aiming stays correct) but it breaks on game patches (reported after the March 2025
  patch), conflicts with other camera mods, and cannot be tuned per headset. Both routes compose: the hook offsets
  whatever the data says.
- Compile-verified only (MSVC 19.5: fbview.cpp / config.cpp / menu.cpp), not yet tested in game.

- Post-cutscene frame drops were an OOM thrash loop: `eWarnOutOfVRAM` reached 2809+, and `ReplayForceRecover()` ran nearly every frame, reallocating snapshots each time. Fixes: recover at most once per 2 s, pause snapshots for 180 frames after OOM, and snapshot only small bloom mips already seen in the previous frame instead of every first-seen transient. Build 21:05:38.
- Bloom-on-at-load regression: bloom mips created in the first frames have no `g_prevInputs` identity, so `left inputs taken` stayed 0 and the left post chain remained white until bloom was toggled. Added exact current-batch copies for small 2D mips (bounded to 64), while keeping first-seen snapshot clones out. The HUD panel can be absent in a new area because `ReplayHudActive` needs a UI target and a =200-frame stereo streak; until then UI is painted into the eyes. Build 21:16:04.
- HUD disappearing in a later area: `published ... 0 with HUD layer` for long runs and no `HUD target` lines. The exact matcher requires an output-size RGBA8 RT after the replay start; this area uses a different UI target/size. Added a relaxed full-screen RGBA8 fallback target and a `HUD target fallback` log. Build 21:23:26.
- HUD anchor behavior: `hud_anchor=world` places the panel in the recentred OpenXR LOCAL space (fixed in the physical room), not in the game character/world. Because the game camera is head-tracked, a room-fixed panel can appear to follow/detach relative to the moving scene. `head` uses VIEW space; neither mode can follow the game world without game-camera world tracking. Microstutter spikes coincide with eWarnOutOfVRAM/recovery (`game post right eye 17.34 ms`, `frame period 84.38 ms`) and HUD target fallback changes, not the panel pose.
- Experimental `hud_anchor = game`: HUD pose comes from the paired rendered-frame head/game-view pose (`FbViewHudPose`), placed distance/height in front of the current game view and converted from the recentred frame to LOCAL. Falls back to world if no paired pose. Select HUD -> Panel anchor -> Game view (experimental). Build 22:22:28.
- Experimental `hud_anchor = gamebase`: camera-fixed HUD. Captures the game-camera base pose at activation, then ignores the HMD pose and applies only game-camera translation/yaw (right stick) to the panel. Menu: HUD -> Panel anchor -> Game camera (right stick). Existing `game` remains HMD-relative. Build 16:23:09 (Nov 26).
- Optional replay snapshot experiments (2026-11-26, default off): `stereo_replay_snapshot_epoch` ties snapshot clones to a frame-graph generation (composite / UI target / DLSS outputs / replay boundaries); clones from an older graph are retired instead of restored. `stereo_replay_snapshot_rbw` snapshots only resources the replay reads before it first writes them, so fully overwritten bloom/effect targets skip the pre-range copy. Both are exposed in Debug and leave the existing `stereo_replay_snapshot = 2` path unchanged by default. Diagnostics: `replay: snapshot graph epoch ...` and the 10 s `replay: snapshot policy: ...` line.
- Graph-epoch follow-up (2026-11-27): the first signature included the rotating composite/DLSS pointers and list bounds, so it changed several times per frame (e.g. 283 epochs / 7691 clone retirements in 10 s) and caused lag, OOM and missing HUD layers. The signature now uses only the UI target and stable output/composite descriptors. Snapshot epochs are also scoped to `g_snaps` / `g_leftSnaps`, not history/depth/constant clones.
- Eye health probe / Fast + auto-recover (2026-11-27, default off): `stereo_replay_eye_probe` reads a 64x64 sample (4x4 tiles) of the left and right composites every 30 frames via a 16 KB readback per eye and logs mean / variance / black / white / diff. `stereo_replay_snapshot_auto` starts at snapshots 0; after two bad health samples it calls ReplayForceRecover, switches to 2 for up to 8 samples, and returns to 0 after three healthy samples. Logs: `replay: eye health ...` and `replay: eye health failed ... / recovered ...`.
- Auto-recovery follow-up (2026-11-27, build 14:37): the first version flapped every ~2 s because it returned to 0 after three healthy samples while the same graph was known to need 2. It now latches 2 for the current graph key (UI target + output size), treats both-black/both-white samples as unknown instead of healthy, and only retries 0 after the graph changes and three further healthy samples.

## 2026-12-06 - Stereo Rebuild (vr_mode = rebuild), stage 30

Port of the CDVR 1.4.x "Stereo Rebuild" idea (GOTGVR AER-infill lineage; notes `sharedtools\fast_aer\CDVR_Stereo_Rebuild_Notes.md`),
"Left every frame" variant first - no DLSS history / jitter / eye-pairing problems, and no left-eye replay at all.

- fbview: Mode::Rebuild renders ONE view with the left eye's pose and symmetric frustum (no appended view); the pose
  ring's eye 1 = right eye pose + its symmetric frustum (as native stereo renders it).
- slhook: the DLSS depth tag (resource, state, extent; per command list + newest, references held) and the frame's
  near / far (SL constants, 0.06 / 20000.1) are noted; inside the evaluate (before it runs) `rebuild::CaptureDepth`
  CopyResources the depth (R32G8X24 = f19, game state E0, render size 1100x1152 at 2200x2304 output) into a 2-slot ring
  on the game's own list - only barriers + a copy, no pipeline state touched.
- replay_classic mode 2 (`RebuildBatch`): the composite batch runs as is with the HUD grabbed / blanked (same HUD-target
  rule as stereo), the composite is copied to our texture, and `rebuild::Record` runs Clear / Splat / Resolve compute
  on our own list into a UAV copy of the composite format (R10G10B10A2). Pairing: the newest capture whose list was
  submitted (queue order = GPU order); poses by the frame's left camera (FbViewStereoPosesForCam). No depth -> the left
  image in both eyes from the left pose (mono), never nothing.
- Cameras: all in the left eye's camera space; right eye = OpenXR L->R eye transform x world_scale (logged: offset
  0.0630 0 0 m). Depth -> view distance: reversed Z, z = n f / (d (f - n) + n).
- Resolve: 4 nearest map texels, the one the drawn eye's depth agrees with best (7 %); cracks from the farthest 3x3
  neighbour; gaps: farthest key in rings 2..96 texels, looked up at THAT texel's own ray / depth (CDVR trap 2).
- Test 181 (dev PC, main menu scene): every frame rebuilt (2902 / 10 s, 0 stale / failed); L-R disparity at 6 patches
  -4 -2 -1 -6 -3 -1 px vs native stereo -4 -2 -1 -7 -3 -1 px; ~4.5 % of right-eye pixels are gap fill (thin outlines at
  foliage / object edges); game frames ~2-3x native stereo on the dev PC (noisy windows). Menu: View > Mode > Stereo
  Rebuild; Debug > Rebuild: tint filled gaps. Not yet tried: gameplay, cutscenes, 5090, Alternate mode.

## 2026-12-06 - Stereo Rebuild Alternate (rebuild_alternate), stage 31

- fbview: drawn eye = build parity (rebuild_alternate) with its own pose / symmetric frustum; the pose ring stores the
  drawn eye and both eyes' world cameras (ApplyPose(base, eye pose)); `FbViewRebuildFrameForCam` returns them by the
  DLSS camera. Previous-camera stays "what was rendered last frame" (= the other eye), so the one DLSS context's motion
  vectors include the eye change (no per-eye DLSS contexts, jitter not synced - each eye sees every other phase).
- rebuild: cameras from world transforms (double) in the drawn eye's space. Gap order: held image of the rebuilt eye
  (its last drawn frame, <= 2 frames old) reprojected at the background depth found in the rings (green in the debug
  view) -> background stretch (blue) -> direction only (purple).
- Test 182: alternate 1048 / 1049 left / right per 10 s, every rebuilt eye with held infill, 0 stale / failed; in a
  gameplay alley the disocclusion behind the character in the rebuilt eye comes from its previous frame (~1.9 % of
  pixels green, 0.5 % blue). Left-every-frame unchanged. Same cost either way (~206-208 fps dev PC).
- Not done from the CDVR notes: JitterSync (per-eye DLSS histories), smoothing pass, PWM sharpness pulse, seamless
  infill edges.

## 2026-12-06 - Rebuild Alternate per-eye DLSS (rebuild_dlss_per_eye), test 183 (build t183, a91c86a)

- slhook: right-eye frames' whole DLSS pass (SetTag / SetConstants / Evaluate, options copied) on Streamline viewport 1;
  the frame's eye = depth-tag-group parity, checked at SetConstants against the pose ring by the frame's camera.
- fbview: previous camera for motion vectors = that eye's own last camera (two frames back). Objects' own motion vectors
  stay one frame (engine) - fast movers may trail with per-eye on.
- Test 183: 1048 / 1048 left / right per 10 s, ~1048 viewport-1 evaluates per 10 s, 0 DLSS failures, only 2 eye
  corrections (both at start-up), eyes normal (L-R 2.8). Shared-history run unchanged. Visual difference needs the
  headset.
- Source rule (sharedtools\source_code.txt) adopted: builds\<id>\src\ zips for release_1.0 .. stage31 + t183,
  source_backup\, tools/stage_testbuild.sh. Pushing to GitHub now needs the user's permission per push.

## 2026-12-07 - user test: rebuild picked live with stereo_replay_engine = v2 -> flat screen (fixed, t185 e4f9360)

- User log: config had stereo_replay_engine = v2 (1.0.4 candidate testing); menu switch stereo -> rebuild gave the replay
  mode 0 and fbview published nothing -> flat-screen fallback. Fix: fbview runs head mode in that case (restart needed;
  vr_mode = rebuild picks the classic engine at start-up). Test 185: live switch -> "submitting projection (mono)";
  restart -> classic engine, rebuild 1131 / 1132 per 10 s.
- Test 186 (classic): live stereo -> rebuild -> stereo -> rebuild -> stereo in one session works (rebuild 1123 / 1123 and
  1210 / 1211 per 10 s, stereo 527 / 570 replays per 10 s, no errors).
- Game update 2026-12-07 did not change the exe (0x073b7000 0x6773a30b, cached addresses valid) - test 184.

## 2026-12-07 - live render resolution (t189 490a89f) + frame limit note

- Test 187 (render_resolution_live = 1): 0.6 -> 0.8 -> 0.6 -> 0.8 in game, rebuild and stereo sessions: both eyes fine
  after every resize. Live is now the default (render_resolution_live = 0 = once per launch); menu render resolution /
  scale / max height apply live after 1.5 s settle. Test 189 (no key): two resizes per mode, both eyes fine, mod removed.
- User log 2026-12-07 (5090, rebuild left-every-frame, 1.2x): game_fps_divider 0 -> 70-100 fps uncapped but only 65-89
  new frames/s reached the 90 Hz headset (uneven); divider 1 -> exactly 900 / 10 s rebuilt and published, smooth.
  Native stereo in the same session 41-50 fps (divider 2 territory).
