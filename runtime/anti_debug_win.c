/* ═══════════════════════════════════════════════════════════════
 * anti_debug_win.c — Windows Anti-Debugging Runtime
 * ═══════════════════════════════════════════════════════════════
 * Purpose: Runtime anti-debugging checks for Windows PE binaries
 * Technique: IsDebuggerPresent, NtQueryInformationProcess,
 *            PEB BeingDebugged flag, OutputDebugString timing
 * ═══════════════════════════════════════════════════════════════ */

#ifdef _WIN32

#include <windows.h>
#include <winternl.h>
#include <stdio.h>

/* ── IsDebuggerPresent Check ────────────────────────────────── */
int obf_check_is_debugger_present(void) {
    return IsDebuggerPresent() ? 1 : 0;
}

/* ── PEB BeingDebugged Flag (manual access) ─────────────────── */
int obf_check_peb_being_debugged(void) {
#ifdef _M_X64
    /* TEB → PEB → BeingDebugged (offset 0x2) */
    unsigned char *peb = (unsigned char *)__readgsqword(0x60);
    return peb[0x2] != 0 ? 1 : 0;
#elif defined(_M_IX86)
    unsigned char *peb = (unsigned char *)__readfsdword(0x30);
    return peb[0x2] != 0 ? 1 : 0;
#else
    return 0;
#endif
}

/* ── NtQueryInformationProcess: ProcessDebugPort ────────────── */
typedef NTSTATUS (NTAPI *pNtQueryInformationProcess)(
    HANDLE, ULONG, PVOID, ULONG, PULONG);

int obf_check_debug_port(void) {
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    if (!ntdll) return 0;

    pNtQueryInformationProcess NtQIP =
        (pNtQueryInformationProcess)GetProcAddress(
            ntdll, "NtQueryInformationProcess");
    if (!NtQIP) return 0;

    DWORD_PTR debugPort = 0;
    NTSTATUS status = NtQIP(
        GetCurrentProcess(),
        7, /* ProcessDebugPort */
        &debugPort,
        sizeof(debugPort),
        NULL);

    if (status == 0 && debugPort != 0) {
        return 1; /* Debugger attached */
    }
    return 0;
}

/* ── NtQueryInformationProcess: ProcessDebugFlags ───────────── */
int obf_check_debug_flags(void) {
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    if (!ntdll) return 0;

    pNtQueryInformationProcess NtQIP =
        (pNtQueryInformationProcess)GetProcAddress(
            ntdll, "NtQueryInformationProcess");
    if (!NtQIP) return 0;

    DWORD debugFlags = 0;
    NTSTATUS status = NtQIP(
        GetCurrentProcess(),
        31, /* ProcessDebugFlags */
        &debugFlags,
        sizeof(debugFlags),
        NULL);

    if (status == 0 && debugFlags == 0) {
        return 1; /* NoDebugInherit flag is 0 when debugged */
    }
    return 0;
}

/* ── Timing Check (QueryPerformanceCounter) ─────────────────── */
int obf_check_timing(void) {
    LARGE_INTEGER freq, start, end;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);

    /* Do some trivial work */
    volatile int dummy = 0;
    for (int i = 0; i < 100; i++) dummy += i;

    QueryPerformanceCounter(&end);

    /* Calculate elapsed microseconds */
    double elapsed_us = (double)(end.QuadPart - start.QuadPart) *
                         1000000.0 / (double)freq.QuadPart;

    /* If > 10ms for trivial loop, likely single-stepping */
    return (elapsed_us > 10000.0) ? 1 : 0;
}

/* ── OutputDebugString Check ────────────────────────────────── */
int obf_check_output_debug_string(void) {
    SetLastError(0);
    OutputDebugStringA("obf_check");
    return (GetLastError() != 0) ? 0 : 1;
    /* If debugger is present, GetLastError stays 0 */
}

/* ── Combined Check ─────────────────────────────────────────── */
void obf_anti_debug_init(void) {
    if (obf_check_is_debugger_present() ||
        obf_check_peb_being_debugged() ||
        obf_check_debug_port() ||
        obf_check_debug_flags()) {
        ExitProcess(1);
    }
}

/* Register as CRT initializer (MSVC) */
#pragma section(".CRT$XCU", read)
__declspec(allocate(".CRT$XCU"))
static void (*_obf_anti_debug_init)(void) = obf_anti_debug_init;

#endif /* _WIN32 */
