#pragma once
#include <cstdlib>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_DMA 4
inline void *heap_caps_aligned_calloc(size_t, size_t n, size_t size, unsigned) { return calloc(n, size); }
inline void heap_caps_free(void *p) { free(p); }
