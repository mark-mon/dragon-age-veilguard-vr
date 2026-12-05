// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 mark-mon (Dragon Age: The Veilguard VR); includes changes Copyright (C) 2026 Indath - GPL-3.0, see LICENSE

// Logs fatal-looking exceptions (access violation, illegal instruction, ...) with module+RVA and a short
// unwound stack, plus what the mod was doing on the faulting thread. One specific engine fault (a null binding object
// reaching the descriptor filler, 2026-11) is recovered from instead of being passed on - see the crash guard below;
// everything else is only reported, so the game's own handlers still run.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include "crash.h"
#include "globals.h"
#include "log.h"
#include "resolver.h"
#include "../third_party/minhook/include/MinHook.h"

namespace davg {

static std::atomic<int> g_count{0};

// ---------------------------------------------------------------- per-thread breadcrumbs
// One thread-local ring per thread: a tag (static string) + a value + a timestamp. Written from our hooks on the
// game's render / job threads, read only by the fatal-exception handler on the faulting thread, so no locks.
struct Crumb { const char* what; unsigned long long aux; DWORD tick; };
static thread_local Crumb t_crumbs[8];
static thread_local int t_crumbNext = 0;
static thread_local const char* t_threadRole = nullptr;

void CrashNoteThread(const char* role) {
    if (!t_threadRole) t_threadRole = role;   // first role wins (a thread usually does one thing)
}
void CrashNote(const char* what, unsigned long long aux) {
    int i = t_crumbNext++ & 7;
    t_crumbs[i].what = what; t_crumbs[i].aux = aux; t_crumbs[i].tick = GetTickCount();
}

// ---------------------------------------------------------------- null-binding crash guard (2026-11-25)
// The engine's descriptor filler (exe+1C46C20) is called once per bound material slot with the slot's object. A slot that
// holds 0 instead of the "default object" sentinel reached it three times in the 2026-11 logs (crashes at
// exe+1C46C2F = "mov rax,[rdx]" with rdx=0, identical stacks, in a render job right after buildViews). The filler cannot
// do anything with a null object, and the engine's own "slot is default" branch skips the call, so the least invasive
// recovery is to return from that call unchanged: the descriptor block keeps its previous content and the frame goes on.
// Only that exact instruction, only a null object and only a *read* are intercepted - everything else is left alone
// (and the fatal-exception logging above still reports it first). crash_guard = 0 disables it.
static void* g_pBindFill = nullptr;          // exe+1C46C20 (signature "BindFill" in resolver.cpp)
static std::atomic<bool> g_guardOn{false};
static std::atomic<int> s_guardHits{0};
static bool Readable(const void* p, size_t n);                 // defined below
static void Where(DWORD64 addr, char* out, size_t n);          // defined below

void CrashResolveGuard() {
    if (!G().cfg.GetBool("crash_guard", false)) { LOGI("crash guard: off (config)"); return; }
    void* p = ResolveSig("BindFill",
        "48 89 5C 24 08 48 89 74 24 18 57 48 83 EC 20 48 8B 02 48 8B F1 48 8B CA 49 8B D8 48 8B FA FF 50 10 83 C0 F9 83 F8 2A",
        0, 0, 0);
    if (!p) { LOGW("crash guard: descriptor filler not found - the null-binding crash is not guarded"); return; }
    const uint8_t* b = (const uint8_t*)p;
    if (b[0xF] != 0x48 || b[0x10] != 0x8B || b[0x11] != 0x02) {   // must be "mov rax,[rdx]" at +0xF
        LOGW("crash guard: unexpected code at exe+%llX+0xF - not armed", (unsigned long long)((char*)p - (char*)GetModuleHandleW(nullptr)));
        return;
    }
    g_pBindFill = p;
    g_guardOn = true;
    LOGI("crash guard: on (null-binding fill at exe+%llX skips instead of crashing)",
         (unsigned long long)((char*)p - (char*)GetModuleHandleW(nullptr)));
}

// Called from the fatal-exception handler. Returns true when the context was fixed up and execution may continue.
static bool TryNullBindingGuard(EXCEPTION_POINTERS* ep) {
    if (!g_guardOn.load() || !g_pBindFill) return false;
    CONTEXT* c = ep->ContextRecord;
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return false;
    if (ep->ExceptionRecord->NumberParameters < 1 || ep->ExceptionRecord->ExceptionInformation[0] != 0) return false;   // read
    if (c->Rdx != 0 || c->Rip != (DWORD64)g_pBindFill + 0xF) return false;
    // Undo the callee's frame exactly as a "ret" would: [rsp+0x20] = saved rdi, [rsp+0x28] = return address
    // (mov [rsp+8]/[rsp+0x18] were stores into the caller's shadow space; rbx/rsi are not written before the fault).
    if (!Readable((const void*)c->Rsp, 0x38)) return false;
    DWORD64 ret = *(const DWORD64*)(c->Rsp + 0x28);
    DWORD64 rdi = *(const DWORD64*)(c->Rsp + 0x20);
    if (!Readable((const void*)ret, 4)) return false;
    char w[200]; Where(ret, w, sizeof(w));
    int n = s_guardHits.fetch_add(1);
    if (n < 20 || (n % 500) == 0)
        LOGCRASH("crash guard: null binding object in the engine's descriptor fill (in 0x%llX, caller %s, hit %d) - "
                 "skipped the fill, the game continues", (unsigned long long)c->R8, w, n + 1);
    c->Rdi = rdi;
    c->Rsp += 0x30;
    c->Rip = ret;
    return true;
}

static bool Readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION m{};
    if (!p || !VirtualQuery(p, &m, sizeof(m))) return false;
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    return (const char*)p + n <= (const char*)m.BaseAddress + m.RegionSize;
}

