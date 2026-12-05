// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
#include <windows.h>
#include <string>
#include "config.h"

namespace davg {
struct Globals {
    HMODULE self = nullptr;
    std::wstring gameDir, outDir, cfgPath;
    Config cfg;
    HANDLE initEvent = nullptr;
};
Globals& G();
}
