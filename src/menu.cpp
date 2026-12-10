// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE

// In-headset settings menu (vrkit / Dear ImGui), drawn on the XR thread's own D3D11 device and shown by xr_host as
// a quad layer on top of everything. Open / close: Insert, or hold L3 + R3. World-anchored by default (it stays where
// it opened; menu_anchor = head makes it follow the headset).
//
// Every option is a config.txt key: a change is written into the in-memory config and the normal apply functions
// (XrHostApplyConfig / FbViewApplyConfig) re-read it, so the menu and the file can never disagree. The file is
// rewritten when the menu closes (vrkit Options::Save keeps comments and order).
#include <windows.h>
#include <d3d11.h>
#include <string>
#include <cstdio>
#include "menu.h"
#include "vrkit_options.h"
#include "vrkit_menu.h"
#include "globals.h"
#include "log.h"
#include "xr_host.h"
#include "fbview.h"
#include "window_size.h"
#include "replay.h"
#include "slhook.h"
#include "limiter.h"
#include "imgui.h"
#include "menu_fonts.inc"

namespace davg {

namespace {
struct MenuCfg {
    std::string vrMode = "stereo";
    float worldScale = 1.0f;
    float camFwd = 0.0f, camRight = 0.0f, camUp = 0.0f;   // camera_forward / _right / _up: render camera offset in game metres
    int latency = 1;
    bool level = true;
    bool perEye = true;
    std::string tagRouting = "order";
    float sharpen = 0.0f;
    bool crashGuard = true;   // crash_guard_emitter (upstream 1.0.2, gameguards.cpp)
    bool fov = false, fovPeriph = false, fovTaa = true, fovBorder = false; float fovW = 0.6f, fovH = 0.6f; std::string fovGaze = "off"; bool vrsOn = false, vrs4 = false; float vrsIn = 0.6f, vrsMid = 2.0f;
    std::string fovPreset = "game"; float taaBlend = 0.1f; bool taaJitter = true;
    std::string rightJitter = "game";
    bool history = true;
    bool replayEnabled = true;
    std::string replayEngine = "classic";
    int replaySnapshot = 2, replayStartShift = 1;
    bool snapEpoch = false, snapRbw = false, eyeProbe = false, snapAuto = false;   // optional replay snapshot experiments
    int maxHeight = 4300;   // render_max_height: caps the auto render size (above ~4300 the left eye can break)
    std::string replayDebug = "0";
    bool sceneHistory = true;
    bool leftDepth = false;   // stereo_replay_left_depth: left eye's depth for the replayed range (diagnostic)
    bool viewConsts = false;  // stereo_replay_view_consts: per-view constant/parameter buffers (diagnostic)
    bool hudLayer = true;
    float hudWidth = 1.4f, hudDistance = 1.5f, hudHeight = -0.05f;
    std::string hudAnchor = "world";
    float screenWidth = 3.2f, screenDistance = 2.5f;
    std::string renderRes = "auto";
    float renderScale = 1.0f;
    std::string menuAnchor = "world";
    std::string pacing = "game";
    bool swapEyes = false;
    bool monoLeft = false;
    int divider = 0;
    bool rebuildDebug = false;
    bool rebuildAlt = false;     // rebuild_alternate: left / right drawn on alternate frames
    bool rebuildPerEyeDlss = false;   // rebuild_dlss_per_eye   // rebuild_debug_view: tint the pixels the drawn eye could not see
} M;
vrkit::menu::Placement g_place;
bool g_ok = false;

void ApplyAll() {
    // in-memory config <- every option's value, then the regular apply paths re-read it
    for (auto& o : vrkit::Options::Get().All())
        if (!o.key.empty() && o.key.rfind("menu_", 0) != 0) G().cfg.Set(o.key.c_str(), vrkit::Options::Get().ValueText(o));
    XrHostApplyConfig();
    FbViewApplyConfig();
    LimiterApplyConfig();
    // render size: only when one of its keys changed (re-applying resets the resize wait)
    static std::string lastRes;
    std::string res = G().cfg.GetStr("render_resolution", "auto") + "|" + G().cfg.GetStr("render_scale", "1.0") + "|" + G().cfg.GetStr("render_max_height", "4300");
    if (res != lastRes) { if (!lastRes.empty()) WindowSizeApplyConfig(); lastRes = res; }
}
void ApplyPlacement() { g_place.anchor = M.menuAnchor == "head" ? 1 : 0; }

const char* ModeName() { int m = FbViewMode(); return m == 2 ? (FbViewRebuild() ? "rebuild" : "stereo") : m == 1 ? "head" : "flat"; }

std::string Status() {
    static DWORD t0 = GetTickCount(); static uint64_t f0 = ReplayFrameCount(); static float fps = 0;
    DWORD now = GetTickCount();
    if (now - t0 >= 1000) { uint64_t f = ReplayFrameCount(); fps = (f - f0) * 1000.0f / float(now - t0); f0 = f; t0 = now; }
    char b[128];
    snprintf(b, sizeof(b), "%.0f fps | %s%s | HUD %s", fps, ModeName(), FbViewMode() == 2 ? (ReplayLastFrameStereo() ? " ok" : " (no replay)") : "",
             ReplayHudActive() ? "panel" : "in eyes");
    return b;
}
} // namespace

bool MenuInit(ID3D11Device* dev, ID3D11DeviceContext* ctx) {
    if (g_ok) return true;
    if (!G().cfg.GetBool("menu_enabled", true)) return false;
    vrkit::SetLog([](const char* m) { LOGI("%s", m); });
    Config& c = G().cfg;
    M.vrMode = c.GetStr("vr_mode", "stereo");
    M.rebuildDebug = c.GetBool("rebuild_debug_view", false);
    M.rebuildAlt = c.GetBool("rebuild_alternate", false);
    M.rebuildPerEyeDlss = c.GetBool("rebuild_dlss_per_eye", false);
    M.worldScale = c.GetFloat("world_scale", 1.0f);
    M.latency = c.GetInt("pose_latency_frames", 1);
    M.level = c.GetBool("level_camera", true);
    M.camFwd = c.GetFloat("camera_forward", 0.0f); M.camUp = c.GetFloat("camera_up", 0.0f); M.camRight = c.GetFloat("camera_right", 0.0f);
    M.perEye = c.GetBool("stereo_dlss_per_eye", true);
    M.tagRouting = c.GetStr("stereo_dlss_tag_routing", "order");
    M.sharpen = c.GetFloat("lumasharpen", 0.0f);
    M.crashGuard = c.GetBool("crash_guard_emitter", true);
    M.fov = c.GetBool("fov_dlss", true); M.fovPeriph = c.GetBool("fov_dlss_periphery", false); M.fovTaa = c.GetBool("fov_dlss_periphery_taa", true); M.fovBorder = c.GetBool("fov_dlss_border", false);
    M.fovPreset = c.GetStr("fov_dlss_centre_preset", "game"); M.taaBlend = c.GetFloat("fov_dlss_taa_blend", 0.1f); M.taaJitter = c.GetBool("fov_dlss_taa_jitter", true);
    M.fovGaze = c.GetStr("fov_dlss_gaze", "off"); M.vrsOn = c.GetBool("fov_vrs", false); M.vrs4 = c.GetBool("fov_vrs_outer_4x4", false); M.vrsIn = c.GetFloat("fov_vrs_inner", 0.6f); M.vrsMid = c.GetFloat("fov_vrs_mid", 2.0f); M.fovW = c.GetFloat("fov_dlss_width", 0.6f); M.fovH = c.GetFloat("fov_dlss_height", 0.6f);
    M.rightJitter = c.GetStr("stereo_dlss_right_jitter", "game");
    M.history = c.GetBool("stereo_replay_history", true);
    M.replayEnabled = c.GetBool("stereo_replay", true);
    M.replayEngine = c.GetStr("stereo_replay_engine", "classic") == "v2" ? "v2" : "classic";
    M.replaySnapshot = c.GetInt("stereo_replay_snapshot", 2);
    M.snapEpoch = c.GetBool("stereo_replay_snapshot_epoch", false);
    M.snapRbw = c.GetBool("stereo_replay_snapshot_rbw", false);
    M.eyeProbe = c.GetBool("stereo_replay_eye_probe", false);
    M.snapAuto = c.GetBool("stereo_replay_snapshot_auto", false);
    M.replayStartShift = c.GetInt("stereo_replay_start_shift", 1);
    M.replayDebug = c.GetInt("stereo_replay_debug", 0) == 2 ? "2" : "0";
    M.sceneHistory = c.GetBool("stereo_scene_history", false);
    M.leftDepth = c.GetBool("stereo_replay_left_depth", false);
    M.viewConsts = c.GetBool("stereo_replay_view_consts", false);
    { std::string h = c.GetStr("hud_layer", "1"); M.hudLayer = !(h == "0" || h == "false"); }
    M.hudWidth = c.GetFloat("hud_width", 1.4f); M.hudDistance = c.GetFloat("hud_distance", 1.5f); M.hudHeight = c.GetFloat("hud_height", -0.05f);
    M.hudAnchor = c.GetStr("hud_anchor", "world");
    M.screenWidth = c.GetFloat("screen_width", 3.2f); M.screenDistance = c.GetFloat("screen_distance", 2.5f);
    M.renderRes = c.GetStr("render_resolution", "auto");
    M.renderScale = c.GetFloat("render_scale", 1.0f);
    M.maxHeight = c.GetInt("render_max_height", 4300);
    g_place.distance = c.GetFloat("menu_distance", 1.0f);
    g_place.width = c.GetFloat("menu_width", 0.8f);
    g_place.offsetY = c.GetFloat("menu_height", -0.05f);
    M.menuAnchor = c.GetStr("menu_anchor", "world");
    M.pacing = c.GetStr("xr_pacing", "game");
    M.swapEyes = c.GetBool("swap_eyes", false);
    M.monoLeft = c.GetBool("left_eye_mono", false);
    M.divider = c.GetInt("game_fps_divider", 1);
    ApplyPlacement();

    auto& o = vrkit::Options::Get();
    auto apply = [] { ApplyAll(); };
    auto applyMono = [] { ApplyAll(); ReplayForceRecover(); LOGI("menu: mono-left toggled - replay state reset"); };
    // View
    auto& mode = o.AddChoice("View", "vr_mode", "Mode", &M.vrMode, {"stereo", "rebuild", "head", "flat"},
                             "stereo: native per-eye 3D (the game draws both eyes).\n"
                             "rebuild: Stereo Rebuild - the game draws the left eye only and the right eye is rebuilt from its\n"
                             "depth: much faster, but edges of near objects can show small artifacts. Needs DLSS. Switching to it\n"
                             "from Stereo with the v2 replay engine needs a game restart (head-tracked until then).\n"
                             "head: one image, head tracked. flat: virtual screen. F8 cycles too.", apply);
    mode.choiceLabels = {"Stereo (3D)", "Stereo Rebuild (faster)", "Head tracked (mono)", "Flat screen"};
    o.AddBool("View", "rebuild_alternate", "Rebuild: alternate eyes", &M.rebuildAlt,
              "Stereo Rebuild only. Off: the game draws the left eye every frame, the right eye is always rebuilt.\n"
              "On: the game draws left and right on alternate frames; the other eye is rebuilt, its gaps filled from\n"
              "its own previous frame (both eyes get real pixels; some shimmer between the eyes is possible).", apply);
    o.AddBool("View", "rebuild_dlss_per_eye", "Rebuild: DLSS per eye", &M.rebuildPerEyeDlss,
              "Alternate eyes only. Off: one DLSS history that follows the drawn eye (it sees the eye change as camera\n"
              "motion). On: each eye keeps its own DLSS history (as native stereo); camera motion is measured from that\n"
              "eye's own last frame, but moving characters' motion is still one frame - fast movers can trail.", apply);
    o.AddFloat("View", "world_scale", "World scale", &M.worldScale, 0.25f, 4.0f, 0.05f, 2,
               "Game metres per real metre. Higher = the world looks smaller, depth stronger.", apply);
    o.AddInt("View", "pose_latency_frames", "Pose latency (frames)", &M.latency, 0, 4, 1,
             "Game frames between the camera update and the frame that shows it.", apply);
    o.AddBool("View", "level_camera", "Level camera", &M.level, "The headset supplies pitch / roll (the game camera's are removed).", apply);
    o.AddFloat("View", "camera_forward", "Camera closer (m)", &M.camFwd, -2.0f, 4.0f, 0.05f, 2,
               "Moves the render camera towards what the game camera looks at, in game metres. 0 = the game's camera,\n"
               "1.0-2.0 = closer to the character, ~2.2 = at the head (first-person experiment: the head / hair mesh is\n"
               "in front of the eye and your body is visible). The game still aims / interacts from its own camera, so\n"
               "large values put the reticle off what you see; cutscenes get the same shift.", apply);
    o.AddFloat("View", "camera_up", "Camera up (m)", &M.camUp, -1.0f, 2.0f, 0.05f, 2,
               "Up / down offset in the game camera's frame. For first person, raise it until the eye sits in the head.", apply);
    o.AddFloat("View", "camera_right", "Camera right (m)", &M.camRight, -1.0f, 1.0f, 0.05f, 2,
               "Left / right offset in the game camera's frame (0 = as the game frames it).", apply);
    o.AddBool("View", "swap_eyes", "Swap eyes", &M.swapEyes, "Diagnostic: shows the left image to the right eye. If depth looks inside-out, this fixes it\n(and please report it).", apply);
    o.AddBool("View", "left_eye_mono", "Left eye = right (mono fallback)", &M.monoLeft,
              "Workaround: shows the right eye image in both eyes. Use when the left eye is white and a graphics setting change is not available (e.g. UI menus).", applyMono);
    o.AddAction("View", "Recentre (F9)", [] { XrHostRecenter(); }, "Forward = where you are looking now.");
    o.AddFloat("View", "screen_width", "Flat screen width (m)", &M.screenWidth, 1.0f, 8.0f, 0.1f, 1, "Flat mode only.", apply);
    o.AddFloat("View", "screen_distance", "Flat screen distance (m)", &M.screenDistance, 1.0f, 8.0f, 0.1f, 1, "Flat mode only.", apply);
    // HUD
    o.AddBool("HUD", "hud_layer", "HUD on its own panel", &M.hudLayer,
              "On: minimap / quest text / menus on a panel. Off: painted into both eyes. F10 hides the panel.", apply);
    o.AddFloat("HUD", "hud_width", "Panel width (m)", &M.hudWidth, 0.4f, 4.0f, 0.05f, 2, "", apply);
    o.AddFloat("HUD", "hud_distance", "Panel distance (m)", &M.hudDistance, 0.5f, 5.0f, 0.05f, 2, "", apply);
    o.AddFloat("HUD", "hud_height", "Panel height (m)", &M.hudHeight, -1.5f, 1.5f, 0.02f, 2, "Up (+) or down (-) from eye level.", apply);
    auto& ha = o.AddChoice("HUD", "hud_anchor", "Panel anchor", &M.hudAnchor, {"world", "head", "game", "gamebase"},
                           "world: fixed in front of the recentred view. head: follows the headset.\ngame: experimental, in front of the rendered game view.\ngamebase: experimental, camera-fixed; moves with the right stick, not the HMD.", apply);
    ha.choiceLabels = {"World (fixed)", "Head (follows)", "Game view (HMD-relative)", "Game camera (right stick)"};
    o.AddAction("HUD", "Re-anchor camera HUD", [] { FbViewResetHudAnchor(); LOGI("menu: camera HUD re-anchored"); },
                "Game camera anchor only: put the panel back at the current game view (also happens on F9 / Apply).");
    // Display
    std::vector<std::string> rr = {"auto", "auto16x9", "game", "1920x1080", "2560x1440", "3840x2160"};
    bool known = false; for (auto& r : rr) if (r == M.renderRes) known = true;
    if (!known) rr.push_back(M.renderRes);
    auto& res = o.AddChoice("Display", "render_resolution", "Render resolution (per eye)", &M.renderRes, rr,
                            "auto: the headset's own eye resolution x render scale. auto16x9: 16:9 at the eye height.\nApplied live (the game window is resized).", apply);
    auto& scl = o.AddFloat("Display", "render_scale", "Render scale (auto)", &M.renderScale, 0.4f, 1.5f, 0.05f, 2,
                           "Multiplies the headset's recommended eye height. Applied live, about a second after you stop changing it.", apply);
    auto& mh = o.AddInt("Display", "render_max_height", "Max eye height (px)", &M.maxHeight, 0, 5104, 8,
                        "Caps the height of auto / auto16x9 (0 = no cap). Keep it at or below 4300: above that the left eye\ncan break, and every extra pixel costs GPU time (22 MP/eye drops heavy scenes to ~10 fps).\nApplied live.", apply);
    auto& pc = o.AddChoice("Display", "xr_pacing", "Frame pacing", &M.pacing, {"game", "headset"},
                           "game: submit only new game frames (SteamVR sees the real fps; reprojection / motion smoothing).\nheadset: re-send the last frame every headset frame.", apply);
    pc.choiceLabels = {"Game (real fps)", "Headset (always 90)"};
    o.AddInt("Display", "game_fps_divider", "Frame limit (refresh / N)", &M.divider, 0, 4, 1,
             "1 (default) = the headset refresh (90 Hz -> 90 fps), in step with the display. 2 = half (-> 45), 3 = a third (-> 30):\n"
             "for frame generation (OFXR-Bridge 2x / 3x, SteamVR motion smoothing) when the game cannot hold full refresh.\n"
             "0 = off (uncapped): judders in VR even at a high fps - frames arrive out of step with the display.", apply);
    o.AddBool("Display", "stereo_dlss_per_eye", "Per-eye DLSS", &M.perEye, "Off: both eyes share one DLSS history (ghosting).", apply);
    o.AddFloat("Display", "lumasharpen", "Sharpen (LumaSharpen)", &M.sharpen, 0.0f, 5.0f, 0.05f, 2,
               "Sharpens the eye images (not the HUD / menu). 0 = off, 0.65 = classic default, up to 5. Live.", apply);
    o.AddBool("Foveated DLSS", "fov_dlss", "Foveated DLSS (upscaling)", &M.fov, "DLSS (game preset) only in the centre of each eye; the rest cheaper. Live.", apply);
    auto& fg = o.AddChoice("Foveated DLSS", "fov_dlss_gaze", "Centre follows", &M.fovGaze, {"off", "eyes", "sim"},
                           "Image centre, or your eyes (headsets with OpenXR eye tracking), or a test circle.", apply);
    fg.choiceLabels = {"Image centre", "Eye tracking", "Test circle"};
    o.AddFloat("Foveated DLSS", "fov_dlss_width", "Centre width", &M.fovW, 0.2f, 1.0f, 0.05f, 2, "Fraction of the eye image.", apply);
    o.AddFloat("Foveated DLSS", "fov_dlss_height", "Centre height", &M.fovH, 0.2f, 1.0f, 0.05f, 2, "Fraction of the eye image.", apply);
    o.AddBool("Foveated DLSS", "fov_dlss_periphery_taa", "Periphery smoothing (TAA)", &M.fovTaa, "Cheap temporal smoothing of the outer area (removes the sparkle). Almost free.", apply);
    o.AddFloat("Foveated DLSS", "fov_dlss_taa_blend", "Periphery new-frame blend", &M.taaBlend, 0.02f, 0.5f, 0.02f, 2,
               "Periphery TAA only: how much of the new frame is kept. Lower = calmer but softer / more ghosting on moving\nhair; higher = crisper and noisier. 0.10 is the default.", apply);
    o.AddBool("Foveated DLSS", "fov_dlss_taa_jitter", "Periphery jitter fix", &M.taaJitter,
              "Reprojects the periphery history with the DLSS sub-pixel jitter (motion vectors exclude it). Keep on: without\nit the outer area never converges and hair keeps a one-frame offset.", apply);
    o.AddBool("Foveated DLSS", "fov_dlss_periphery", "Periphery DLSS (2nd pass)", &M.fovPeriph, "A second DLSS pass for the outer area. Best quality, but with DLSS 310 it costs\nabout as much as the centre crop saves.", apply);
    std::vector<std::string> fpres = {"game", "M"};
    bool fknown = false; for (auto& r : fpres) if (r == M.fovPreset) fknown = true;
    if (!fknown) fpres.push_back(M.fovPreset);
    auto& fp = o.AddChoice("Foveated DLSS", "fov_dlss_centre_preset", "Centre DLSS preset", &M.fovPreset, fpres,
                           "DLSS model preset for the centre. game = the DLL's own default, which reconstructs thin geometry\nbest (tested on DLSS 310.7); M also works. J / K break the cropped centre there (AA breaks up, ground / foliage\nlook wrong), so they are not offered - they still work from config.txt if you want to compare.", apply);
    fp.choiceLabels = {"Game / DLL default", "Preset M"};
    if (!fknown) fp.choiceLabels.push_back(M.fovPreset + " (not recommended)");
    o.AddBool("Foveated DLSS", "fov_vrs", "VRS foveated rendering", &M.vrsOn, "Coarser shading toward the edges while the scene is drawn (GPU VRS tier 2). Live.", apply);
    o.AddFloat("Foveated DLSS", "fov_vrs_inner", "VRS full-detail size", &M.vrsIn, 0.2f, 1.0f, 0.05f, 2, "Centre region shaded at full rate (fraction of the image).", apply);
    o.AddFloat("Foveated DLSS", "fov_vrs_mid", "VRS 2x2 size", &M.vrsMid, 0.2f, 2.0f, 0.05f, 2, "Up to here: 1 shade per 2x2 pixels. Beyond: 4x4 (or 2x2).", apply);
    o.AddBool("Foveated DLSS", "fov_vrs_outer_4x4", "VRS 4x4 outside", &M.vrs4, "Off: 2x2 everywhere outside the full-detail region.", apply);
    o.AddBool("Foveated DLSS", "fov_dlss_border", "Show centre border", &M.fovBorder, "Draws the edge of the centre region in red.", apply);
    // (2026-11-04) removed from the menu: right-eye DLSS jitter / input routing tests, per-eye post / scene history -
    // the jaggy right eye was an old DLSS DLL (3.7) in the game folder; none of these changed it (user).
    // Replay diagnostics (many of these keys have no other menu entry)
    o.AddAction("Debug", "Reset replay defaults", [] {
        M.replayEnabled = true; M.history = true;
        M.replaySnapshot = 2; M.snapEpoch = false; M.snapRbw = false; M.eyeProbe = false; M.snapAuto = false; M.replayStartShift = 1; M.replayDebug = "0";
        G().cfg.Set("stereo_replay_left_inputs", "true");   // overwrite a stale diagnostic value; per-eye inputs are mandatory
        ApplyAll(); LOGI("menu: replay diagnostics reset (stereo on, history on, per-eye inputs on, snapshots 2, shift 1, left DLSS)");
    }, "Restores: native stereo replay On, per-eye history On, per-eye inputs On, snapshots 2, start shift 1, left DLSS image.");
    o.AddBool("Debug", "rebuild_debug_view", "Rebuild: tint filled gaps", &M.rebuildDebug,
              "Stereo Rebuild only: the right-eye pixels the left eye could not see are tinted (blue: background\n"
              "stretched over the gap, purple: nothing found nearby).", apply);
    o.AddAction("Debug", "Recover left eye / replay", [] { ReplayForceRecover(); },
                "Clears every replay snapshot, temporal history, descriptor/state cache and saved left-DLSS copy, then rebuilds them next frame.\nUse this if the left eye turns white/stale after a menu or cutscene.");
    auto& reng = o.AddChoice("Debug", "stereo_replay_engine", "Left-eye replay engine", &M.replayEngine, {"classic", "v2"},
                             "classic: the replay of releases 1.0 - 1.0.3. v2: Indath's rework (exact-only left inputs, smaller\n"
                             "snapshots, VRAM recovery, left-depth / view-constant experiments). Applied at the next game start.", apply);
    reng.choiceLabels = {"Classic (1.0.3)", "v2 (rework)"};
    reng.needsRestart = true;
    o.AddBool("Debug", "stereo_replay", "Native stereo replay", &M.replayEnabled,
              "Off: disables the reconstructed left eye entirely. Diagnostic for left-eye-only corruption.", apply);
    o.AddBool("Debug", "stereo_replay_history", "Per-eye post history", &M.history,
              "Keeps each eye's temporal post history separate. Off is a diagnostic / possible menu workaround.", apply);
    o.AddBool("Debug", "stereo_replay_left_depth", "Left-eye depth for replay", &M.leftDepth,
              "Experimental (default off). Gives the replayed left-eye post range the LEFT view's depth instead of the right\nview's: depth-driven layers (soft/volumetric particles, fire glow in fog, volumetrics, SSAO/SSR, refraction) then\nland where they belong. Watch 'depth: ... substituted' in davgvr.log. GPU cost: 3 depth copies per frame.", apply);
    o.AddBool("Debug", "stereo_replay_view_consts", "Per-view constants (exp.)", &M.viewConsts,
              "Experimental (default off). Hands the replayed range the LEFT view's small constant/parameter buffers\n(view / projection / scale of the effect passes) instead of the right eye's. Learned over frames; check\n'view consts:' lines in davgvr.log for how many buffers were captured / substituted.", apply);
    o.AddInt("Debug", "stereo_replay_snapshot", "Replay snapshots", &M.replaySnapshot, 0, 2, 1,
             "2: snapshot/restore resources the replay writes (default). Read-only inputs are never copied. Lower values are diagnostic.", apply);
    o.AddBool("Debug", "stereo_replay_snapshot_epoch", "Snapshot graph epochs (exp.)", &M.snapEpoch,
              "Experimental (default off). Ties snapshot clones to the current frame graph. When the character screen, a\ncutscene or an area load builds a different graph, clones from the old graph are retired instead of being\nrestored into the new one. This targets the stale white left eye after graph changes.", apply);
    o.AddBool("Debug", "stereo_replay_snapshot_rbw", "Snapshot read-before-write only (exp.)", &M.snapRbw,
              "Experimental (default off). Snapshots only resources the replay reads before it first writes them. Bloom\nmips and effect targets that are fully written before use no longer get a snapshot copy (less VRAM / copy\nbandwidth). Watch the 'snapshot policy' line in davgvr.log.", apply);
    o.AddBool("Debug", "stereo_replay_eye_probe", "Eye health logging (exp.)", &M.eyeProbe,
              "Logs a small left/right eye sample every 30 frames: mean, variance, black / white fraction and the\nleft-right difference. Use it to verify the auto-recovery thresholds before relying on them.", apply);
    o.AddBool("Debug", "stereo_replay_snapshot_auto", "Fast + auto-recover (exp.)", &M.snapAuto,
              "Starts with replay snapshots 0 for speed. A low-cost eye-health probe detects a black, white or flat\nleft eye; the mod then clears the replay state and temporarily uses snapshots 2, returning to 0 after healthy\nframes. This is a heuristic, default off.", apply);
    o.AddInt("Debug", "stereo_replay_start_shift", "Replay start shift", &M.replayStartShift, 0, 4, 1,
             "Lists to skip after the last DLSS pass before starting the left replay. Default 1 with per-eye DLSS.", apply);
    auto& rdbg = o.AddChoice("Debug", "stereo_replay_debug", "Replay DLSS source", &M.replayDebug, {"0", "2"},
                             "0: normal left-eye DLSS image. 2: diagnostic replay using the right DLSS image (isolates DLSS artifacts from replayed post-processing).", apply);
    rdbg.choiceLabels = {"Left eye image", "Right eye image (diagnostic)"};
    o.AddAction("Debug", "Dump frame (DLSS + HUD + screen)", [] { ReplayDlssDump(); ReplayHudProbe(); XrHostRequestDump(); },
                "Queues all three captures from the same menu state: DAVGVR\\dlss_*, rt8_*, screen_* / hud_*.");
    o.AddAction("Debug", "Dump frame lite (left inputs + screen)", [] { ReplayDlssDumpLite(); XrHostRequestDump(); },
                "Lighter dump: left inputs + screen only (no 10 x 60 MB raw range readbacks). Use this if the full dump hangs.");
    // Debug
    o.AddBool("Debug", "crash_guard_emitter", "Effects crash guard", &M.crashGuard,
              "Skips an empty effect resource slot instead of crashing (game bug seen in VR,\n" 
              "effects system). Logged as 'guard:' in davgvr.log. Default on.", apply);
    o.AddAction("Debug", "Dump headset image", [] { XrHostRequestDump(); }, "DAVGVR\\screen_NNN.bmp (+ hud_NNN.bmp).");
    o.AddAction("Debug", "Dump DLSS outputs", [] { ReplayDlssDump(); }, "Both eyes' DLSS images: DAVGVR\\dlss_*.bmp (send them with the log).");
    o.AddAction("Debug", "HUD probe", [] { ReplayHudProbe(); }, "Reads back the UI targets before the composite: DAVGVR\\rt8_*.bmp.");
    o.AddAction("Debug", "HUD trace", [] { ReplayHudTraceArm(); }, "Logs the render targets of the final stage (davgvr.log 'hudtrace').");
    o.AddAction("Debug", "Command list trace", [] { ReplayTraceArm(1); }, "Logs one frame's barriers (davgvr.log 'trace').");
    o.AddAction("Debug", "Reload config.txt", [] {
        G().cfg.Load(G().cfgPath.c_str()); XrHostApplyConfig(); FbViewApplyConfig(); LOGI("menu: config reloaded"); },
        "Re-reads the file (values edited outside the menu).");
    // Menu panel
    o.AddFloat("Menu", "menu_distance", "Distance (m)", &g_place.distance, 0.4f, 3.0f, 0.05f, 2, "How far away this panel is.");
    o.AddFloat("Menu", "menu_width", "Width (m)", &g_place.width, 0.3f, 2.0f, 0.05f, 2, "");
    o.AddFloat("Menu", "menu_height", "Height (m)", &g_place.offsetY, -1.0f, 1.0f, 0.02f, 2, "Up (+) or down (-) from eye level.");
    auto& ma = o.AddChoice("Menu", "menu_anchor", "Anchor", &M.menuAnchor, {"world", "head"},
                           "world: stays where it opened (turn your head to read it). head: follows the headset.", [] { ApplyPlacement(); });
    ma.choiceLabels = {"World (fixed)", "Head (follows)"};

    vrkit::menu::Settings s;
    s.title = "Dragon Age: The Veilguard VR";
    s.configPath = G().cfgPath;
    s.statusLine = [] { return Status(); };
    s.input.chordHoldMs = c.GetInt("menu_hold_ms", 300);
    if (c.GetStr("menu_theme", "veilguard") != "plain") {
        // Veilguard look (reference screenshots tests 172-173, user chose it over the shared vrkit theme 2026-11-28):
        // deep violet panel, lilac-white text, peach-copper accents, copper rules with diamond end caps and a centre
        // notch, violet double-diamond selection marker; Marcellus / Cinzel (OFL) stand in for the game's own fonts.
        // menu_theme = plain -> original vrkit look.
        auto& t = s.theme;
        t.bgTop = IM_COL32(34, 8, 66, 245); t.bgBottom = IM_COL32(14, 2, 28, 245);
        t.text = IM_COL32(249, 239, 248, 255); t.dim = IM_COL32(167, 149, 196, 255);
        t.accent = IM_COL32(255, 169, 135, 255); t.value = IM_COL32(236, 214, 236, 255);
        t.selFill = IM_COL32(6, 1, 16, 170); t.warn = IM_COL32(255, 150, 110, 255);
        t.rule = IM_COL32(206, 126, 109, 255); t.title = IM_COL32(249, 239, 248, 255);
        t.marker = IM_COL32(140, 100, 255, 255);
        t.rounding = 0.f; t.ruleThickness = 2.f; t.ornaments = true; t.centreHeader = true; t.selBand = true; t.upperTabs = true;
        t.titleScale = 1.3f; t.letterSpacing = 3.f;
        t.bodyFont = kFontMarcellus; t.bodyFontBytes = (int)sizeof(kFontMarcellus);
        t.titleFont = kFontCinzel; t.titleFontBytes = (int)sizeof(kFontCinzel);
        t.tabFont = kFontMarcellusSC; t.tabFontBytes = (int)sizeof(kFontMarcellusSC);
    }
    g_ok = vrkit::menu::Init(dev, ctx, s);
    LOGI("menu: %s (Insert or hold L3+R3; %s anchored)", g_ok ? "ready" : "init FAILED", g_place.anchor ? "head" : "world");
    return g_ok;
}

bool MenuFrame() {
    if (!g_ok) return false;
    static bool wasOpen = false;
    if (!wasOpen) M.vrMode = ModeName();   // F8 may have changed it while the menu was closed
    bool open = vrkit::menu::Update();
    if (open != wasOpen) LOGI("menu: %s", open ? "opened" : "closed");
    wasOpen = open;
    return open;
}
ID3D11Texture2D* MenuTexture() { return vrkit::menu::Texture(); }
const vrkit::menu::Placement& MenuPlacement() { return g_place; }

} // namespace davg
