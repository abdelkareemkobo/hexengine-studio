#include <stdint.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

typedef struct {
    uint64_t used, available;
} StudioMemory;

void studio_memory(StudioMemory *ram) {
    *ram = (StudioMemory){0};
#ifdef _WIN32
    MEMORYSTATUSEX status = {.dwLength = sizeof(status)};
    if (GlobalMemoryStatusEx(&status) && status.ullAvailPhys <= status.ullTotalPhys) {
        ram->used = (status.ullTotalPhys - status.ullAvailPhys) / 1024;
        ram->available = status.ullAvailPhys / 1024;
    }
#endif
}
