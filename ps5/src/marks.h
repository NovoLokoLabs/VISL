// Own pictures for marks on the map, one picture drawn from a list, the game's own texture sets. Included by core.cpp.
#include "raster.h"
#pragma clang attribute push(__attribute__((minsize)),                                                                 \
                             apply_to =                                                                                \
                                 function) // rarely run: small, not fast (the image in the game has 512 KB at most)
#include "mapart.h"
// ---- who may do what is new: bits the payload sets from /data/visl/off.txt (all on without it); without them nothing
// in the running game is touched
static int l_may(lua_State *l) {
    lua_pushboolean(l, (S.allow >> (u32)num(l, 1, 0, 31, "0..31")) & 1);
    return 1;
}

// ---- the points of a picture that is in the game already (our own BC7 pictures: mode 6 only)
static void bc_point(const u8 *tex, u32 bw, u32 x, u32 y, u8 *o) {
    static const u8 W[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    u64 b[2];
    memcpy(b, tex + (size_t)bc::place(x >> 2, y >> 2, bw) * 16, 16);
    const u32 i = (y & 3) * 4 + (x & 3), ix = i ? (u32)(b[1] >> (4 * i)) & 15 : (u32)(b[1] >> 1) & 7, p0 = b[0] >> 63,
              p1 = b[1] & 1;
    for (int k = 0; k < 4; k++) {
        const u32 a = (u32)(b[0] >> (7 + 14 * k) & 127) << 1 | p0, c = (u32)(b[0] >> (14 + 14 * k) & 127) << 1 | p1;
        o[k] = (u8)((a * (64 - W[ix]) + c * W[ix] + 32) >> 6);
    }
}
// key of a picture -> points (h_alloc) or 0
static u8 *pic_points(u64 key, int &w, int &h) {
    const pic_t *p = pic_of(key);
    if (!p) return 0;
    w = (int)lroundf(p->w * p->su);
    h = (int)lroundf(p->h * p->sv);
    if (w < 1 || h < 1 || w > 2048 || h > 2048 || (u64)w * h > 1024 * 1024) return 0;
    const u8 *t = *(u8 **)(p->tex + 0x18);
    u8 *o = (u8 *)h_alloc((size_t)w * h * 4);
    if (o)
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) bc_point(t, p->w / 4, x, y, o + ((size_t)y * w + x) * 4);
    return o;
}