// What the mod was doing on the faulting thread. Printed before the stack so a report shows whether the game died on a
// thread our hooks run on (buildViews / ECL / present) and which of our paths ran last there.
static void LogThreadContext() {
    if (t_threadRole) LOGCRASH("    thread %lu role: %s", GetCurrentThreadId(), t_threadRole);
    else LOGCRASH("    thread %lu role: none of ours", GetCurrentThreadId());
    LOGCRASH("    mod breadcrumbs on this thread (newest first):");
    int start = (t_crumbNext - 1) & 7;
    for (int k = 0; k < 8; k++) {
        const Crumb& c = t_crumbs[(start - k) & 7];
        if (!c.what) continue;
        LOGCRASH("      %s aux %llu (%lu ms ago)", c.what, c.aux, GetTickCount() - c.tick);
    }
}

static void Where(DWORD64 addr, char* out, size_t n) {
    HMODULE m = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &m) && m) {
        char path[MAX_PATH]; GetModuleFileNameA(m, path, MAX_PATH);
        const char* b = strrchr(path, '\\'); b = b ? b + 1 : path;
        snprintf(out, n, "%s+%llX", b, (unsigned long long)(addr - (DWORD64)m));
    } else snprintf(out, n, "%016llX", (unsigned long long)addr);
}

static bool Fatal(DWORD c) {
    switch (c) {
    case EXCEPTION_ACCESS_VIOLATION: case EXCEPTION_ILLEGAL_INSTRUCTION: case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_STACK_OVERFLOW: case EXCEPTION_INT_DIVIDE_BY_ZERO: case EXCEPTION_IN_PAGE_ERROR:
    case 0xC0000409 /* STATUS_STACK_BUFFER_OVERRUN / fail fast */: case 0xC0000374 /* heap corruption */:
        return true;
    }
    return false;
}

