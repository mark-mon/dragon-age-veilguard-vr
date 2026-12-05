// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR) - GPL-3.0, see LICENSE

#pragma once
namespace davg { bool InstallDx12Hooks();
bool Dx12HookCreateDevice();
bool Dx12WaitGameDevice(unsigned long ms); }
