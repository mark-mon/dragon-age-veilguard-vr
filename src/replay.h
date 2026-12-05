// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE

#pragma once
#include <d3d12.h>
namespace davg {
typedef void(STDMETHODCALLTYPE* PFN_ECL)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
// Command-list tracking + post-stage replay for native stereo (see replay.cpp).
bool ReplayInstall(ID3D12Device* dummyDevice);
// ExecuteCommandLists hook: executes the batch (and the replay, if any) itself through realEcl.
bool ReplayOnExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists, PFN_ECL realEcl);
void ReplayOnPresent(ID3D12Resource* const* backBuffers, int count);
void ReplaySetStereoFrame(bool on);   // fbview: the frame being built renders two views
bool ReplayDidStereo();
void ReplayNoteVramPressure();   // Streamline returned eWarnOutOfVRAM (39): retire unused snapshot clones
void ReplayForceRecover();       // clear all replay/DLSS caches after a white/stale left eye
void ReplaySetMode(int mode);         // 0 off, 1 stereo replay
void ReplayTraceArm(int frames);
void ReplayHudTraceArm();
void ReplaySetHudLayer(int on);
void ReplaySetSwapEyes(bool on);   // config swap_eyes (diagnostic)
void ReplayHudProbe();
// Present hook: the queue the swapchain presents on; only its batches are tracked / replayed.
void ReplaySetMainQueue(ID3D12CommandQueue* q);
// menu status (approximate, read from another thread)
uint64_t ReplayFrameCount();
bool ReplayLastFrameStereo();
bool ReplayHudActive();   // hudprobe.trigger: read back the output-size RGBA8 targets before the composite (rt8_cN_*.bmp)
// slhook: a DLSS evaluate for `eye` (0 left, 1 right) writing `output` was recorded into `cmdList` (ID3D12GraphicsCommandList*).
void ReplayNoteDlss(void* cmdList, int eye, void* output);
void ReplayNoteDlssFailed(void* cmdList, int eye);   // the evaluate returned an error: never replay this output
void ReplayNoteDlssDepth(void* cmdList, void* depth);
void ReplayNoteDlssCam(void* cmdList, const float posFwd[6]);   // left view's camera position of the frame this evaluate belongs to
// slhook: the DLSS output tagged on `cmdList` (the evaluate recorded into the same list writes it).
void ReplayNoteDlssOutput(void* cmdList, void* output);   // 1: UI on its own quad layer (stereo), 0: UI drawn into both eyes
void ReplaySetDebug(int debug, int startShift);
void ReplaySetSnapshot(int on);
void ReplaySetSnapshotEpoch(int on);   // optional: snapshot clones are scoped to the current frame graph
void ReplaySetSnapshotRbw(int on);     // optional: snapshot only resources read before they are written in the range
void ReplaySetEyeProbe(int on);        // log left/right eye health at a low rate
void ReplaySetSnapshotAuto(int on);    // Fast + auto-recover: start at 0, use 2 after a detected eye failure
void ReplayInputsDump();
void ReplayDlssDump();
void ReplayDlssDumpLite();
void ReplaySetVrs(bool on);
void ReplaySetPairStamp(bool on);   // no Streamline: pair frames with poses by the build serial at the upscaler list Reset
void ReplaySetLeftInputs(int on);
void ReplaySetSceneHistory(int on);   // per-view copies of the scene's temporal history (stereo_scene_history, default 1)
// stereo_replay_left_depth (default 0): keep a copy of the left view's depth and put it into every depth resource the
// replayed range reads (restored afterwards). Fixes depth-driven effects inside the range (soft/volumetric particles,
// fog / volumetric composite, SSAO / SSR composites, refraction) that are otherwise built from the right eye's depth.
void ReplaySetLeftDepth(int on);
// stereo_replay_view_consts (default 0): per-view copies of the small buffers the two views fill (constant / parameter
// blocks; CopyBufferRegion + CopyResource are tracked). The left replay re-executes the effect passes with the right
// eye's projection / scale / camera values otherwise - an effect that converts view->screen space comes out at a
// different size / offset in the left eye. Learned over frames, applied only to buffers whose state is known.
void ReplaySetViewConsts(int on);
void ReplaySetHistory(int on);        // per-eye copies of temporal post history textures (stereo_replay_history, default 1)      // diagnostic: log full-size texture transitions per batch
// Two engines implement this API (2026-12-05): replay_classic.cpp (upstream 1.0.3, default) and replay_v2.cpp
// (Indath's rework: exact-only left inputs, written-only snapshots, VRAM recovery, left depth / view constants options).
// config stereo_replay_engine = classic | v2, read once at start-up (the hooks are installed once). replay.cpp forwards.
const char* ReplayEngineName();
}
