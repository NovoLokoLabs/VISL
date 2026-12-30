/* The letter between the payload and payload/bigmap.c, which runs once on the game's script thread */
#pragma once
#include <stdint.h>
#define BIG_PARTS 160u
struct big_run {
    uint64_t at, n;
};
struct big_info {
    uint64_t start, end, offset;
    int32_t prot, type;
    uint32_t flags;
    char rest[92];
}; /* sceKernelVirtualQuery: 72 bytes, with room */
struct big_msg {
    uint64_t alloc, self, query, reserve, map; /* the game's allocator (and its object), three system calls */
    uint64_t want, span;
    uint32_t n_run, step; /* where the range should be, its size; step = how far it came */
    int64_t err;
    uint64_t at; /* what the last call said; where the range is */
    uint32_t n_got, n_part;
    struct big_run got[16];         /* blocks the allocator gave */
    struct big_run part[BIG_PARTS]; /* what lies in the range now */
    struct big_info info;
    struct big_run run[BIG_PARTS]; /* run: pieces of the range that need memory */
};
