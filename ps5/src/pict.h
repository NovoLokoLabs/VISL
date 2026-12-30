// A key of a single picture -> a picture of ours: for pictures a mod loaded or made (their own key) and for keys of the
// game a mod has put its picture on (picture_bind). The game asks three times before a picture is on the screen: is it
// there (0x3368C90), how big is it (0x3262162), the picture itself (0x2402F82). Included by core.cpp after marks.h.
// Those three run on the game's own threads: they only read, and a picture's memory is never given back to the game, so
// what they hand out stays good.
struct bind_t {
    volatile u64 asset, pic;
};
static bind_t binds[64];
static volatile u32 bind_n;
struct pict_out {
    u8 *tex;
    u64 size;
}; // size: two floats
static struct {
    u32 to, at;
    volatile bool done, want;
} fit[PIC_N]; // a picture that does not fill its memory (sizes go up to the next 64): the game shows whole memory, so
              // it gets one that is drawn out to fill it. to: its place + 1
static const u8 *fit_of(u32 i) { // what the game shows for picture i, 0 = not yet
    const pic_t &p = pics[i];
    if (p.su > .94f && p.sv > .94f) return p.tex;
    if (fit[i].done) return pics[fit[i].to - 1].tex;
    fit[i].want = true;
    return 0;
}
extern "C" __attribute__((used)) pict_out vm_pict_find(u64 key) {
    if ((key >> 32) != PIC_KEY >> 32) {
        const u32 n = bind_n;
        if (!n || !key) return {0, 0};
        u32 i = 0;
        while (i < n && binds[i].asset != key) i++;
        if (i == n) return {0, 0};
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        const u64 pic = binds[i].pic;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (binds[i].asset != key) return {0, 0};
        key = pic;
    }
    const pic_t *p = pic_of(key);
    if (!p) return {0, 0};
    const u8 *t = fit_of((u32)(p - pics));
    if (!t) return {0, 0};
    union {
        float f[2];
        u64 v;
    } u;
    u.f[0] = roundf(p->w * p->su);
    u.f[1] = roundf(p->h * p->sv);
    return {(u8 *)t, u.v};
}
static void fit_again(u32 i) {
    fit[i].at = 0;
    if (fit[i].done) fit[i].want = true;
} // the picture has new points
static void fit_drop(u32 i) {
    if (const u32 k = fit[i].to) {
        pics[k - 1].ok = false;
        pics[k - 1].name[0] = 0;
    }
    memset((void *)&fit[i], 0, sizeof fit[i]);
}
static void fit_tick() { // a little every frame, like the pictures themselves
    const i64 stop = now_us() + 1000;
    for (u32 i = 0; i < PIC_N; i++)
        if (fit[i].want && pics[i].ok && !mix[i].px) {
            const pic_t &p = pics[i];
            if (!fit[i].to) {
                const int k = pic_slot("#fit", p.aw, p.ah, true);
                if (k < 0) {
                    fit[i].want = false;
                    logz("no room to make a picture fit for the game");
                    continue;
                }
                fit[i].to = (u32)k + 1;
            }
            pic_t &q = pics[fit[i].to - 1];
            const u32 bw = q.w / 4, n = bw * (q.h / 4), sb = p.w / 4;
            const u8 *src = *(u8 **)(p.tex + 0x18);
            u8 *out = *(u8 **)(q.tex + 0x18);
            const int W = (int)lroundf(p.w * p.su), H = (int)lroundf(p.h * p.sv);
            for (; fit[i].at < n; fit[i].at++) {
                if (!(fit[i].at & 15) && now_us() > stop) return;
                const u32 bx = fit[i].at % bw, by = fit[i].at / bw;
                u8 b[64];
                for (u32 j = 0; j < 16; j++) {
                    float x = ((float)(bx * 4 + (j & 3)) + .5f) * W / q.w - .5f,
                          y = ((float)(by * 4 + (j >> 2)) + .5f) * H / q.h - .5f;
                    if (x < 0) x = 0;
                    if (y < 0) y = 0;
                    const int x0 = (int)x, y0 = (int)y, x1 = x0 + 1 < W ? x0 + 1 : W - 1,
                              y1 = y0 + 1 < H ? y0 + 1 : H - 1;
                    const float fx = x - x0, fy = y - y0;
                    u8 c[4][4];
                    bc_point(src, sb, x0, y0, c[0]);
                    bc_point(src, sb, x1, y0, c[1]);
                    bc_point(src, sb, x0, y1, c[2]);
                    bc_point(src, sb, x1, y1, c[3]);
                    for (int k = 0; k < 4; k++)
                        b[j * 4 + k] = (u8)((c[0][k] * (1 - fx) + c[1][k] * fx) * (1 - fy) +
                                            (c[2][k] * (1 - fx) + c[3][k] * fx) * fy + .5f);
                }
                uint64_t o[2];
                bc::block(b, o);
                memcpy(out + (size_t)bc::place(bx, by, bw) * 16, o, 16);
            }
            q.su = q.sv = 1;
            q.ok = true;
            __atomic_thread_fence(__ATOMIC_SEQ_CST);
            fit[i].want = false;
            fit[i].done = true;
        }
}
static bool pic_held(const pic_t &p) {
    return p.tex && *(volatile u16 *)(p.tex + 0x46) > p.refs;
} // the game counts who holds a picture
static int l_pict(lua_State *l) {
    // 0: pictures shall be found by the game -> state of the hooks (0 not in yet, 1 in, 2 refused); 1 key of the game,
    // picture -> true | false, why; 2 key of the game: its own again -> true | false, why; 3 picture: gone -> true |
    // false, why; 4 picture -> ready for the game? | nil: no such picture
    const int op = (int)num(l, 1, 0, 4, "0..4");
    auto no = [&](const char *why) {
        lua_pushboolean(l, 0);
        lua_pushstring(l, why);
        return 2;
    };
    if (op < 2 || op == 4) {
        if (S.allow & MAY_PICT)
            S.pict_want = 1;
        else if (op == 1)
            return no("not_allowed");
    }
    if (!op) {
        lua_pushnumber(l, S.allow & MAY_PICT ? S.pict_in : 2);
        return 1;
    }
    const u64 key = addr(l, 2);
    if (!key) return no("invalid_arg");
    if (op == 4) {
        const pic_t *p = pic_of(key);
        if (!p)
            lua_pushnil(l);
        else
            lua_pushboolean(l, fit_of((u32)(p - pics)) != 0);
        return 1;
    }
    if (op == 1) {
        const u64 pic = addr(l, 3);
        const pic_t *p = pic_of(pic);
        if (!p && pic - PIC_KEY - 1 < PIC_N && pics[pic - PIC_KEY - 1].name[0] && mix[pic - PIC_KEY - 1].px)
            p = &pics[pic - PIC_KEY - 1];
        if (!p) return no("not_found");
        if ((key >> 32) == PIC_KEY >> 32) return no("invalid_arg");
        if (S.pict_in == 2) return no("not_supported");
        if (p->ok) fit_of((u32)(p - pics));
        u32 i = 0;
        while (i < bind_n && binds[i].asset != key) i++;
        if (i == bind_n) {
            i = 0;
            while (i < bind_n && binds[i].asset) i++;
            if (i == 64) return no("out_of_memory");
        }
        binds[i].pic = pic;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        binds[i].asset = key;
        if (i == bind_n) {
            __atomic_thread_fence(__ATOMIC_SEQ_CST);
            bind_n = i + 1;
        }
        lua_pushboolean(l, 1);
        return 1;
    }
    if (op == 2) {
        for (u32 i = 0; i < bind_n; i++)
            if (binds[i].asset == key) {
                binds[i].asset = 0;
                lua_pushboolean(l, 1);
                return 1;
            }
        return no("not_found");
    }
    const u64 i = key - PIC_KEY - 1;
    if (i >= PIC_N || !pics[i].name[0] || pics[i].gone || (!pics[i].ok && !mix[i].px)) return no("not_found");
    pic_t &p = pics[i];
    if (p.name[0] == '@' || p.name[0] == '#' || !memcmp(p.name, "lib/", 4) || mix[i].live) return no("invalid_arg");
    const bool was = p.ok;
    p.ok = false;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (pic_held(p) || (fit[i].to && pic_held(pics[fit[i].to - 1]))) {
        p.ok = was;
        return no("unavailable");
    }
    for (bind_t &b : binds)
        if (b.asset && b.pic == key) b.asset = 0;
    fit_drop((u32)i);
    if (mix[i].px) {
        h_free(mix[i].px);
        mix[i].px = 0;
    }
    rf_hash[i] = 0;
    if (p.made)
        p.name[0] = 0;
    else
        p.gone = p.ok = true; // one from a file stays in memory: picture_load has it again at once
    lua_pushboolean(l, 1);
    return 1;
}
