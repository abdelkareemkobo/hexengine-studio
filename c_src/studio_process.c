#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// Held by one polling worker until the child has actually exited. The guard
// also covers pre-warm, before Core has bound the port or published state.
typedef struct {
    uint64_t pid, process, guard;
} StudioChild;

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static wchar_t *wide_path(const char *path) {
    size_t len = strlen(path);
    if (len == 0 || path[len - 1] == '\\' || strchr(path, '"')) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (n <= 1 || n > 32767) return NULL;
    wchar_t *out = malloc(n * sizeof(*out));
    if (out && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, n)) {
        free(out);
        return NULL;
    }
    return out;
}

int32_t studio_spawn(const char *binary, const char *model, StudioChild *child) {
    HANDLE guard = CreateMutexW(NULL, FALSE, L"Local\\HexEngine.Studio.8080");
    if (!guard) return -1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(guard);
        return 0;
    }
    wchar_t *exe = wide_path(binary);
    wchar_t *path = wide_path(model);
    wchar_t *args = malloc(32768 * sizeof(*args));
    STARTUPINFOW startup = {.cb = sizeof(startup), .dwFlags = STARTF_USESHOWWINDOW, .wShowWindow = SW_HIDE};
    PROCESS_INFORMATION pi = {0};
    // Neither path can contain a quote or end in a separator (both are files).
    const wchar_t *format = L"\"%ls\" serve --host 127.0.0.1 --port 8080 --backend auto --model \"%ls\"";
    BOOL ok = exe && path && args && swprintf(args, 32768, format, exe, path) > 0 &&
        CreateProcessW(exe, args, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &startup, &pi);
    free(args);
    free(path);
    free(exe);
    if (!ok) {
        CloseHandle(guard);
        return -1;
    }
    CloseHandle(pi.hThread);
    *child = (StudioChild){pi.dwProcessId, (uintptr_t)pi.hProcess, (uintptr_t)guard};
    return 1;
}

static void release_child(const StudioChild *child) {
    CloseHandle((HANDLE)child->process);
    CloseHandle((HANDLE)child->guard);
}

bool studio_exited(const StudioChild *child) {
    if (WaitForSingleObject((HANDLE)child->process, 0) != WAIT_OBJECT_0) return false;
    release_child(child);
    return true;
}

static PVOID volatile ctrl_ack = NULL;

// Custom handler routines are not inherited by CreateProcessW children.
static BOOL WINAPI ignore_ctrl_c(DWORD event) {
    if (event != CTRL_C_EVENT) return FALSE;
    HANDLE ev = (HANDLE)InterlockedCompareExchangePointer(&ctrl_ack, NULL, NULL);
    if (ev) SetEvent(ev);
    return TRUE;
}

static HANDLE get_ctrl_ack(void) {
    HANDLE ev = (HANDLE)InterlockedCompareExchangePointer(&ctrl_ack, NULL, NULL);
    if (ev) return ev;
    HANDLE created = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!created) return NULL;
    HANDLE prev = (HANDLE)InterlockedCompareExchangePointer(&ctrl_ack, created, NULL);
    if (prev) {
        CloseHandle(created);
        return prev;
    }
    return created;
}

// Blood maps Ctrl+Break to Quit. Core watches Int and Term. Ctrl+C is a
// console broadcast, so attach only to the isolated console created above.
// AttachConsole/FreeConsole reset the console handler table, so register
// ignore_ctrl_c after AttachConsole on every attempt and wait for it before FreeConsole.
static bool interrupt_child(const StudioChild *child) {
    HANDLE ev = get_ctrl_ack();
    if (!ev || !AttachConsole((DWORD)child->pid)) return false;
    DWORD ids[2];
    DWORD me = GetCurrentProcessId();
    bool alone = GetConsoleProcessList(ids, 2) == 2 &&
        ((ids[0] == me && ids[1] == child->pid) || (ids[1] == me && ids[0] == child->pid));
    ResetEvent(ev);
    bool sent = alone && WaitForSingleObject((HANDLE)child->process, 0) == WAIT_TIMEOUT &&
        SetConsoleCtrlHandler(ignore_ctrl_c, TRUE) &&
        GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0);
    if (sent) WaitForSingleObject(ev, 100);
    FreeConsole();
    return sent;
}

void studio_stop(const StudioChild *child) {
    // A window can close before the child's console or handler is ready.
    // Bound retries and waits so shutdown never hangs if AttachConsole fails.
    HANDLE process = (HANDLE)child->process;
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (WaitForSingleObject(process, 25) == WAIT_TIMEOUT) {
        if (GetTickCount64() >= deadline) break;
        if (interrupt_child(child)) {
            if (WaitForSingleObject(process, 250) == WAIT_OBJECT_0) break;
        }
    }
    release_child(child);
}

#elif defined(__linux__) && !defined(__ANDROID__)
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

int32_t studio_spawn(const char *binary, const char *model, StudioChild *child) {
    // Abstract sockets leave no lockfile and disappear when we close the fd.
    int guard = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (guard < 0) return -1;
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    snprintf(addr.sun_path + 1, sizeof(addr.sun_path) - 1, "hexengine-studio-8080-%u", (unsigned)getuid());
    if (bind(guard, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        int busy = errno == EADDRINUSE;
        close(guard);
        return busy ? 0 : -1;
    }
    char *argv[] = {(char *)binary, "serve", "--host", "127.0.0.1", "--port", "8080",
                    "--backend", "auto", "--model", (char *)model, NULL};
    pid_t pid;
    if (posix_spawn(&pid, binary, NULL, NULL, argv, environ) != 0) {
        close(guard);
        return -1;
    }
    *child = (StudioChild){.pid = (uint64_t)pid, .guard = (uint64_t)guard};
    return 1;
}

static bool reap(const StudioChild *child, int flags) {
    pid_t result;
    do {
        result = waitpid((pid_t)child->pid, NULL, flags);
    } while (result == -1 && errno == EINTR);
    if (!result) return false;
    close((int)child->guard);
    return true;
}

bool studio_exited(const StudioChild *child) {
    return reap(child, WNOHANG);
}

void studio_stop(const StudioChild *child) {
    // An unreaped child retains its PID. Never signal a discovered process.
    if (child->pid > 0 && !studio_exited(child)) {
        kill((pid_t)child->pid, SIGTERM);
        reap(child, 0);
    }
}
#else
int32_t studio_spawn(const char *binary, const char *model, StudioChild *child) {
    (void)binary;
    (void)model;
    (void)child;
    return -1;
}
bool studio_exited(const StudioChild *child) { (void)child; return true; }
void studio_stop(const StudioChild *child) { (void)child; }
#endif
