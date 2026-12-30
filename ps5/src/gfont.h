// The game's own letters and buttons for the ui_kit (vise.gameui.game_atlas): two movies out of the game's archives
// (arch.h), a piece every frame, then the payload draws them (payload/gamefont.hpp) and sends the picture. Only when a
// mod asks; the files are given back to the game's memory as soon as they are drawn. Included by core.cpp after
// letters.h.
#ifdef VM_PC
extern "C" {
int pc_arch_open(const char *path, void **a);
u32 pc_arch_count(void *a);
u64 pc_arch_size(void *a, u32 i);
int pc_arch_read(void *a, u32 i, u32 at, void *to, int n);
void pc_arch_end(void *a);
int pc_arch_name(const char *head, char *out);
}
static int arch_name(const char *head, const char *, char *out, size_t, u32 *seen) {
    *seen = 1;
    return pc_arch_name(head, out);
}
static bool arch_open(const char *p, void *&f, void *&a) {
    f = 0;
    return pc_arch_open(p, &a);
}
static void arch_end(void *&, void *&a) {
    if (a) pc_arch_end(a);
    a = 0;
}
static u32 arch_count(void *a) {
    return pc_arch_count(a);
}
static bool arch_plain(void *, u32) {
    return true;
}
static u64 arch_size(void *a, u32 i) {
    return pc_arch_size(a, i);
}
static u32 pc_at;
static void *arch_file(void *, u32 i) {
    pc_at = 0;
    return (void *)(u64)(i + 1);
}
static int arch_read(void *a, void *h, void *to, int n) {
    const int r = pc_arch_read(a, (u32)(u64)h - 1, pc_at, to, n);
    if (r > 0) pc_at += r;
    return r;
}
static void arch_close(void *, void *) {}
#else
#include "arch.h"
#endif
enum {
    GF_NONE,
    GF_WAIT,
    GF_FIND,
    GF_OPEN,
    GF_PICK,
    GF_READ,
    GF_DRAW,
    GF_DONE,
    GF_FAIL,
    GF_MOST = 24 << 20,
    GF_PIECE = 256 << 10,
    GF_LOOK = 64
};
static struct {
    int step;
    u32 which, count, at, size, best, asked;
    void *file, *arch, *h;
    u8 *buf;
    u8 used[2][GF_LOOK];
    bool have[2];
    char path[256], why[160];
    i64 again;
} gf;
static const struct {
    const char *head, *tail, *what;
} GF_FILE[2] = {{"scaleform_fontlib.rpf", "", "letters"}, {"scaleform_platform_", ".rpf", "buttons"}};
static const char *const GF_ROOT[] = {"platform:/data/ui/scaleform/", "common:/data/ui/scaleform/",
                                      "platform:/data/ui/",           "common:/data/ui/",
                                      "platform:/data/cdimages/",     "common:/data/cdimages/"};
