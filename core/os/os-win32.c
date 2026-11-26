/* Windows (MinGW-w64, x86_64) implementation of the os.h interface.
 * On x86_64 AC_FLAGS is used for the address cache, so no fixed low
 * addresses and no SEH page-fault handler are required. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "os.h"
#include "../debug.h"
#include "../mmu.h"

static wchar_t *utf8_to_wide(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if(n <= 0)
        return NULL;
    wchar_t *w = malloc(n * sizeof(wchar_t));
    if(!w)
        return NULL;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

FILE *fopen_utf8(const char *filename, const char *mode)
{
    wchar_t *wname = utf8_to_wide(filename), *wmode = utf8_to_wide(mode);
    FILE *f = NULL;
    if(wname && wmode)
        f = _wfopen(wname, wmode);
    free(wname);
    free(wmode);
    return f;
}

void *os_reserve(size_t size)
{
    /* Zero-initialised, committed read/write memory */
    return VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
}

void *os_alloc_executable(size_t size)
{
    return VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
}

void os_free(void *ptr, size_t size)
{
    (void)size;
    if(ptr)
        VirtualFree(ptr, 0, MEM_RELEASE);
}

/* Maps a file copy-on-write: writes stay private, the file is untouched. */
void *os_map_cow(const char *filename, size_t size)
{
    wchar_t *wname = utf8_to_wide(filename);
    if(!wname)
        return NULL;

    HANDLE file = CreateFileW(wname, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(wname);
    if(file == INVALID_HANDLE_VALUE)
        return NULL;

    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_WRITECOPY, 0, 0, NULL);
    CloseHandle(file);
    if(!mapping)
        return NULL;

    void *ret = MapViewOfFile(mapping, FILE_MAP_COPY, 0, 0, size);
    CloseHandle(mapping);
    return ret;
}

void os_unmap_cow(void *addr, size_t size)
{
    (void)size;
    if(addr)
        UnmapViewOfFile(addr);
}

void addr_cache_init()
{
    // Only run this if not already initialized
    if(addr_cache)
        return;

    addr_cache = VirtualAlloc(NULL, AC_NUM_ENTRIES * sizeof(ac_entry),
                              MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if(!addr_cache)
    {
        fprintf(stderr, "Failed to allocate addr_cache.\n");
        exit(1);
    }

    setbuf(stdout, NULL);

#if defined(AC_FLAGS)
    memset(addr_cache, 0xFF, AC_NUM_ENTRIES * sizeof(ac_entry));
#else
    for(unsigned int i = 0; i < AC_NUM_ENTRIES; ++i)
    {
        AC_SET_ENTRY_INVALID(addr_cache[i], (i >> 1) << 10)
    }
#endif
}

void addr_cache_deinit()
{
    if(addr_cache)
        VirtualFree(addr_cache, 0, MEM_RELEASE);

    addr_cache = NULL;
}
