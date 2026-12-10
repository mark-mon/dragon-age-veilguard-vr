// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE

#include "config.h"
#include "log.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <windows.h>

namespace davg {

static std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}

bool Config::Load(const wchar_t* path) {
    FILE* f = _wfopen(path, L"r");
    if (!f) return false;
    std::lock_guard<std::mutex> lk(mu_);
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        std::string l = line;
        size_t c = l.find_first_of("#;");
        if (c != std::string::npos) l = l.substr(0, c);
        size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string k = Lower(Trim(l.substr(0, eq)));
        std::string v = Trim(l.substr(eq + 1));
        if (!k.empty()) m_[k] = v;
    }
    fclose(f);
    return true;
}

std::string Config::GetStr(const char* key, const char* def) const {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = m_.find(Lower(key));
    return it == m_.end() ? std::string(def) : it->second;
}
int Config::GetInt(const char* key, int def) const {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = m_.find(Lower(key));
    return it == m_.end() ? def : (int)strtol(it->second.c_str(), nullptr, 0);
}
float Config::GetFloat(const char* key, float def) const {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = m_.find(Lower(key));
    return it == m_.end() ? def : (float)atof(it->second.c_str());
}
bool Config::GetBool(const char* key, bool def) const {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = m_.find(Lower(key));
    if (it == m_.end()) return def;
    std::string v = Lower(it->second);
    return v == "1" || v == "true" || v == "yes" || v == "on";
}
void Config::Set(const char* key, const std::string& value) {
    std::lock_guard<std::mutex> lk(mu_);
    m_[Lower(key)] = value;
}
void Config::Dump() const {
    std::lock_guard<std::mutex> lk(mu_);
    for (auto& kv : m_) LOGI("config: %s = %s", kv.first.c_str(), kv.second.c_str());
}

