// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

// Replay engine switch: forwards the replay API (replay_api.h) to replay_classic.cpp or replay_v2.cpp.
// stereo_replay_engine = classic (default) | v2 - chosen on first use and fixed for the session (each engine installs its
// own command-list hooks in ReplayInstall, so switching needs a game restart).
#include <windows.h>
#include <cstring>
#include <string>
#include "replay.h"
#include "globals.h"
#include "log.h"

namespace davg {
namespace replay_classic {
#include "replay_api.h"
}
namespace replay_v2 {
#include "replay_api.h"
}

static int Engine() {
    static const int e = [] {
        std::string v = G().cfg.GetStr("stereo_replay_engine", "classic");
        int r = (v == "v2" || v == "2") ? 2 : 1;
        if (r == 2 && G().cfg.GetStr("vr_mode", "stereo") == "rebuild") {   // Stereo Rebuild lives in the classic engine
            LOGW("replay: vr_mode = rebuild uses the classic engine (stereo_replay_engine = v2 ignored this session)");
            r = 1;
        }
        LOGI("replay: engine %s (stereo_replay_engine; restart the game to switch)", r == 2 ? "v2 (Indath rework)" : "classic");
        return r;
    }();
    return e;
}
const char* ReplayEngineName() { return Engine() == 2 ? "v2" : "classic"; }

bool ReplayInstall(ID3D12Device* dummyDevice) { return Engine() == 2 ? replay_v2::ReplayInstall(dummyDevice) : replay_classic::ReplayInstall(dummyDevice); }
bool ReplayOnExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists, PFN_ECL realEcl) { return Engine() == 2 ? replay_v2::ReplayOnExecute(q, n, lists, realEcl) : replay_classic::ReplayOnExecute(q, n, lists, realEcl); }
void ReplayOnPresent(ID3D12Resource* const* backBuffers, int count) { if (Engine() == 2) replay_v2::ReplayOnPresent(backBuffers, count); else replay_classic::ReplayOnPresent(backBuffers, count); }
void ReplaySetStereoFrame(bool on) { if (Engine() == 2) replay_v2::ReplaySetStereoFrame(on); else replay_classic::ReplaySetStereoFrame(on); }
bool ReplayDidStereo() { return Engine() == 2 ? replay_v2::ReplayDidStereo() : replay_classic::ReplayDidStereo(); }
void ReplayNoteVramPressure() { if (Engine() == 2) replay_v2::ReplayNoteVramPressure(); else replay_classic::ReplayNoteVramPressure(); }
void ReplayForceRecover() { if (Engine() == 2) replay_v2::ReplayForceRecover(); else replay_classic::ReplayForceRecover(); }
void ReplaySetMode(int mode) {
    if (Engine() == 2) {
        if (mode == 2) { LOGW("replay: Stereo Rebuild needs the classic engine - restart the game with vr_mode = rebuild (mono until then)"); mode = 0; }
        replay_v2::ReplaySetMode(mode);
    } else replay_classic::ReplaySetMode(mode);
}
void ReplayTraceArm(int frames) { if (Engine() == 2) replay_v2::ReplayTraceArm(frames); else replay_classic::ReplayTraceArm(frames); }
void ReplayHudTraceArm() { if (Engine() == 2) replay_v2::ReplayHudTraceArm(); else replay_classic::ReplayHudTraceArm(); }
void ReplaySetHudLayer(int on) { if (Engine() == 2) replay_v2::ReplaySetHudLayer(on); else replay_classic::ReplaySetHudLayer(on); }
void ReplaySetSwapEyes(bool on) { if (Engine() == 2) replay_v2::ReplaySetSwapEyes(on); else replay_classic::ReplaySetSwapEyes(on); }
void ReplayHudProbe() { if (Engine() == 2) replay_v2::ReplayHudProbe(); else replay_classic::ReplayHudProbe(); }
void ReplaySetMainQueue(ID3D12CommandQueue* q) { if (Engine() == 2) replay_v2::ReplaySetMainQueue(q); else replay_classic::ReplaySetMainQueue(q); }
uint64_t ReplayFrameCount() { return Engine() == 2 ? replay_v2::ReplayFrameCount() : replay_classic::ReplayFrameCount(); }
bool ReplayLastFrameStereo() { return Engine() == 2 ? replay_v2::ReplayLastFrameStereo() : replay_classic::ReplayLastFrameStereo(); }
bool ReplayHudActive() { return Engine() == 2 ? replay_v2::ReplayHudActive() : replay_classic::ReplayHudActive(); }
void ReplayNoteDlss(void* cmdList, int eye, void* output) { if (Engine() == 2) replay_v2::ReplayNoteDlss(cmdList, eye, output); else replay_classic::ReplayNoteDlss(cmdList, eye, output); }
void ReplayNoteDlssFailed(void* cmdList, int eye) { if (Engine() == 2) replay_v2::ReplayNoteDlssFailed(cmdList, eye); else replay_classic::ReplayNoteDlssFailed(cmdList, eye); }
void ReplayNoteDlssDepth(void* cmdList, void* depth) { if (Engine() == 2) replay_v2::ReplayNoteDlssDepth(cmdList, depth); else replay_classic::ReplayNoteDlssDepth(cmdList, depth); }
void ReplayNoteDlssCam(void* cmdList, const float posFwd[6]) { if (Engine() == 2) replay_v2::ReplayNoteDlssCam(cmdList, posFwd); else replay_classic::ReplayNoteDlssCam(cmdList, posFwd); }
void ReplayNoteDlssOutput(void* cmdList, void* output) { if (Engine() == 2) replay_v2::ReplayNoteDlssOutput(cmdList, output); else replay_classic::ReplayNoteDlssOutput(cmdList, output); }
void ReplaySetDebug(int debug, int startShift) { if (Engine() == 2) replay_v2::ReplaySetDebug(debug, startShift); else replay_classic::ReplaySetDebug(debug, startShift); }
void ReplaySetSnapshot(int on) { if (Engine() == 2) replay_v2::ReplaySetSnapshot(on); else replay_classic::ReplaySetSnapshot(on); }
void ReplaySetSnapshotEpoch(int on) { if (Engine() == 2) replay_v2::ReplaySetSnapshotEpoch(on); else replay_classic::ReplaySetSnapshotEpoch(on); }
void ReplaySetSnapshotRbw(int on) { if (Engine() == 2) replay_v2::ReplaySetSnapshotRbw(on); else replay_classic::ReplaySetSnapshotRbw(on); }
void ReplaySetEyeProbe(int on) { if (Engine() == 2) replay_v2::ReplaySetEyeProbe(on); else replay_classic::ReplaySetEyeProbe(on); }
void ReplaySetSnapshotAuto(int on) { if (Engine() == 2) replay_v2::ReplaySetSnapshotAuto(on); else replay_classic::ReplaySetSnapshotAuto(on); }
void ReplayInputsDump() { if (Engine() == 2) replay_v2::ReplayInputsDump(); else replay_classic::ReplayInputsDump(); }
void ReplayDlssDump() { if (Engine() == 2) replay_v2::ReplayDlssDump(); else replay_classic::ReplayDlssDump(); }
void ReplayDlssDumpLite() { if (Engine() == 2) replay_v2::ReplayDlssDumpLite(); else replay_classic::ReplayDlssDumpLite(); }
void ReplaySetVrs(bool on) { if (Engine() == 2) replay_v2::ReplaySetVrs(on); else replay_classic::ReplaySetVrs(on); }
void ReplaySetPairStamp(bool on) { if (Engine() == 2) replay_v2::ReplaySetPairStamp(on); else replay_classic::ReplaySetPairStamp(on); }
void ReplaySetLeftInputs(int on) { if (Engine() == 2) replay_v2::ReplaySetLeftInputs(on); else replay_classic::ReplaySetLeftInputs(on); }
void ReplaySetSceneHistory(int on) { if (Engine() == 2) replay_v2::ReplaySetSceneHistory(on); else replay_classic::ReplaySetSceneHistory(on); }
void ReplaySetLeftDepth(int on) { if (Engine() == 2) replay_v2::ReplaySetLeftDepth(on); else replay_classic::ReplaySetLeftDepth(on); }
void ReplaySetViewConsts(int on) { if (Engine() == 2) replay_v2::ReplaySetViewConsts(on); else replay_classic::ReplaySetViewConsts(on); }
void ReplaySetHistory(int on) { if (Engine() == 2) replay_v2::ReplaySetHistory(on); else replay_classic::ReplaySetHistory(on); }
}  // namespace davg
