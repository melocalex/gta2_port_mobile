// Heap accounting for the memory budget (M5). Linked with -Wl,--wrap=malloc,... : every allocation made by the game
// (its crt::malloc is calloc, operator new is malloc), by SDL and by the C library goes through these wrappers, which keep
// the live byte count (malloc_usable_size, so it includes allocator rounding) and its peak, plus a list of the largest
// blocks. Original code for this port.
#include <malloc.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern "C" {
void* __real_malloc(size_t);
void* __real_calloc(size_t, size_t);
void* __real_realloc(void*, size_t);
void __real_free(void*);
void* __real_memalign(size_t, size_t);
int __real_posix_memalign(void**, size_t, size_t);
}

namespace
{
size_t gLive = 0, gPeak = 0, gAllocs = 0, gFrees = 0;
// the biggest allocations ever made (size only; the caller address tells which pool it was)
struct Big
{
    size_t size;
    void* ret;
};
Big gBig[16];

inline void Add(void* p, void* ret)
{
    if (!p)
    {
        return;
    }
    const size_t n = malloc_usable_size(p);
    gLive += n;
    ++gAllocs;
    if (gLive > gPeak)
    {
        gPeak = gLive;
    }
    if (n >= 128 * 1024)
    {
        int slot = -1;
        for (int i = 0; i < 16; ++i)
        {
            if (gBig[i].size < n && (slot < 0 || gBig[i].size < gBig[slot].size))
            {
                slot = i;
            }
        }
        if (slot >= 0)
        {
            gBig[slot] = {n, ret};
        }
    }
}
inline void Sub(void* p)
{
    if (p)
    {
        gLive -= malloc_usable_size(p);
        ++gFrees;
    }
}
} // namespace

extern "C" {
void* __wrap_malloc(size_t n)
{
    void* p = __real_malloc(n);
    Add(p, __builtin_return_address(0));
    return p;
}
void* __wrap_calloc(size_t a, size_t b)
{
    void* p = __real_calloc(a, b);
    Add(p, __builtin_return_address(0));
    return p;
}
void* __wrap_realloc(void* old, size_t n)
{
    Sub(old);
    void* p = __real_realloc(old, n);
    if (!p && old && n)
    {
        gLive += malloc_usable_size(old); // failed: the old block is still live
        return p;
    }
    Add(p, __builtin_return_address(0));
    return p;
}
void __wrap_free(void* p)
{
    Sub(p);
    __real_free(p);
}
void* __wrap_memalign(size_t al, size_t n)
{
    void* p = __real_memalign(al, n);
    Add(p, __builtin_return_address(0));
    return p;
}
int __wrap_posix_memalign(void** out, size_t al, size_t n)
{
    const int r = __real_posix_memalign(out, al, n);
    if (r == 0)
    {
        Add(*out, __builtin_return_address(0));
    }
    return r;
}

void Port_HeapReport(FILE* f)
{
    fprintf(f, "[heap] live %.2f MiB, peak %.2f MiB, %zu allocations, %zu frees\n", gLive / 1048576.0, gPeak / 1048576.0, gAllocs, gFrees);
    fprintf(f, "[heap] largest blocks (KiB @ caller):");
    for (int pass = 0; pass < 16; ++pass)
    {
        int best = -1;
        for (int i = 0; i < 16; ++i)
        {
            if (gBig[i].size && (best < 0 || gBig[i].size > gBig[best].size))
            {
                best = i;
            }
        }
        if (best < 0)
        {
            break;
        }
        fprintf(f, " %zu@%p", gBig[best].size / 1024, gBig[best].ret);
        gBig[best].size = 0;
    }
    fprintf(f, "\n");
}
size_t Port_HeapPeak()
{
    return gPeak;
}
}
