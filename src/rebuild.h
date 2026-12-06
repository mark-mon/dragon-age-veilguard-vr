// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
// Stereo Rebuild (vr_mode = rebuild): the game draws ONE view per frame (the left eye, full post-processing, one DLSS
// pass), and the right eye is rebuilt from that frame's picture and depth (forward splat of the drawn eye's depth into
// the right eye, then a resolve that looks each right-eye pixel up in the drawn eye; holes the drawn eye cannot see are
// filled from the farthest surface around them). See rebuild.cpp.
#include <d3d12.h>
#include <cstdint>

namespace davg {
struct XrHostEye;
namespace rebuild {

void ApplyConfig();   // rebuild_* keys (config.txt reload)

// slhook, inside the game's DLSS evaluate (before it runs), on the game's command list `cl`: copy the frame's depth
// (Streamline depth tag: `depth` in `state`, extent l t w h or all 0 = whole texture) into our ring.
void CaptureDepth(ID3D12GraphicsCommandList* cl, ID3D12Resource* depth, uint32_t state, const uint32_t extent[4], float nearZ, float farZ);

// replay (ExecuteCommandLists): these lists are being submitted - the newest capture among them is the one the next
// rebuild uses (the queue runs lists in submission order).
void OnSubmit(ID3D12CommandList* const* lists, unsigned n);

// True when a capture was submitted recently (the rebuild can run).
bool HaveDepth();

// Records the rebuild on `l` (our own list): `drawn` = the drawn eye's final image (output size, in
// NON_PIXEL_SHADER_RESOURCE | PIXEL_SHADER_RESOURCE), `out` = the other eye (same size, UAV-capable, in COMMON before and
// after). eyes: [0] drawn eye pose / FOV, [1] the other eye's (recentred frame, metres); worldScale: game metres per
// real metre. Returns false (nothing recorded) when it cannot run.
bool Record(ID3D12GraphicsCommandList* l, ID3D12Resource* drawn, ID3D12Resource* out, const XrHostEye eyes[2], float worldScale);

void Report();   // 10 s log line
}  // namespace rebuild
}  // namespace davg
