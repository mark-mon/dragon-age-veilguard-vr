// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE

#pragma once
namespace davg {
void CrashInstall();
void CrashInstallExitHooks();

// Diagnostics (2026-11-25, crash exe+1C46C2F): a fatal exception report now also says what the mod was doing on the
// faulting thread. CrashNoteThread names a thread once ("buildViews", "ECL", "present", ...); CrashNote keeps the last
// few actions of the current thread in a thread-local ring (two stores, no locks) and they are printed with the stack.
// That answers the usual question - did the game die on a thread our hooks run on, and had the mod just touched
// anything - without another round of log guessing.
void CrashNoteThread(const char* role);
void CrashNote(const char* what, unsigned long long aux = 0);
// Resolves the engine's descriptor filler by signature (crash_guard). Call once off the loader thread, after config load.
void CrashResolveGuard();
}
