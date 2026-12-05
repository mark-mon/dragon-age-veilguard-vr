// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
#include <windows.h>

namespace davg {
enum class ProxyKind { Unknown, Dinput8, Version };
void ProxyDetect(HMODULE self);
ProxyKind ProxyGetKind();
const wchar_t* ProxySelfName();
FARPROC ProxyReal(const char* name);
}
