// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
namespace davg {
void LimiterApplyConfig();   // game_fps_divider
void LimiterOnPresent();     // render thread, in the Present hook before the real Present
}
