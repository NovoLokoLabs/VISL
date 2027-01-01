#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "asi.h"

using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i32 = int32_t;
using i64 = int64_t;
using wc = uint16_t;
using H = void *;
#define W(t, n, a) static t w_##n a

static asi_desc plugin, *now = &plugin;
static u32 last_error, requests;
static const u64 WHEN = 0;
static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool same(const char *a, const char *b) {
    while (*a && low(*a) == low(*b)) ++a, ++b;
    return low(*a) == low(*b);
}
static size_t len(const char *p) { return strlen(p); }
static void *get(size_t n, bool) { return calloc(1, n); }
static void put(void *p) { free(p); }
static void once(int, const char *, ...) {}
static size_t size(void *);
static int err_no;
static bool can_leave() { return false; }
static bool block(bool (*)(void *), void *, int) { return false; }
#include "file_test.inc"
static size_t size(void *) { return sizeof(fhand); }

// Only the disk transport is simulated. Parse the same hex request as Sound::mod_file.
static u8 *disk;
static asi_file asset;
static int fault;
static fetch_t *bring1(const char *key) {
    ++requests;
    assert(strlen(key) <= 90);
    const char *at = strrchr(key, '@');
    assert(at && at == key + strlen(asset.name) && !memcmp(key, asset.name, at - key));
    char *end;
    unsigned long from = strtoul(at + 1, &end, 16);
    assert(*end == '+');
    unsigned long n = strtoul(end + 1, &end, 16);
    assert(!*end && n && n <= 256u << 10 && from + n <= asset.full);
    if (fault == 1) return nullptr;
    auto *r = (fetch_t *)calloc(1, sizeof(fetch_t));
    r->n = n - (fault == 2);
    r->b = (u8 *)malloc(r->n);
    memcpy(r->b, disk + from, r->n);
    return r;
}
static void check(const char *name, u32 bytes) {
    assert(ranged_asset(name));
    static u8 header[64];
    memcpy(header, disk, sizeof header);
    asset = {};
    strcpy(asset.name, name);
    asset.n = sizeof header;
    asset.full = bytes;
    asset.data = (u64)header;
    now->files = (u64)&asset;
    requests = 0;
    H handle;
    assert(!w_fopen_s(&handle, name, "rb"));
    fhand *h = fh(handle);
    assert(h && !requests && !f_open(name, 3, 3) && !f_open(name, 1, 2));
    assert(!copy_to(name, "settings.ini", true, false));
    u8 prefix[16];
    assert(f_read(h, prefix, 16) == 16 && !memcmp(prefix, disk, 16) && !requests);
    assert(!w_fseek(h, 0, 2) && w_ftell(h) == (i32)bytes && w_GetFileSize(h, nullptr) == bytes);
    i64 length;
    assert(w_GetFileSizeEx(h, &length) && length == bytes);
    assert(!f_seek(h, INT64_MAX, 1) && h->pos == bytes);
    assert(!f_read(h, prefix, 1) && h->eof && !h->err);
    assert(f_seek(h, -16, 2) && !h->eof && f_read(h, prefix, 16) == 16);
    assert(!memcmp(prefix, disk + bytes - 16, 16));
    u8 *out = (u8 *)malloc(bytes);
    assert(f_seek(h, 0, 0) && f_read(h, out, bytes) == bytes && !memcmp(out, disk, bytes));
    assert(seen_n <= SEEN_ALL);
    const u32 calls = requests;
    assert(f_seek(h, -16, 2));
    for (unsigned i = 0; i < 16; ++i)
        assert(f_read(h, prefix, 1) == 1 && *prefix == disk[bytes - 16 + i]);
    assert(calls == requests);
    seen_gone(now);
    assert(!seen_n);
    free(out);
    assert(f_close(h) && !asset.open && asset.n == 64 && !asset.rev);
}

int main(int argc, char **argv) {
    if (argc == 3) {
        FILE *fp = fopen(argv[2], "rb");
        assert(fp && !fseek(fp, 0, SEEK_END));
        const long bytes = ftell(fp);
        assert(bytes >= 64 && bytes <= 64 << 20);
        disk = (u8 *)malloc(bytes);
        rewind(fp);
        assert(fread(disk, 1, bytes, fp) == (size_t)bytes);
        fclose(fp);
        check(argv[1], bytes);
        free(disk);
        return 0;
    }
    assert(!ranged_asset("TDBBikeLife/Bikes/../test.zmt"));
    assert(!ranged_asset("TDBBikeLife/Bikes/x/o@1+2.zft"));
    assert(!ranged_asset("TDBBikeLife/Bikes/x/other.bin"));
    assert(!ranged_asset("Other/pictures.pack"));
    assert(!ranged_asset("TDBBikeLife/VISL/../b.pft"));
    assert(!ranged_asset("TDBBikeLife/VISL/unrelated.zmt"));
    assert(!ranged_asset("TDBBikeLife/VISL/sub/b.pft"));
    assert(ranged_asset("TDBBikeLife/VISL/vehiclecontent.zmt"));
    assert(ranged_asset("TDBBikeLife/VISL/vehiclehandling.zmt"));
    const u32 bytes = (5u << 20) + 93;
    disk = (u8 *)malloc(bytes);
    for (u32 i = 0; i < bytes; ++i) disk[i] = (u8)(i * 7 ^ (i >> 17));
    check("Homestead/pictures.pack", bytes);
    check("TDBBikeLife/VISL/ducativ4_mid.pft", bytes);
    check("TDBBikeLife/Bikes/Fast/Bike.ZFT", bytes);
    asi_file other = asset;
    strcpy(other.name, "TDBBikeLife/Bikes/Fast/handling.bin");
    asset.next = &other;
    fsearch search = {};
    strcpy(search.pat, "TDBBikeLife/Bikes/*");
    search.at = &asset;
    char name[160];
    u32 data[11];
    assert(find_on(&search, data, name) && data[0] == 16 && !strcmp(name, "Fast"));
    assert(!find_on(&search, data, name));
    for (fault = 1; fault <= 2; ++fault) {
        fhand *h = f_open("TDBBikeLife\\bikes\\fast\\bike.zft", 1, 3);
        assert(h && f_seek(h, 60, 0));
        u8 out[32] = {};
        u32 got;
        assert(!w_ReadFile(h, out, 32, &got, nullptr) && got == 4 && last_error == 30);
        assert(h->err && !h->eof && h->pos == 64 && !memcmp(out, disk + 60, 4));
        f_close(h);
    }
    fault = 0;
    fhand *retry = f_open(asset.name, 1, 3);
    u8 sample;
    assert(retry && f_seek(retry, 64, 0) && f_read(retry, &sample, 1) == 1 && sample == disk[64]);
    assert(f_close(retry));
    seen_gone(now);
    asi_file save = {};
    save.n = 1024;
    save.data = (u64)disk;
    assert(resize(&save, 10) && save.n == 10 && !memcmp((void *)save.data, disk, 10));
    assert(!resize(&save, ASI_FILE_MAX + 1) && save.n == 10);
    fhand h = {0, &save, UINT64_MAX, 2, 0, 0, 0, -1};
    assert(!f_write(&h, disk, 10) && h.err && save.n == 10);
    assert(resize(&save, 11) && !((u8 *)save.data)[10]);
    free((void *)save.data);
    free(disk);
}