// ---- texts in a drawn picture: the letters of the ui_kit's picture
struct rfont {
    u8 face, pad;
    u16 size, first, n;
};
struct rglyph {
    u16 code, x, y, w, h;
    i16 xoff, adv;
};
static u8 *rf_mem;
static u32 rf_fonts, rf_n;
static u64 rf_pic;
static u8 **rf_ink;                      // the ink of a letter is read once
static int l_raster_font(lua_State *l) { // fonts (8 bytes each), letters (14 bytes each), key of their picture
    size_t a, b;
    const void *f = luaL_checkbuffer(l, 1, &a), *g = luaL_checkbuffer(l, 2, &b);
    const u64 key = addr(l, 3);
    lua_pushboolean(l, 0);
    if (!pic_of(key) || a % sizeof(rfont) || b % sizeof(rglyph) || b / sizeof(rglyph) > 4096) return 1;
    const u32 n = (u32)(b / sizeof(rglyph));
    for (u32 i = 0; i < a / sizeof(rfont); i++) {
        const rfont &r = ((const rfont *)f)[i];
        if ((u32)r.first + r.n > n || !r.size) return 1;
    }
    u8 *m = (u8 *)h_alloc(a + b + n * 8 + 8);
    if (!m) return 1;
    memset(m, 0, n * 8);
    memcpy(m + n * 8, f, a);
    memcpy(m + n * 8 + a, g, b);
    if (rf_mem) {
        for (u32 i = 0; i < rf_n; i++)
            if (rf_ink[i]) h_free(rf_ink[i]);
        h_free(rf_mem);
    }
    rf_mem = m;
    rf_ink = (u8 **)m;
    rf_fonts = (u32)(a / sizeof(rfont));
    rf_n = n;
    rf_pic = key;
    lua_pushboolean(l, 1);
    return 1;
}
// a letter the ui_kit's font does not have: the nearest one it has, so that a mod's arrows and quotes are no question
// marks
static u32 rf_near(u32 c) {
    static const char L[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
    if (c >= 0xC0 && c <= 0xFF) return L[c - 0xC0];
    static const u16 T[][2] = {{0x2039, '<'}, {0x203A, '>'}, {0x2190, '<'}, {0x2192, '>'},  {0x2191, '^'},
                               {0x2193, 'v'}, {0xAB, '<'},   {0xBB, '>'},   {0x2018, '\''}, {0x2019, '\''},
                               {0x201C, '"'}, {0x201D, '"'}, {0x201E, '"'}, {0x2010, '-'},  {0x2011, '-'},
                               {0x2013, '-'}, {0x2014, '-'}, {0x2212, '-'}, {0x2026, '.'},  {0xB7, '.'},
                               {0x2022, '.'}, {0xA0, ' '},   {0x2009, ' '}, {0x202F, ' '}};
    for (auto &t : T)
        if (t[0] == c) return t[1];
    return '?';
}
static bool rf_look(int we, u32 code, float size, ras::glyph &o) {
    if (!rf_mem || !rf_fonts) return false;
    const rfont *F = (const rfont *)(rf_mem + rf_n * 8), *f = 0;
    const rglyph *G = (const rglyph *)(F + rf_fonts), *g = 0;
    for (int pass = 0; pass < 2 && !f; pass++)
        for (u32 i = 0; i < rf_fonts && !f; i++)
            if (F[i].face == (pass ? 0 : we)) f = F + i;
    if (!f) f = F;
    for (int pass = 0; pass < 3 && !g; pass++) {
        const u32 want = pass == 2 ? '?' : pass ? rf_near(code) : code;
        for (u32 i = 0; i < f->n && !g; i++)
            if (G[f->first + i].code == want) g = G + f->first + i;
    }
    if (!g) return false;
    const float k = size / f->size;
    o.w = (int)lroundf(g->w * k);
    o.h = (int)lroundf(g->h * k);
    o.xoff = g->xoff * k;
    o.adv = g->adv * k;
    o.sw = g->w;
    o.sh = g->h;
    o.a = 0;
    if (o.w < 0) o.w = 0;
    if (o.h < 0) o.h = 0;
    const u32 i = (u32)(g - G);
    if (!rf_ink[i] && g->w && g->h) {
        const pic_t *p = pic_of(rf_pic);
        if (p && (u32)g->x + g->w <= p->w && (u32)g->y + g->h <= p->h)
            if (u8 *a = (u8 *)h_alloc((size_t)g->w * g->h)) {
                u8 c[4];
                for (u32 y = 0; y < g->h; y++)
                    for (u32 x = 0; x < g->w; x++) {
                        bc_point(*(u8 **)(p->tex + 0x18), p->w / 4, g->x + x, g->y + y, c);
                        a[y * g->w + x] = c[3];
                    }
                rf_ink[i] = a;
            }
    }
    o.a = rf_ink[i];
    return true;
}
extern "C" int visl_letter(int we, u32 code, float size, visl_glyph *o) {
    static_assert(sizeof(ras::glyph) == sizeof(visl_glyph), "");
    return rf_look(we, code, size, *(ras::glyph *)o);
}
static u64 rf_hash[PIC_N];          // what the picture shows now
static int l_raster(lua_State *l) { // name, width, height, commands, { { id, width, height, points }, ... } -> key |
                                    // nil, "unchanged" | "retained" | why
    const char *name = luaL_checkstring(l, 1);
    ras::req r = {};
    r.w = (int)num(l, 2, 1, 512, "1..512");
    r.h = (int)num(l, 3, 1, 1024, "1..1024");
    size_t len = 0;
    if (!lua_isnoneornil(l, 4)) r.cmd = (const u8 *)luaL_checkbuffer(l, 4, &len);
    r.len = len;
    ras::pic P[64];
    r.pics = P;
    r.look = rf_look;
    r.now = now_us;
    r.us = 8000;
    const int np = lua_istable(l, 5) ? lua_objlen(l, 5) : 0;
    luaL_checkstack(l, np * 2 + 8, "pictures"); // the points stay on the stack, so they stay alive
    bool ok = np <= 64;
    for (int i = 0; ok && i < np; i++) {
        lua_rawgeti(l, 5, i + 1);
        const int t = lua_gettop(l);
        lua_rawgeti(l, t, 4);
        size_t n = 0;
        const void *px = lua_tobuffer(l, -1, &n);
        if (!px) px = lua_tolstring(l, -1, &n);
        int v[3];
        for (int k = 0; k < 3; k++) {
            lua_rawgeti(l, t, k + 1);
            v[k] = (int)lua_tonumber(l, -1);
            lua_pop(l, 1);
        }
        P[i] = {(u16)v[0], v[1], v[2], (const u8 *)px};
        ok = px && n == (size_t)v[1] * v[2] * 4;
    }
    r.n = np;
    const u32 W = (r.w + 63) & ~63u, H = (r.h + 63) & ~63u;
    u32 at = 0;
    while (at < PIC_N && (!pics[at].name[0] || strcmp(pics[at].name, name) || pics[at].aw != W || pics[at].ah != H))
        at++;
    auto keep = [&](const char *why) {
        if (at < PIC_N && rf_hash[at]) {
            push_hex(l, PIC_KEY + 1 + at);
            lua_pushstring(l, "retained");
        } else {
            lua_pushnil(l);
            lua_pushstring(l, why);
        }
        return 2;
    };
    u64 hash;
    if (!ok || !ras::check(r, hash)) return keep("invalid_arg");
    if (!hash) hash = 1;
    if (at < PIC_N && rf_hash[at] == hash) {
        push_hex(l, PIC_KEY + 1 + at);
        lua_pushstring(l, "unchanged");
        return 2;
    }
    u8 *px = (u8 *)h_alloc((size_t)r.w * r.h * 4), *run = (u8 *)h_alloc(sizeof(ras::letter_t) * 256);
    r.run = (ras::letter_t *)run;
    const bool good = px && run && ras::draw(r, px);
    if (run) h_free(run);
    if (!good) {
        const char *w = px && run ? "unavailable" : "out_of_memory";
        if (px) h_free(px);
        return keep(w);
    }
    u64 key = 0;
    const char *why = pixels_put(name, (u32)r.w, (u32)r.h, px, key);
    h_free(px);
    if (why) return keep(why);
    rf_hash[(u32)(key - PIC_KEY - 1)] = hash;
    push_hex(l, key);
    return 1;
}

// ---- the game's own texture sets and single pictures: asked for and given back the way a script of the game does it
#ifdef VM_PC
extern "C" int pc_txd(int op, u64 key);
#endif
static struct {
    u64 key;
    alignas(16) u8 obj[0x40];
} held[32];
static u32 txd_slot(u64 key) { // number of a set in the game's list, 0x3FFFFF: none
    const u64 B = S.base;
    const u32 n = *(volatile u32 *)(B + 0xE792440u);
    const u32 *b = *(const u32 *const *)(B + 0xE792438u);
    const u8 *e = *(const u8 *const *)(B + 0xE792428u);
    if (!n || !b || !e) return 0x3FFFFF;
    u32 at = b[key % n];
    for (u32 i = 0; at != ~0u && i < 100000; i++) {
        const u8 *q = e + (u64)at * 16;
        if (*(const u64 *)q == key) return *(const u32 *)(q + 8) & 0x3FFFFF;
        at = *(const u32 *)(q + 12);
    }
    return 0x3FFFFF;
}
static int l_texset(lua_State *l) { // op 0 is there, 1 ask, 2 give back; key -> 0 no, 1 a set, 2 a single picture (op
                                    // 0), in memory; or true / false
    const int op = (int)num(l, 1, 0, 2, "0..2");
    const u64 key = addr(l, 2);
#ifdef VM_PC
    const int r = pc_txd(op, key);
    if (op)
        lua_pushboolean(l, r);
    else
        lua_pushnumber(l, r & 3);
    lua_pushboolean(l, r >> 2 & 1);
    return 2;
#else
    const u64 B = S.base;
    glock g;
    const u32 slot = txd_slot(key);
    if (!op) {
        bool in = false;
        int kind = slot != 0x3FFFFF ? 1 : ((void *(*)(u64))(B + 0x8D8E00u))(key) ? 2 : 0;
        if (kind == 1) {
            u32 s = (*(volatile u32 *)(B + 0xE7923B8u) + slot) & 0xFFFFFFF;
            in = ((bool (*)(u32 *))(B + 0x22656C0u))(&s);
        }
        lua_pushnumber(l, kind);
        lua_pushboolean(l, in);
        return 2;
    }
    u32 i = 0;
    while (i < 32 && held[i].key != key) i++;
    if (op == 2) {
        if (i < 32) {
            void *o = held[i].obj;
            ((void (*)(void *))(*(u64 **)o)[6])(o);
            held[i].key = 0;
        }
        lua_pushboolean(l, i < 32);
        return 1;
    }
    if (i < 32) {
        lua_pushboolean(l, 1);
        return 1;
    }
    for (i = 0; i < 32 && held[i].key; i++) {
    }
    if (i == 32) {
        lua_pushboolean(l, 0);
        return 1;
    }
    u8 *o = held[i].obj;
    memset(o, 0, 0x40);
    if (slot != 0x3FFFFF) {
        ((void (*)(void *, int, void *, u32, u32))(B + 0x28CF750u))(
            o, 6, (void *)(B + 0xE7923B0u), (*(volatile u32 *)(B + 0xE7923BCu) & 63) << 22 | slot, 0);
        *(u64 *)o = B + 0xA352E50u;
    } else {
        alignas(16) u8 keys[0x30] = {};
        *(u32 *)(keys + 8) = 1;
        *(u32 *)(keys + 16) = 8;
        *(u64 *)(keys + 0x28) = key;
        *(u64 *)o = B + 0xA1CCB78u;
        *(u16 *)(o + 8) = 7;
        const i32 group = ((i32 (*)(void *))(B + 0x6D712A0u))(keys);
        *(i32 *)(o + 16) = group;
        if (group == -1) {
            lua_pushboolean(l, 0);
            return 1;
        } // the game has no room for one more
    }
    held[i].key = key;
    lua_pushboolean(l, 1);
    return 1;
#endif
}

// ---- marks on the map. The game looks a mark's picture up in one sorted list { u32 key, u8 *record } (address
// 0xE76F2F8, count behind it) in 33 places, so VISL gives it a longer copy of that list with room for its own at the
// end; nothing of the game's code changes. The first copy stays until the game ends, so do the records and pictures
// (marks point at them), also for the next VISL.
#define MARK_KEY                                                                                                       \
    0xFFFFF000u // above every key of the game (checked), names first, then the second record of each version
enum { MARK_NAMES = 64, MARK_MADE = 256, MARK_ALL = MARK_NAMES + MARK_MADE, REC = 0x70 };
struct mark_row {
    u32 key, pad;
    u8 *rec;
};
struct mark_mem {
    char magic[8];
    u32 made, pad;
    u32 name[MARK_NAMES];
    u32 of[MARK_MADE];
    float scale[MARK_MADE];
    u64 print[MARK_MADE];
    u8 first[MARK_MADE][REC], second[MARK_MADE][REC];
};
static mark_mem *mm;
#ifdef VM_PC
extern "C" {
extern u8 *pc_mark_list;
bool pc_txd_add(u64 key, u32 hash, const u8 *px);
void *pc_game_alloc(size_t);
}
#define MARK_AT (pc_mark_list)
#else
#define MARK_AT ((u8 *)(S.base + 0xE76F2F8u))
#endif
static mark_row *mark_find(u32 key) {
    mark_row *r = *(mark_row **)MARK_AT;
    u32 n = *(u16 *)(MARK_AT + 8), a = 0;
    while (n) {
        const u32 h = n / 2;
        if (r[a + h].key < key) {
            a += h + 1;
            n -= h + 1;
        } else
            n = h;
    }
    return a < *(u16 *)(MARK_AT + 8) && r[a].key == key ? r + a : 0;
}
static void *game_alloc(size_t n) {
#ifdef VM_PC
    return pc_game_alloc(n);
#else
    return ((void *(*)(size_t))(S.base + 0x6B700u))(n);
#endif
}
static const char *marks_on() { // 0 = the longer list is in
    u8 *const at = MARK_AT;
    if (!readable((u64)at, 16)) return "unavailable";
    mark_row *old = *(mark_row **)at;
    const u32 n = *(volatile u32 *)(at + 8) & 0xFFFF;
    if (!old || n < 100 || n > 6000) return "unavailable";
    if (n > MARK_ALL && old[n - MARK_ALL].key == MARK_KEY) {
        mm = (mark_mem *)(old + n);
        if (!memcmp(mm->magic, "VISLmap1", 8)) return 0;
        mm = 0;
        return "unavailable";
    } // from an earlier VISL, or in already
    if (!readable((u64)old, n * sizeof *old) || old[n - 1].key >= MARK_KEY) return "not_supported";
    for (u32 i = 1; i < n; i++)
        if (old[i].key <= old[i - 1].key) return "not_supported";
    const mark_row *model = mark_find(0x9386A142u);
    if (!model || !model->rec || !readable((u64)model->rec, REC)) return "not_found";
    const size_t rows = (n + MARK_ALL) * sizeof(mark_row);
    mark_row *r = (mark_row *)game_alloc(rows + sizeof(mark_mem));
    if (!r) return "out_of_memory";
    memcpy(r, old, n * sizeof *r);
    mark_mem *m = (mark_mem *)(r + n + MARK_ALL);
    memset(m, 0, sizeof *m);
    memcpy(m->magic, "VISLmap1", 8);
    for (u32 i = 0; i < MARK_ALL; i++)
        r[n + i] = {MARK_KEY + i, 0, model->rec}; // never empty: the game asks a record it finds what kind it is
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    __atomic_store_n((mark_row **)at, r, __ATOMIC_SEQ_CST);
    const i64 t = now_us();
    while (now_us() - t < 300) {
    } // whoever read the old address has its count by now
    __atomic_store_n((u32 *)(at + 8), (n + MARK_ALL) | (n + MARK_ALL) << 16, __ATOMIC_SEQ_CST);
    mm = m;
    return 0;
}
// a picture of its own set in the game's list of texture sets, as the game makes one itself (0x3023600)
static const char *set_add(u64 key, u32 hash, const u8 *px) {
#ifdef VM_PC
    return pc_txd_add(key, hash, px) ? 0 : "unavailable";
#else
    const u64 B = S.base, st = B + 0xE7923B0u;
    glock g;
    if (*(volatile u32 *)(st + 0x50) == ~1u || *(volatile i32 *)(st + 0x94) == -1 || *(volatile u32 *)(st + 0x40) < 8 ||
        !*(u64 *)(st + 0x38))
        return "out_of_memory";
    if (txd_slot(key) != 0x3FFFFF) return "invalid_arg"; // the game stops hard when its list is full
    u8 *t = tex_make(art::SIDE, art::SIDE);
    u8 *to = t ? *(u8 **)(t + 0x18) : 0;
    if (!to) return "out_of_memory";
    for (u32 y = 0; y < 32; y++)
        for (u32 x = 0; x < 32; x++) {
            u8 b[64];
            for (u32 j = 0; j < 4; j++) memcpy(b + j * 16, px + ((y * 4 + j) * 128 + x * 4) * 4, 16);
            u64 o[2];
            bc::block(b, o);
            memcpy(to + (size_t)bc::place(x, y, 32) * 16, o, 16);
        }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    u8 *d = (u8 *)game_alloc(0x40);
    if (!d) return "out_of_memory";
    ((void (*)(void *))(B + 0xAB31A0u))(d);
    *(u64 *)d = B + 0xA2BB9C0u;
    *(u64 *)(d + 0x10) = 0;
    *(u32 *)(d + 0x18) = 1;
    *(u64 *)(d + 0x20) = 0;
    *(u32 *)(d + 0x28) = 0;
    *(u64 *)(d + 0x30) = 0;
    *(u32 *)(d + 0x38) = 0;
    if (!((bool (*)(void *, u32, void *))(B + 0x3FCFB00u))(d, hash, t)) return "internal";
    const u32 i = ((u32 (*)(u64, u64, u64))(B + 0x8BB91C0u))(st, 0, key) & 0x3FFFFF;
    if (i == 0x3FFFFF) return "internal";
    *(u8 **)(*(u64 *)(st + 0x38) + (u64) * (u32 *)(st + 0x40) * i) = d;
    ((void (*)(u64, u32))(B + 0x8AE94E0u))(*(u64 *)(B + 0xE5565A8u), (*(volatile u32 *)(st + 8) + i) & 0xFFFFFFF);
    return 0;
#endif
}
static struct {
    u32 key, to;
    u8 *was;
} swapped[32];
static int l_mark(lua_State *l) { // name hash, shape, fit, rim, rim colour, ground (-1: none), points | key, width,
                                  // height [, mask points | key, width, height] -> key, scale | nil, why
    auto no = [&](const char *why) {
        lua_pushnil(l);
        lua_pushstring(l, why);
        return 2;
    };
    if (!(S.allow & MAY_MAP)) return no("not_allowed");
    const u32 name = (u32)num(l, 1, 1, 4294967295., "a name");
    art::spec s = {};
    s.shape = (int)num(l, 2, 0, 9, "0..9");
    s.fit = (int)num(l, 3, 0, 2, "0..2");
    s.rim = (int)num(l, 4, 0, 32, "0..32");
    s.rim_color = (u32)num(l, 5, 0, 0xFFFFFF, "a colour");
    const double gr = num(l, 6, -1, 0xFFFFFF, "a colour");
    s.has_ground = gr >= 0;
    s.ground = s.has_ground ? (u32)gr : 0;
    u8 *mine[2] = {};
    art::img in[2] = {};
    for (int k = 0; k < 2; k++) {
        const int a = 7 + k * 3;
        if (lua_isnoneornil(l, a)) continue;
        size_t n = 0;
        const u8 *p = (const u8 *)lua_tobuffer(l, a, &n);
        int w = (int)lua_tonumber(l, a + 1), h = (int)lua_tonumber(l, a + 2);
        if (!p && lua_tonumber(l, a + 1) > 0) p = (const u8 *)lua_tolstring(l, a, &n);
        if (!p) {
            p = mine[k] = pic_points(addr(l, a), w, h);
            n = (size_t)w * h * 4;
        }
        if (p && w > 0 && h > 0 && w <= 2048 && h <= 2048 && n == (size_t)w * h * 4) in[k] = {p, w, h};
    }
    s.mask = in[1];
    art::work *w = 0;
    u8 *out = 0;
    float scale = 1;
    const char *why = in[0].px ? 0 : "invalid_arg";
    if (!why && !((w = (art::work *)h_alloc(sizeof *w)) && (out = (u8 *)h_alloc(art::SIDE * art::SIDE * 4))))
        why = "out_of_memory";
    if (!why) why = art::bake(in[0], s, *w, out, scale);
    if (!why) why = marks_on();
    u32 slot = 0, v = 0;
    u64 print = 14695981039346656037ull;
    if (!why) {
        ras::mixin(print, out, art::SIDE * art::SIDE * 4);
        ras::mixin(print, &s.shape, 4);
        while (slot < MARK_NAMES && mm->name[slot] && mm->name[slot] != name) slot++;
        if (slot == MARK_NAMES) why = "out_of_memory";
    }
    if (!why) {
        while (v < mm->made && !(mm->of[v] == slot && mm->print[v] == print)) v++;
        if (v == mm->made) {
            const mark_row *a = mark_find(s.shape == art::BANK ? 0x8A7166BCu : 0x9386A142u),
                           *b = a && a->rec ? mark_find(*(u32 *)(a->rec + 0x5C)) : 0;
            const u64 set = 0x5649534C4D000000ull | v + 1;
            const u32 hash = 0x4D500000u | v + 1;
            const bool framed = s.shape == art::BANK || s.shape == art::SAFEHOUSE;
            if (v == MARK_MADE)
                why = "out_of_memory";
            else if (!a || !b || !b->rec)
                why = "not_found";
            else if (!(why = set_add(set, hash, out))) {
                u8 *const r[2] = {mm->first[v], mm->second[v]};
                memcpy(r[0], a->rec, REC);
                memcpy(r[1], b->rec, REC);
                for (u8 *q : r) {
                    *(u64 *)(q + 8) = set;
                    *(u32 *)(q + 0x40) = hash;
                    if (!framed) *(u32 *)(q + 0x54) = 0;
                }
                *(u32 *)(r[0] + 0x5C) = MARK_KEY + MARK_NAMES + v;
                mm->of[v] = slot;
                mm->print[v] = print;
                mm->scale[v] = scale;
                __atomic_thread_fence(__ATOMIC_SEQ_CST);
                if (mark_row *q = mark_find(MARK_KEY + MARK_NAMES + v))
                    __atomic_store_n(&q->rec, r[1], __ATOMIC_SEQ_CST);
                mm->made = v + 1;
            }
        }
    }
    if (!why) {
        mm->name[slot] = name;
        if (mark_row *q = mark_find(MARK_KEY + slot))
            __atomic_store_n(&q->rec, mm->first[v], __ATOMIC_SEQ_CST);
        else
            why = "internal";
        for (auto &z : swapped)
            if (z.key && z.to == MARK_KEY + slot)
                if (mark_row *q = mark_find(z.key)) __atomic_store_n(&q->rec, mm->first[v], __ATOMIC_SEQ_CST);
    }
    if (w) h_free(w);
    if (out) h_free(out);
    for (u8 *p : mine)
        if (p) h_free(p);
    if (why) return no(why);
    lua_pushnumber(l, MARK_KEY + slot);
    lua_pushnumber(l, mm->scale[v]);
    return 2;
}
static int l_mark_swap(lua_State *l) { // a key of the game, one of ours (0: the game's own again) -> true | false, why
    const u32 key = (u32)num(l, 1, 1, 4294967295., "a key"), to = (u32)num(l, 2, 0, 4294967295., "a key");
    auto no = [&](const char *why) {
        lua_pushboolean(l, 0);
        lua_pushstring(l, why);
        return 2;
    };
    if (!(S.allow & MAY_MAP)) return no("not_allowed");
    if (key >= MARK_KEY) return no("invalid_arg");
    if (const char *why = marks_on()) return no(why);
    u32 i = 0;
    while (i < 32 && swapped[i].key != key) i++;
    mark_row *r = mark_find(key);
    if (!to) {
        if (i == 32) return no("not_found");
        if (r) __atomic_store_n(&r->rec, swapped[i].was, __ATOMIC_SEQ_CST);
        swapped[i].key = 0;
        lua_pushboolean(l, 1);
        return 1;
    }
    const mark_row *o = to >= MARK_KEY && to < MARK_KEY + MARK_NAMES && mm->name[to - MARK_KEY] ? mark_find(to) : 0;
    if (!o) return no("not_found");
    if (!r) return no("not_supported"); // a key the game does not know would need a place in the middle of the list
    if (i == 32) {
        for (i = 0; i < 32 && swapped[i].key; i++) {
        }
        if (i == 32) return no("out_of_memory");
        swapped[i].key = key;
        swapped[i].was = r->rec;
    }
    swapped[i].to = to;
    __atomic_store_n(&r->rec, o->rec, __ATOMIC_SEQ_CST);
    lua_pushboolean(l, 1);
    return 1;
}
#include "letters.h"
#include "gfont.h"
#include "radio.h"
#include "rack.h"
#include "sell.h"
#include "setmenu.h"
#include "shop.h"
static bool owned(u8 *th);
#ifndef VM_PC
static void on_stack(void (*fn)(), u8 *top);
#endif
#include "flow.h"
#include "glass.h"
#include "bend.h"
#include "pict.h"
#include "pause.h"
#include "mrows.h"
#include "scene.h"
#pragma clang attribute pop