static LONG CALLBACK Handler(EXCEPTION_POINTERS* ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (!Fatal(code)) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT atFault = *ep->ContextRecord;   // the guard below rewrites the live context; report the original one
    // The guard must apply no matter how often it fires, so it runs before the report cap (which only limits logging).
    bool guarded = TryNullBindingGuard(ep);
    int n = g_count.fetch_add(1);
    if (n >= 20) return guarded ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
    char w[200]; Where((DWORD64)ep->ExceptionRecord->ExceptionAddress, w, sizeof(w));
    ULONG_PTR a0 = ep->ExceptionRecord->NumberParameters > 0 ? ep->ExceptionRecord->ExceptionInformation[0] : 0;
    ULONG_PTR a1 = ep->ExceptionRecord->NumberParameters > 1 ? ep->ExceptionRecord->ExceptionInformation[1] : 0;
    LOGCRASH("exception %08lX at %s (thread %lu) info %llX %llX  rax=%llX rcx=%llX rdx=%llX r8=%llX rsp=%llX",
         code, w, GetCurrentThreadId(), (unsigned long long)a0, (unsigned long long)a1,
         atFault.Rax, atFault.Rcx, atFault.Rdx, atFault.R8, atFault.Rsp);
    // The faulting instruction (2026-11-25): distinguishes "read through a null pointer" from "write to a stale one"
    // without a dump - the size is the first field of the memory operand.
    {
        const uint8_t* ip = (const uint8_t*)ep->ExceptionRecord->ExceptionAddress;
        if (Readable(ip, 16))
            LOGCRASH("    faulting code %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                     ip[0], ip[1], ip[2], ip[3], ip[4], ip[5], ip[6], ip[7], ip[8], ip[9], ip[10], ip[11], ip[12], ip[13], ip[14], ip[15]);
    }
    LogThreadContext();
    if (code == EXCEPTION_STACK_OVERFLOW) { LogFlush(); return EXCEPTION_CONTINUE_SEARCH; }
    CONTEXT c = atFault;
    for (int i = 0; i < 16 && c.Rip; i++) {
        DWORD64 base = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (!f) { c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; }   // leaf
        else { void* hd; DWORD64 ef; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &hd, &ef, nullptr); }
        if (!c.Rip) break;
        Where(c.Rip, w, sizeof(w));
        LOGCRASH("    #%d %s", i, w);
    }
    LogFlush();
    return guarded ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}

// Exit tracing (2026-11-04: "every other launch" the game vanished before VR with no exception and no Windows crash
// record = an orderly exit): log who calls ExitProcess / TerminateProcess(self) / RtlExitUserProcess, with the stack.
typedef VOID(WINAPI* PFN_Exit)(UINT);
typedef BOOL(WINAPI* PFN_Term)(HANDLE, UINT);
typedef VOID(NTAPI* PFN_RtlExit)(NTSTATUS);
static PFN_Exit o_Exit; static PFN_Term o_Term; static PFN_RtlExit o_RtlExit;
static std::atomic<int> g_exitLogged{0};
static void LogExitStack(const char* what, unsigned code) {
    if (g_exitLogged.fetch_add(1) >= 3) return;
    LOGW("process exit: %s(%u = 0x%X) on thread %lu, caller stack:", what, code, code, GetCurrentThreadId());
    void* fr[24]; USHORT n = CaptureStackBackTrace(1, 24, fr, nullptr);
    char w[200];
    for (USHORT i = 0; i < n; i++) { Where((DWORD64)fr[i], w, sizeof(w)); LOGW("    #%u %s", i, w); }
    LogFlush();
}
static VOID WINAPI Hk_Exit(UINT c) { LogExitStack("ExitProcess", c); o_Exit(c); }
static BOOL WINAPI Hk_Term(HANDLE h, UINT c) {
    if (h == GetCurrentProcess() || GetProcessId(h) == GetCurrentProcessId()) LogExitStack("TerminateProcess", c);
    return o_Term(h, c);
}
static VOID NTAPI Hk_RtlExit(NTSTATUS c) { LogExitStack("RtlExitUserProcess", (unsigned)c); o_RtlExit(c); }
void CrashInstallExitHooks() {
    HMODULE k = GetModuleHandleW(L"kernel32.dll"), kb = GetModuleHandleW(L"kernelbase.dll"), nt = GetModuleHandleW(L"ntdll.dll");
    struct H { void* t; void* d; void** o; const char* n; } hs[] = {
        {k ? (void*)GetProcAddress(k, "ExitProcess") : nullptr, (void*)Hk_Exit, (void**)&o_Exit, "ExitProcess"},
        {kb ? (void*)GetProcAddress(kb, "TerminateProcess") : nullptr, (void*)Hk_Term, (void**)&o_Term, "TerminateProcess"},
        {nt ? (void*)GetProcAddress(nt, "RtlExitUserProcess") : nullptr, (void*)Hk_RtlExit, (void**)&o_RtlExit, "RtlExitUserProcess"},
    };
    for (auto& h : hs) {
        if (!h.t) continue;
        MH_STATUS st = MH_CreateHook(h.t, h.d, h.o);
        if (st == MH_OK) st = MH_EnableHook(h.t);
        LOGI("exit trace: %s %s", h.n, st == MH_OK ? "hooked" : "not hooked");
    }
}

void CrashInstall() {
    AddVectoredExceptionHandler(1, Handler);
    LOGI("crash logger installed");
}

} // namespace davg
