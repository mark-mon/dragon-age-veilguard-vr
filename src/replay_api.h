// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

// The replay API, without namespace: included by replay.h (davg::) and by replay.cpp into each engine namespace.
// Comments for each function are in replay.h.
bool ReplayInstall(ID3D12Device* dummyDevice);
bool ReplayOnExecute(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists, PFN_ECL realEcl);
void ReplayOnPresent(ID3D12Resource* const* backBuffers, int count);
void ReplaySetStereoFrame(bool on);
bool ReplayDidStereo();
void ReplayNoteVramPressure();
void ReplayForceRecover();
void ReplaySetMode(int mode);
void ReplayTraceArm(int frames);
void ReplayHudTraceArm();
void ReplaySetHudLayer(int on);
void ReplaySetSwapEyes(bool on);
void ReplayHudProbe();
void ReplaySetMainQueue(ID3D12CommandQueue* q);
uint64_t ReplayFrameCount();
bool ReplayLastFrameStereo();
bool ReplayHudActive();
void ReplayNoteDlss(void* cmdList, int eye, void* output);
void ReplayNoteDlssFailed(void* cmdList, int eye);
void ReplayNoteDlssDepth(void* cmdList, void* depth);
void ReplayNoteDlssCam(void* cmdList, const float posFwd[6]);
void ReplayNoteDlssOutput(void* cmdList, void* output);
void ReplaySetDebug(int debug, int startShift);
void ReplaySetSnapshot(int on);
void ReplaySetSnapshotEpoch(int on);
void ReplaySetSnapshotRbw(int on);
void ReplaySetEyeProbe(int on);
void ReplaySetSnapshotAuto(int on);
void ReplayInputsDump();
void ReplayDlssDump();
void ReplayDlssDumpLite();
void ReplaySetVrs(bool on);
void ReplaySetPairStamp(bool on);
void ReplaySetLeftInputs(int on);
void ReplaySetSceneHistory(int on);
void ReplaySetLeftDepth(int on);
void ReplaySetViewConsts(int on);
void ReplaySetHistory(int on);
