// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// LD_PRELOAD heap accounting: live/peak bytes by size class (< 16384 = internal RAM on the device, >= = PSRAM).
#define _GNU_SOURCE
#include <dlfcn.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
static void* (*r_malloc)(size_t); static void (*r_free)(void*); static void* (*r_realloc)(void*, size_t);
static void* (*r_calloc)(size_t, size_t);
static char boot[65536]; static size_t boot_used;
long shim_live_small, shim_live_big, shim_peak_small, shim_peak_big, shim_count_small, shim_allocs;
static void init(void) { r_malloc = dlsym(RTLD_NEXT, "malloc"); r_free = dlsym(RTLD_NEXT, "free");
  r_realloc = dlsym(RTLD_NEXT, "realloc"); r_calloc = dlsym(RTLD_NEXT, "calloc"); }
// Store the requested size in an 16-byte header so frees are exact.
static void* track(char* p, size_t n) { if (!p) return 0; *(size_t*)p = n; 
  if (n < 16384) { shim_live_small += n; shim_count_small++; if (shim_live_small > shim_peak_small) shim_peak_small = shim_live_small; }
  else { shim_live_big += n; if (shim_live_big > shim_peak_big) shim_peak_big = shim_live_big; }
  shim_allocs++; return p + 16; }
static void untrack(char* p) { size_t n = *(size_t*)p; if (n < 16384) { shim_live_small -= n; shim_count_small--; } else shim_live_big -= n; }
void* malloc(size_t n) { if (!r_malloc) { if (!r_free) { init(); } if (!r_malloc) { void* p = boot + boot_used; boot_used += (n + 15) & ~15; return p; } }
  return track(r_malloc(n + 16), n); }
void free(void* p) { if (!p) return; if ((char*)p >= boot && (char*)p < boot + sizeof boot) return; if (!r_free) init(); untrack((char*)p - 16); r_free((char*)p - 16); }
void* calloc(size_t a, size_t b) { void* p = malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void* realloc(void* p, size_t n) { if (!p) return malloc(n); if ((char*)p >= boot && (char*)p < boot + sizeof boot) { void* q = malloc(n); memcpy(q, p, n); return q; }
  size_t old = *(size_t*)((char*)p - 16); void* q = malloc(n); if (!q) return 0; memcpy(q, p, old < n ? old : n); free(p); return q; }
size_t malloc_usable_size(void* p) { return p ? *(size_t*)((char*)p - 16) : 0; }
void shim_reset_peak(void) { shim_peak_small = shim_live_small; shim_peak_big = shim_live_big; shim_allocs = 0; }
// Aligned: never expected here; abort loudly so the numbers are not silently wrong.
#include <stdlib.h>
int posix_memalign(void** out, size_t a, size_t n) { fprintf(stderr, "memshim: posix_memalign unsupported\n"); abort(); }
void* aligned_alloc(size_t a, size_t n) { fprintf(stderr, "memshim: aligned_alloc unsupported\n"); abort(); }
void* memalign(size_t a, size_t n) { fprintf(stderr, "memshim: memalign unsupported\n"); abort(); }
