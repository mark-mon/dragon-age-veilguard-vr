// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
#include "xr_host.h"
namespace davg {
// Stereo Rebuild: the frame whose drawn camera is `cam` (Streamline position + forward): both eyes' pose / submitted
// frustum, which eye the game drew, and both eyes' world cameras (rows right, up, back, position). false = no match.
struct FbRebuildFrame { XrHostEye eyes[2]; int drawn; float xf[2][12]; };
bool FbViewRebuildFrameForCam(const float cam[6], FbRebuildFrame& out);
}  // namespace davg
