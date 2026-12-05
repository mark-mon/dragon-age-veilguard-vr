// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
#include <dxgi.h>
namespace davg {
void WindowSizeApplyConfig();
// Render thread, every Present. vrActive: a VR mode is on and the headset is running.
void WindowSizeOnPresent(IDXGISwapChain* sc, bool vrActive);
}
