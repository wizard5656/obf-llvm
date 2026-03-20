/* ═══════════════════════════════════════════════════════════════
 * anti_debug_linux.c — Linux Anti-Debugging Runtime
 * ═══════════════════════════════════════════════════════════════
 * Purpose: Runtime anti-debugging checks for Linux ELF binaries
 * Technique: ptrace self-attach, /proc/self/status parsing,
 *            SIGTRAP handler detection
 * ═══════════════════════════════════════════════════════════════ */

#ifdef __linux__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <signal.h>

/* ── ptrace TRACEME Check ───────────────────────────────────── */
int obf_check_ptrace(void) {
    if (ptrace(PTRACE_TRACEME, 0, NULL, NULL) == -1) {
        return 1; /* Debugger attached */
    }
    /* Detach so it can work again */
    ptrace(PTRACE_DETACH, 0, NULL, NULL);
    return 0;
}

/* ── /proc/self/status TracerPid Check ──────────────────────── */
int obf_check_tracer_pid(void) {
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) return 0;

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "TracerPid:", 10) == 0) {
            int pid = atoi(line + 10);
            fclose(f);
            return (pid != 0) ? 1 : 0;
        }
    }

    fclose(f);
    return 0;
}

/* ── /proc/self/exe Readlink Check (detect GDB) ─────────────── */
int obf_check_proc_exe(void) {
    char path[256];
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len <= 0) return 0;
    path[len] = '\0';

    /* Check for known debugger names */
    if (strstr(path, "gdb") || strstr(path, "lldb") ||
        strstr(path, "strace") || strstr(path, "ltrace")) {
        return 1;
    }
    return 0;
}

/* ── SIGTRAP Handler Check ──────────────────────────────────── */
static volatile int sigtrap_received = 0;

static void sigtrap_handler(int sig) {
    (void)sig;
    sigtrap_received = 1;
}

int obf_check_sigtrap(void) {
    sigtrap_received = 0;
    signal(SIGTRAP, sigtrap_handler);
    raise(SIGTRAP);

    /* If debugger is attached, SIGTRAP is caught by debugger,
       not our handler */
    if (!sigtrap_received) {
        return 1; /* Debugger intercepted the signal */
    }

    signal(SIGTRAP, SIG_DFL);
    return 0;
}

/* ── Combined Check ─────────────────────────────────────────── */
void obf_anti_debug_init(void) {
    if (obf_check_tracer_pid() ||
        obf_check_sigtrap()) {
        /* Debugger detected — exit silently */
        _exit(1);
    }
}

/* Register as constructor */
__attribute__((constructor))
static void _obf_anti_debug_ctor(void) {
    obf_anti_debug_init();
}

#endif /* __linux__ */