static const char* kDefaultConfig =
"# Dragon Age: The Veilguard VR - config.txt (next to the game exe)\n"
"# log_level: 0 error, 1 warn, 2 info, 3 debug, 4 trace\n"
"log_level = 2\n"
"# hook_dx12: 0 = load and log only, no D3D12 / DXGI hooks\n"
"hook_dx12 = 1\n"
"# vr_enabled: 0 = no OpenXR at all (the game runs on the monitor only)\n"
"vr_enabled = 1\n"
"# Flat virtual screen (theater) in the headset: distance and width in metres, height of its centre\n"
"# relative to the eye height at the start / last recentre (F9 recentres)\n"
"screen_distance = 2.5\n"
"screen_width = 3.2\n"
"screen_height = 0.0\n"
"# Write the headset image of the Nth new game frame to DAVGVR\\screen_000.bmp (0 = off).\n"
"# DAVGVR\\dumpscreen.trigger dumps the next one on demand.\n"
"dump_frame = 0\n"
"# vr_mode: flat (virtual screen) | head (head-tracked, mono) | stereo (native per-eye, default) |\n"
"#   rebuild (Stereo Rebuild: the game draws the left eye only, the right eye is rebuilt from its depth - about\n"
"#   twice the frame rate, small artifacts at the edges of near objects; needs DLSS). F8 cycles.\n"
"vr_mode = stereo\n"
"# Stereo Rebuild options: rebuild_debug_view 1 tints the right-eye pixels the left eye could not see;\n"
"# rebuild_gap_search = how far (render pixels) to look for background around such a gap; rebuild_depth_tolerance =\n"
"# how closely the left eye's depth must agree to use its pixel (0.07 = 7 %).\n"
"# rebuild_alternate 1: the game draws left and right on alternate frames (each eye real every other frame),\n"
"# 0: left every frame (the right eye always rebuilt).\n"
"rebuild_alternate = 0\n"
"# rebuild_dlss_per_eye 1 (with rebuild_alternate): each eye keeps its own DLSS history (DLSS viewport 1 for right-eye frames).\n"
"rebuild_dlss_per_eye = 0\n"
"rebuild_debug_view = 0\n"
"rebuild_gap_search = 96\n"
"rebuild_depth_tolerance = 0.07\n"
"# level_camera: 1 = the game camera's pitch/roll are removed; the headset supplies them\n"
"level_camera = 1\n"
"# world_scale: game metres per real metre (1.0 = life size)\n"
"world_scale = 1.0\n"
"# camera_forward / camera_right / camera_up: shift the camera (both eyes) in the game camera's own frame, in game\n"
"# metres; forward = towards whatever the game camera looks at. 0 0 0 = the game's own camera.\n"
"# camera_forward 0.5-2.0 pulls the third-person camera towards the character (a big gain in VR presence). The\n"
"# third-person arm looks like roughly 2 m on a human-sized character (estimate - tune in game), so around 2.2 is at the\n"
"# head, the 'first person' position: the head / hair mesh is then in front of the eye and the body is visible when you\n"
"# look down (the mod does not hide the character). Only the render camera moves: the game still aims, interacts and\n"
"# frames cutscenes from its own camera, so large values put the reticle / interaction rays off what you see, and\n"
"# cutscene cameras get the same shift. Applied live (in-headset menu: View -> Camera closer / up / right).\n"
"camera_forward = 0\n"
"camera_right = 0\n"
"camera_up = 0\n"
"# pose_latency_frames: game frames between the camera update and the Present that shows it\n"
"pose_latency_frames = 1\n"
"# debug_fake_head_yaw_deg: oscillating fake head yaw for tests without a moving headset (0 = off)\n"
"debug_fake_head_yaw_deg = 0\n"
"# HUD (stereo): hud_layer 1 = the game's UI on its own panel, 0 = drawn into both eyes. F10 shows / hides the panel.\n"
"hud_layer = 1\n"
"# panel width and distance in metres, height of its centre relative to eye height.\n"
"# anchor: world = fixed in the recentred room | head = follows the headset | game = in front of the rendered game\n"
"# view (HMD-relative) | gamebase = experimental camera-fixed, follows the game camera / right stick but not the HMD.\n"
"hud_width = 1.4\n"
"hud_distance = 1.5\n"
"hud_height = -0.05\n"
"hud_anchor = world\n"
"hud_premultiplied = 1\n"
"# Render resolution (each eye): game = the game's own window size | auto = 16:9 at the headset's recommended eye\n"
"# height x render_scale | WxH (e.g. 2560x1440). The game window is resized (larger than the monitor if needed),\n"
"# at the title screen and again whenever it changes (menu or config reload; render_resolution_live = 0: once per\n"
"# launch, a change then needs a game restart).\n"
"render_resolution = auto\n"
"render_scale = 1.0\n"
"# render_max_height: cap the eye height of auto / auto16x9. The aspect is kept, so the width shrinks with it. Keep it at\n"
"# or below 4300: above that the left eye can break, and every extra pixel costs GPU time (4312x5104 = 22 MP/eye drops\n"
"# heavy scenes and menus to ~10 fps; 3632x4296 = 15.6 MP holds 40+ on the same PC). 0 = no cap.\n"
"render_max_height = 4300\n"
"render_resolution_hold = 1\n"
"# xr_pacing: game = submit only when the game has a new frame (the runtime sees the real frame rate, so SteamVR\n"
"# reprojection / motion smoothing can work) | headset = submit every headset frame (re-sends the last frame)\n"
"xr_pacing = game\n"
"# game_fps_divider: N = hold the game to exactly headset refresh / N, in step with the display (90 Hz: 1 -> 90 fps,\n"
"# 2 -> 45, 3 -> 30). 2 / 3 for frame generation (OFXR-Bridge 2x / 3x, SteamVR motion smoothing) when the game cannot\n"
"# hold full refresh. 0 = off (uncapped - judders in VR even at a high fps). Default 1.\n"
"game_fps_divider = 1\n"
"# fov_dlss: foveated DLSS - DLSS only reconstructs the centre of each eye (big GPU saving). Default on.\n"
"fov_dlss = 1\n"
"# crash_guard_emitter: skip an empty effect resource slot instead of crashing (game bug seen in VR). Default on.\n"
"crash_guard_emitter = true\n"
"# foveated DLSS details: the centre fraction of each eye (0.1 .. 1.0), the outer area's antialiasing and the DLSS\n"
"# preset. periphTAA = cheap temporal smoothing of the outer area (keep it on: off, the outer area has no AA at all),\n"
"# periphDlss = a second DLSS pass there (best, costs about what the crop saves), taa_jitter compensates the DLSS\n"
"# sub-pixel jitter in that TAA (keep it on), taa_blend = weight of the new frame (0.02 .. 0.5).\n"
"# fov_dlss_width = 0.6\n"
"# fov_dlss_height = 0.6\n"
"# fov_dlss_periphery_taa = 1\n"
"# fov_dlss_taa_jitter = 1\n"
"# fov_dlss_taa_blend = 0.10\n"
"# fov_dlss_periphery = 0\n"
"# fov_dlss_centre_preset = game   (game | M: DLSS model preset for the centre. game = the DLL's own default, best on\n"
"#   310.x; M also works. J / K reconstruct the cropped centre badly on 310.7 (AA breaks up, ground / foliage look wrong).)\n"
"# stereo_replay_left_depth: 1 = keep a copy of the LEFT eye's depth and put it into every depth buffer the replayed\n"
"# (left-eye) post range reads, restored afterwards. Depth-driven effects inside the range - soft / volumetric\n"
"# particles, fire glow in fog, volumetric composite, SSAO / SSR composite, refraction / heat haze - are otherwise\n"
"# built against the RIGHT eye's depth (the views share / ping-pong the depth textures) while compositing the left\n"
"# colour: the effect layer then appears at a different size / offset in the left eye and parts of it are missing.\n"
"# Log: 'depth: left ... | range depth reads N -> M substituted'. 0 = off (default).\n"
"stereo_replay_left_depth = 0\n"
"# stereo_replay_view_consts: 1 = keep per-view copies of the small buffers the two views fill (constant / parameter\n"
"# blocks, tracked through CopyBufferRegion / CopyResource) and hand the LEFT view's values to the replayed range.\n"
"# Without it the replayed effect passes run with the RIGHT eye's projection / viewport / camera constants while\n"
"# compositing the left colour (an effect that maps view -> screen space twice comes out at the wrong size / offset).\n"
"# Learned over frames; only buffers whose resource state is known are touched. Log: 'view consts: ...'.\n"
"# 0 = off (default). Both keys are diagnostic experiments - see FINDINGS.md 2026-11-25.\n"
"stereo_replay_view_consts = 0\n"
"# stereo_replay_engine: classic = the left-eye replay of releases 1.0-1.0.3 (default) | v2 = Indath's reworked replay\n"
"# (exact-only left inputs, snapshots only of what the replay writes, VRAM recovery, the stereo_replay_left_depth /\n"
"# view_consts / snapshot_* experiments below). Read at game start (restart to switch). The v2-only keys below are\n"
"# ignored by classic.\n"
"stereo_replay_engine = classic\n"
"# stereo_replay_snapshot: 2 = snapshot/restore resources the replay writes (default). 1 = all range resources,\n"
"# 0 = no snapshots. 0 is diagnostic only: the white may disappear, but the left replay also loses its valid start\n"
"# state and can go blank after a menu / cutscene until the frame graph rebuilds.\n"
"stereo_replay_snapshot = 2\n"
"# stereo_replay_snapshot_epoch: 1 = snapshot clones belong to the current frame graph. A clone from the character\n"
"# screen / preview / cutscene graph is retired instead of being restored into a new graph (experimental, default 0).\n"
"stereo_replay_snapshot_epoch = 0\n"
"# stereo_replay_snapshot_rbw: 1 = snapshot only resources the replay reads before it first writes them (experimental,\n"
"# default 0). Bloom mips / targets that are fully written before use do not need a pre-range snapshot.\n"
"stereo_replay_snapshot_rbw = 0\n"
"# stereo_replay_eye_probe: 1 = log a tiny left/right eye sample every 30 frames (mean, variance, black/white\n"
"# fraction, left-right difference). Diagnostic only; used to tune the auto-recovery thresholds. Default 0.\n"
"stereo_replay_eye_probe = 0\n"
"# stereo_replay_snapshot_auto: 1 = Fast + auto-recover. Starts with snapshots 0 for speed; when the eye-health\n"
"# probe detects a black, white or flat left eye, clears the replay state and temporarily uses snapshots 2, then\n"
"# returns to 0 after healthy samples. Experimental heuristic; default 0.\n"
"stereo_replay_snapshot_auto = 0\n"
"# dred = 1: D3D12 device-removed diagnostics (breadcrumbs, page faults) for debugging GPU crashes. Off by default.\n"
"dred = 0\n"
"# crash_guard: 1 = exception-based backstop for the same null-binding crash that crash_guard_emitter already hooks\n"
"# (catches the access violation at exe+1C46C2F and returns from the fill). Only needed if the emitter hook's signature\n"
"# stops matching after a game patch. Default 0.\n"
"crash_guard = 0\n"
"# per_eye_dlss_fallback: 1 = if the right eye's DLSS (Streamline viewport 1) keeps failing, switch per-eye DLSS off for a\n"
"# while (20 s, then 60 / 120 / 300 / 600 s backoff) so the game's own DLSS instance takes over - the frame rate recovers,\n"
"# the right eye may ghost. 0 = keep demanding per-eye DLSS (which costs the frame rate when it fails).\n"
"per_eye_dlss_fallback = 1\n"
;

void WriteDefaultConfig(const wchar_t* path) {
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return;
    FILE* f = _wfopen(path, L"w");
    if (!f) return;
    fputs(kDefaultConfig, f);
    fclose(f);
}

} // namespace davg
