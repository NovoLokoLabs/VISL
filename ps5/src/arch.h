// Files of the game's own archives, opened the way the game opens them. The game keeps the two archives with its
// letters and buttons open only for a moment while it starts; their names stay in its list of loose files (0xE758090:
// +0x27B0 places, +0x27B8 rows of name, number), so VISL opens them a second time for itself: nothing of the game is
// changed, the copy is closed again.
//   0x2844E50 (out, path, 0) -> the file (60h bytes, +0x18 = -1: not there) | its +0x10 (out, file, 0, 0, 0, 0, 0) ->
//   the archive | both: +8 = gone archive: +0x30 its list, there +0x24 = how many files; 0x1CC1F90 (archive, place) ->
//   open file; 0x1C98210 (archive, open file) -> size, it only reads the place at +0x10008; +0x58 read, +0x90 close
// The files in them have no names the game would answer to, so they are taken by place, as VISE does it
// (game_files.cpp, letilav0, MIT). Used by gfont.h; test/arch.cpp runs it with the game's own code.
#ifndef GABI
#define GABI
#endif
#define AFN(rva) (S.base + (rva))
#define AVT(o, at) (*(u64 *)(*(u64 *)(o) + (at)))
typedef GABI void (*a_one)(void *);
static bool
arch_ends(const char *s, size_t n, const char *head,
          const char *tail) { // the last part of a path: head ... tail, small letters or not; no tail: just that name
    auto low = [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; };
    size_t at = n;
    while (at && s[at - 1] != '/' && s[at - 1] != '\\' && s[at - 1] != ':') at--;
    s += at;
    n -= at;
    const size_t h = strlen(head), t = strlen(tail);
    if (t ? n < h + t : n != h) return false;
    for (size_t i = 0; i < h; i++)
        if (low(s[i]) != head[i]) return false;
    for (size_t i = 0; i < t; i++)
        if (low(s[n - t + i]) != tail[i]) return false;
    return true;
}
static int arch_name(const char *head, const char *tail, char *out, size_t cap,
                     u32 *seen) { // -> 1 found, 0 not in the list, -1 the list is not as expected
    const u64 man = *(u64 *)(S.base + 0xE758090u);
    int r = 0;
    if (!man || !readable(man + 0x27B0, 16)) return -1;
    ((a_one)AFN(0x1050u))((void *)AFN(0xE0660D0u));
    const u32 n = *(u32 *)(man + 0x27B0);
    const u64 rows = *(u64 *)(man + 0x27B8);
    if (n && (n > 1u << 18 || (n & (n - 1)) || !readable(rows, (u64)n * 16)))
        r = -1;
    else
        for (u32 i = 0; i < n; i++) {
            const char *s = *(const char **)(rows + i * 16ull);
            if (!s || (u64)s < 0x10000) continue;
            ++*seen;
            size_t k = 0;
            while (k < 256 && s[k]) k++;
            if (k >= cap || k >= 256 || !arch_ends(s, k, head, tail)) continue;
            memcpy(out, s, k);
            out[k] = 0;
            r = 1;
            break;
        }
    ((a_one)AFN(0x1000u))((void *)AFN(0xE0660D0u));
    return r;
}
static void arch_end(void *&file, void *&arch) {
    if (arch) ((a_one)AVT(arch, 8))(arch);
    if (file) ((a_one)AVT(file, 8))(file);
    arch = file = 0;
}
static bool arch_open(const char *path, void *&file, void *&arch) {
    file = arch = 0;
    ((GABI void *(*)(void **, const char *, void *))AFN(0x2844E50u))(&file, path, 0);
    if (!file) return false;
    ((GABI void *(*)(void **, void *, u32, void *, void *, u32, u32))AVT(file, 0x10))(&arch, file, 0, 0, 0, 0, 0);
    if (!arch) {
        arch_end(file, arch);
        return false;
    }
    return true;
}
static u32 arch_count(void *a) {
    const u64 l = *(u64 *)((u8 *)a + 0x30);
    return l ? *(u32 *)(l + 0x24) : 0;
}
static u32 arch_hi(void *a) {
    return (u32)((GABI u64 (*)(void *))AVT(a, 0x3C8))(a) << 16;
}
static bool arch_plain(void *a, u32 i) { // a file that can be read like one: not a resource, and really there (the
                                         // game's code below takes that for granted)
    auto has = [&](u64 k) { return ((GABI u32 (*)(void *, u64, u32))AVT(a, 0x3F8))(a, k, i) & 0xFF; };
    return !has(0xBA180AFB232D1B4Bull) && (has(0x33F70DFAF2C50989ull) || has(0x4EAA16DD829995BCull));
}
static u64 arch_size(void *a, u32 i) {
    u32 at = arch_hi(a) | i;
    return ((GABI u64 (*)(void *, void *))AFN(0x1C98210u))(a, (u8 *)&at - 0x10008);
}
static void *arch_file(void *a, u32 i) {
    return ((GABI void *(*)(void *, u32))AFN(0x1CC1F90u))(a, i);
}
static int arch_read(void *a, void *h, void *to, int n) {
    return ((GABI int (*)(void *, void *, void *, int))AVT(a, 0x58))(a, h, to, n);
}
static void arch_close(void *a, void *h) {
    ((GABI int (*)(void *, void *))AVT(a, 0x90))(a, h);
}
