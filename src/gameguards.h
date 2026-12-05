// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
// Guards against crashes inside the game's own code (found by signature, toggled by config / Debug menu).
namespace davg {
void GameGuardsInstall();      // after MinHook init, once the exe is unpacked
void GameGuardsApplyConfig();  // crash_guard_emitter (default on)
void GameGuardsReport();       // 10 s stats
}
