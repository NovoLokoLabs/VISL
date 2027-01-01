#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
using wc = uint16_t;
using u8 = uint8_t;
using i32 = int;
using u32 = uint32_t;
using u64 = uint64_t;
using H = void *;
struct asi_desc {};
static asi_desc *now;
static u32 last_error;
static void *get(size_t n, bool) {
    return calloc(1, n);
}
static void put(void *p) {
    free(p);
}
#define W(t, n, a) static t w_##n a
#include "local_maps.h"
int main() {
    asi_desc a, b;
    now = &a;
    const wc name[] = {'V', 0};
    H inv = (H)~u64(0);
    auto create = [&](u32 n) { return w_CreateFileMappingW(inv, nullptr, 4, 0, n, name); };
    assert(!create(0) && !create(8388609));
    assert(!w_CreateFileMappingW(nullptr, nullptr, 4, 0, 8, name));
    auto h = create(70000);
    assert(h && !last_error);
    auto v = (u8 *)w_MapViewOfFile(h, 0xf001f, 0, 0, 0);
    assert(v && !((u64)v % 65536) && !v[65536]);
    v[65536] = 23;
    assert(!w_MapViewOfFile(h, 4, 0, 3, 0) && !w_MapViewOfFile(h, 4, 0, 65536, 4465));
    auto h2 = create(42);
    assert(h2 && h2 != h && last_error == 183);
    auto v2 = (u8 *)w_MapViewOfFile(h2, 4, 0, 65536, 4464);
    assert(v2 && *v2 == 23);
    now = &b;
    assert(!close_section(h) && !w_UnmapViewOfFile(v) && !w_MapViewOfFile(h, 2, 0, 0, 1));
    auto h3 = create(42);
    assert(h3 && !last_error);
    drop_sections(now);
    assert(!close_section(h3));
    now = &a;
    assert(close_section(h) && close_section(h2) && !close_section(h2));
    assert(w_UnmapViewOfFile(v) && *v2 == 23 && w_UnmapViewOfFile(v2) && !w_UnmapViewOfFile(v2));
    assert(create(8388608));
    drop_sections(now);
}
