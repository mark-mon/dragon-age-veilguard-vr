// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE

#pragma once
namespace davg {
bool FbViewInstall();        // hooks the Frostbite view builder / setupView (head tracking, probe)
void FbViewApplyConfig();    // (re)reads vr_mode, level_camera, world_scale, camera_forward/right/up, pose_latency_frames, debug_fake_head_yaw_deg
void FbViewOnPresent();      // render thread, before Present: hands the frame's render pose to the XR side
void FbViewDumpTrigger();
int FbViewMode();            // 0 flat, 1 head, 2 stereo or rebuild (current, F8 included)
bool FbViewRebuild();        // vr_mode = rebuild is active (one view, the right eye rebuilt - rebuild.cpp)
float FbViewWorldScale();    // game metres per real metre
struct XrHostEye;
bool FbViewStereoPoses(XrHostEye eyes[2]);
unsigned long long FbViewNewestSerial();
bool FbViewStereoPosesForSerial(unsigned long long serial, XrHostEye eyes[2]);
void FbViewNoteStamp(unsigned long long stamp);
bool FbViewStereoPosesForCam(const float leftCamPosFwd[6], XrHostEye eyes[2]);   // exact pairing by the frame's left camera position   // eye poses/FOVs of the frame being presented (stereo)    // viewdump.trigger: dump the next frame's view structures to DAVGVR\vdNN_*.bin
// Experimental game-view HUD anchor: pose (recentred frame) for a panel `distance` metres in front of the rendered
// game view, `height` metres up and `right` metres sideways. Returns false when no paired camera pose is available.
bool FbViewHudPose(float distance, float height, float right, float outPos[3], float outRot[4]);
// Camera-fixed variant: ignores HMD pose and follows only the game camera base (right stick / game movement).
bool FbViewHudPoseBase(float distance, float height, float right, float outPos[3], float outRot[4]);
void FbViewResetHudAnchor();
}