static void gf_shut() {
    if (gf.h) arch_close(gf.arch, gf.h);
    gf.h = 0;
    arch_end(gf.file, gf.arch);
}
static void gf_give() {
    for (int i = 0; i < 2; i++) {
        if (S.ga_at[i]) g_free((void *)S.ga_at[i]);
        S.ga_at[i] = 0;
        S.ga_n[i] = 0;
        gf.have[i] = false;
    }
}
static void gf_fail(const char *why) {
    gf_shut();
    if (gf.buf) g_free(gf.buf);
    gf.buf = 0;
    snprintf(gf.why, sizeof gf.why, "%s: %s", GF_FILE[gf.which].what, why);
    logz(gf.why);
    if (gf.which && gf.have[0]) {
        S.ga_n[1] = 0;
        gf.step = GF_DRAW;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        S.ga_want = S.ga_want + 1;
        return;
    } // letters without buttons: the kit keeps its own for those
    gf_give();
    gf.step = GF_FAIL;
    gf.again = now_us() + 10000000;
}
static void gf_tick() { // one small step a frame
    char t[200];
    switch (gf.step) {
    case GF_WAIT:
        if (S.ga_in == 1) {
            gf.which = 0;
            memset(gf.used, 0, sizeof gf.used);
            gf.step = GF_FIND;
        } else if (S.ga_in == 2) {
            strcpy(gf.why, "not_supported");
            gf.step = GF_FAIL;
            gf.again = ~0ull >> 1;
        }
        return;
    case GF_FIND: {
        u32 seen = 0;
        const auto &f = GF_FILE[gf.which];
        const int r = arch_name(f.head, f.tail, gf.path, sizeof gf.path, &seen);
        snprintf(t, sizeof t, "the game's %s: %s (%u files in the game's list)", f.what,
                 r == 1 ? gf.path
                 : r    ? "its list is not as expected"
                        : "not in its list",
                 seen);
        logz(t);
        gf.at = r == 1 ? 0 : 1;
        gf.step = GF_OPEN;
        return;
    }
    case GF_OPEN: {
        if (gf.at) {
            const char *nm = gf.which ? "scaleform_platform_ps5.rpf" : "scaleform_fontlib.rpf";
            if (gf.at > sizeof GF_ROOT / sizeof *GF_ROOT) return gf_fail("not_found");
            snprintf(gf.path, sizeof gf.path, "%s%s", GF_ROOT[gf.at - 1], nm);
        }
        gf.at++;
        if (!arch_open(gf.path, gf.file, gf.arch)) return;
        gf.count = arch_count(gf.arch);
        if (!gf.count || gf.count > 4096) return gf_fail("the archive holds nothing");
        gf.step = GF_PICK;
        return;
    }
    case GF_PICK: { // the smallest first: that is the one VISE takes, and the big ones (Chinese, Japanese ..) are never
                    // touched
        u32 b = ~0u;
        u64 bs = 0;
        const u32 n = gf.count < GF_LOOK ? gf.count : GF_LOOK;
        for (u32 i = 0; i < n; i++)
            if (!gf.used[gf.which][i] && arch_plain(gf.arch, i)) {
                const u64 z = arch_size(gf.arch, i);
                if (z >= 64 && z <= GF_MOST && (b == ~0u || z < bs)) b = i, bs = z;
            }
        if (b == ~0u) return gf_fail("no movie in the archive");
        gf.used[gf.which][b] = 1;
        u8 head[8] = {};
        gf.h = arch_file(gf.arch, b);
        if (!gf.h) return;
        const int got = arch_read(gf.arch, gf.h, head, 8);
        if (got != 8 || (memcmp(head, "GFX", 3) && memcmp(head, "FWS", 3))) {
            arch_close(gf.arch, gf.h);
            gf.h = 0;
            return;
        }
        gf.buf = g_alloc(bs);
        if (!gf.buf) return gf_fail("out_of_memory");
        memcpy(gf.buf, head, 8);
        gf.at = 8;
        gf.size = (u32)bs;
        gf.best = b;
        gf.step = GF_READ;
        return;
    }
    case GF_READ: {
        const u32 left = gf.size - gf.at, want = left < GF_PIECE ? left : GF_PIECE;
        const int got = want ? arch_read(gf.arch, gf.h, gf.buf + gf.at, (int)want) : 0;
        if (want && (got <= 0 || (u32)got > want)) return gf_fail("reading stopped");
        gf.at += (u32)got;
        if (gf.at < gf.size) return;
        gf_shut();
        snprintf(t, sizeof t, "the game's %s: file %u of %u, %u KB", GF_FILE[gf.which].what, gf.best, gf.count,
                 gf.size >> 10);
        logz(t);
        S.ga_at[gf.which] = (u64)gf.buf;
        S.ga_n[gf.which] = gf.size;
        gf.buf = 0;
        gf.have[gf.which] = true;
        if (!gf.which && !gf.have[1]) {
            gf.which = 1;
            gf.step = GF_FIND;
            return;
        }
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        S.ga_want = S.ga_want + 1;
        gf.step = GF_DRAW;
        return;
    }
    case GF_DRAW: {
        if (S.ga_have != S.ga_want) return;
        const u32 bad = S.ga_bad;
        if (S.ga_h) {
            gf_give();
            gf.step = GF_DONE;
            return;
        }
        if (bad & 3)
            for (int i = 0; i < 2; i++)
                if (bad >> i & 1 && gf.have[i] && gf.asked < 8) {
                    gf.asked++;
                    g_free((void *)S.ga_at[i]);
                    S.ga_at[i] = 0;
                    S.ga_n[i] = 0;
                    gf.have[i] = false;
                    gf.which = (u32)i;
                    gf.step = GF_FIND;
                    return;
                } // another movie: the next one in size
        gf.which = 0;
        return gf_fail("could not be drawn");
    }
    }
}
static int
l_gfont(lua_State *l) { // true = ask -> height of the picture when it is there | nil, why ("building" while it goes on)
    if (gf.step == GF_DONE) {
        lua_pushnumber(l, S.ga_h);
        return 1;
    }
    if (!(S.allow & MAY_PICT)) {
        lua_pushnil(l);
        lua_pushstring(l, "not_supported");
        return 2;
    }
    if (gf.step == GF_NONE || (gf.step == GF_FAIL && now_us() > gf.again && S.ga_tries < 60)) {
        S.ga_tries = S.ga_tries + 1;
        gf.asked = 0;
        S.ga_asks = 1;
        gf.step = GF_WAIT;
    }
    lua_pushnil(l);
    lua_pushstring(l, gf.step == GF_FAIL ? gf.why : "building");
    return 2;
}
static void gf_stop() {
    gf_shut();
    if (gf.buf) g_free(gf.buf);
    gf.buf = 0;
    gf_give();
    gf.step = GF_NONE;
}
