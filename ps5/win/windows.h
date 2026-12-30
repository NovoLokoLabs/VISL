// Windows of a mod: they exist, get their messages, and one that is filled with a picture (UpdateLayeredWindow) is
// shown on the screen by VISL. There is no mouse and no desktop on a PS5.
typedef MS i64 (*proc_t)(void *, u32, u64, i64);
struct wclass {
    wclass *next;
    proc_t f;
    wc name[64];
    u16 atom;
};
struct wmsg {
    void *h;
    u32 m, pad;
    u64 w;
    i64 l;
    u32 t;
    i32 x, y;
    u32 more;
};
struct wtimer {
    void *h;
    u64 id;
    void *fn;
    i64 due, every;
    u32 tid;
};
struct hwin {
    u32 kind, tid;
    hwin *next, *parent;
    wclass *c;
    proc_t f;
    i32 x, y, w, h;
    u32 style, ex;
    bool shown, dirty, gone;
    u8 alpha;
    u64 user, extra[8];
    wc title[64];
    u8 *px;
    i32 pw, ph;
    u32 canvas, key;
    bool has_key;
};
struct wstate {
    wclass *classes;
    hwin *wins;
    wmsg q[128];
    u32 q_tid[128], n;
    wtimer tm[16];
    i32 cx, cy, clip[4];
    void *cap, *cur, *clip_h[16];
    u32 clip_f[16], n_clip, clip_seq;
    bool clip_open, quit;
    i32 quit_code;
    u32 quit_tid;
    vise_handle_t hud;
    bool drawn;
    void *front;
};
#define G_WIN 0x57444E57
#define GAME_WIN ((void *)0x10010) /* what stands for the game's own window */
static i32 scr_w(const asi_desc *d) {
    return d->screen & 0xffff ? (i32)(d->screen & 0xffff) : 1920;
}
static i32 scr_h(const asi_desc *d) {
    return d->screen & 0xffff ? (i32)(d->screen >> 16 & 0x7fff) : 1080;
} // the screen a mod is told about
static wstate *ws() {
    if (!now->win) {
        wstate *s = (wstate *)malloc(sizeof *s);
        if (!s) end("no memory");
        memset(s, 0, sizeof *s);
        s->clip[2] = scr_w(now);
        s->clip[3] = scr_h(now);
        s->cx = s->clip[2] / 2;
        s->cy = s->clip[3] / 2;
        now->win = (u64)s;
    }
    return (wstate *)now->win;
}
static hwin *hw(void *h) {
    hwin *w = g_is<hwin>(h, G_WIN);
    if (!w) last_error = 1400;
    return w;
}
static u32 n_same(const wc *a, const wc *b) {
    for (;; a++, b++) {
        wc x = *a, y = *b;
        if (x < 128) x = (u8)low((char)x);
        if (y < 128) y = (u8)low((char)y);
        if (x != y) return 0;
        if (!x) return 1;
    }
}
static bool post(void *h, u32 m, u64 w, i64 l, u32 tid) {
    wstate *s = ws();
    if (s->n == 128) {
        last_error = 1816;
        return false;
    }
    s->q_tid[s->n] = tid;
    s->q[s->n++] = {h, m, 0, w, l, (u32)(us() / 1000), s->cx, s->cy, 0};
    return true;
}
struct want {
    wstate *s;
    u32 tid;
    void *h;
    u32 lo, hi;
};
static void clocks(wstate *s) {
    const i64 t = us();
    for (auto &k : s->tm)
        if (k.due && t >= k.due) {
            bool had = false;
            for (u32 i = 0; i < s->n; i++) had |= s->q[i].m == 0x113 && s->q[i].h == k.h && s->q[i].w == k.id;
            if (!had) post(k.h, 0x113, k.id, (i64)k.fn, k.tid);
            k.due = t + k.every;
        }
}
static bool msg_ok(const want &a, u32 i) {
    const wmsg &m = a.s->q[i];
    return a.s->q_tid[i] == a.tid && (!a.h || (a.h == (void *)-1 ? !m.h : m.h == a.h)) &&
           ((!a.lo && !a.hi) || (m.m >= a.lo && m.m <= a.hi));
}
static bool msg_there(void *p) {
    const want &a = *(want *)p;
    clocks(a.s);
    for (u32 i = 0; i < a.s->n; i++)
        if (msg_ok(a, i)) return true;
    return a.s->quit && a.s->quit_tid == a.tid;
}
static bool msg_take(const want &a, wmsg *o, bool out) {
    for (u32 i = 0; i < a.s->n; i++)
        if (msg_ok(a, i)) {
            memcpy(o, &a.s->q[i], 48);
            if (out) {
                memmove(a.s->q + i, a.s->q + i + 1, (a.s->n - i - 1) * sizeof(wmsg));
                memmove(a.s->q_tid + i, a.s->q_tid + i + 1, (a.s->n - i - 1) * 4);
                a.s->n--;
            }
            return true;
        }
    if (a.s->quit && a.s->quit_tid == a.tid) {
        memset(o, 0, 48);
        o->m = 0x12;
        o->w = (u32)a.s->quit_code;
        if (out) a.s->quit = false;
        return true;
    }
    return false;
}
static i64 call_win(hwin *w, u32 m, u64 a, i64 b) {
    return w->f ? w->f(w, m, a, b) : 0;
}
// shown once a frame, over the game and under nothing: 1920 x 1080 points of a window (or the size the mod is told) are
// the whole screen
static void hud_windows(void *u, const vise_draw_api_v1 *D) {
    asi_desc *d = (asi_desc *)u;
    wstate *s = (wstate *)d->win;
    if (!s || d->dead) return;
    const float kx = D->viewport_width / scr_w(d), ky = D->viewport_height / scr_h(d);
    for (hwin *w = s->wins; w; w = w->next) {
        if (!w->px && !w->canvas) continue;
        if (!w->canvas) {
            w->canvas = D->create_canvas(D->ctx, w->pw, w->ph);
            w->dirty = true;
            if (!w->canvas && !(d->told >> 19 & 1)) {
                d->told |= 1u << 19;
                host(d)->log(host(d)->ctx, VISE_LOG_WARN, {"no room to show another window of it", 36});
            }
        }
        if (!w->canvas) continue;
        if (w->dirty && w->px && D->update_canvas(D->ctx, w->canvas, w->px, (size_t)w->pw * w->ph * 4, w->pw * 4)) {
            w->dirty = false;
            if ((u64)w->pw * w->ph > 0x40000) {
                free(w->px);
                w->px = 0;
            }
        } // a big window: the game has its picture now, no second copy
        if (!w->shown || w->gone) continue;
        i32 x = w->x, y = w->y;
        D->draw_canvas(D->ctx, w->canvas, x * kx, y * ky, w->pw * kx, w->ph * ky, 1, 1, 1, w->alpha / 255.f);
        s->drawn = true;
    }
}
static u32 dead_canvas[8];
static asi_desc *dead_of[8];
static void hud_all(void *u, const vise_draw_api_v1 *D) {
    for (int i = 0; i < 8; i++)
        if (dead_canvas[i] && dead_of[i] == u) {
            D->destroy_canvas(D->ctx, dead_canvas[i]);
            dead_canvas[i] = 0;
        }
    hud_windows(u, D);
}
static void canvas_drop(hwin *w) {
    if (w->canvas)
        for (int i = 0; i < 8; i++)
            if (!dead_canvas[i]) {
                dead_canvas[i] = w->canvas;
                dead_of[i] = now;
                break;
            }
    w->canvas = 0;
}
// one row, 4 points at a time: blue first and its colours times its see-through -> red first and full colours
static float per_a[256];
static i32 points(u8 *o, const u8 *p, i32 n, bool alpha) {
    const __m128i turn = _mm_setr_epi8(2, 1, 0, 3, 6, 5, 4, 7, 10, 9, 8, 11, 14, 13, 12, 15),
                  am = _mm_set1_epi32((int)0xFF000000), z = _mm_setzero_si128();
    i32 x = 0;
    if (!per_a[255])
        for (int a = 1; a < 256; a++) per_a[a] = 255.f / a + 1e-5f;
    for (; x + 4 <= n; x += 4, o += 16, p += 16) {
        __m128i v = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)p), turn);
        if (!alpha) {
            _mm_storeu_si128((__m128i *)o, _mm_or_si128(v, am));
            continue;
        }
        const __m128i a = _mm_and_si128(v, am);
        if (_mm_movemask_epi8(_mm_or_si128(_mm_cmpeq_epi32(a, am), _mm_cmpeq_epi32(a, z))) != 0xFFFF) {
            __m128i t[4], w = v;
            for (int i = 0; i < 4; i++, w = _mm_srli_si128(w, 4)) {
                const u32 k = p[i * 4 + 3];
                t[i] = k && k < 255
                           ? _mm_cvttps_epi32(_mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtepu8_epi32(w)), _mm_set1_ps(per_a[k])))
                           : _mm_cvtepu8_epi32(w);
            }
            v = _mm_or_si128(
                _mm_andnot_si128(am, _mm_packus_epi16(_mm_packs_epi32(t[0], t[1]), _mm_packs_epi32(t[2], t[3]))), a);
        }
        _mm_storeu_si128((__m128i *)o, v);
    }
    return x;
}
static bool layer(hwin *w, const i32 *at, const i32 *sz, void *dc, const i32 *from, u32 key, const u8 *bl, u32 fl) {
    if (at) {
        w->x = at[0];
        w->y = at[1];
    }
    if (sz) {
        w->w = sz[0];
        w->h = sz[1];
    }
    if (bl) w->alpha = fl & 2 ? bl[2] : 255;
    if (!dc) return true;
    gdc *c = g_is<gdc>(dc, G_DC);
    if (!c || !c->sel) {
        last_error = 6;
        return false;
    }
    const gdib *s = c->sel;
    const i32 W_ = w->w, H_ = w->h, fx = from ? from[0] : 0, fy = from ? from[1] : 0;
    if (W_ < 1 || H_ < 1 || fx < 0 || fy < 0 || fx + W_ > s->w || fy + H_ > s->h) {
        last_error = 87;
        return false;
    }
    if (!w->px || w->pw != W_ || w->ph != H_) {
        free(w->px);
        if (w->pw != W_ || w->ph != H_) canvas_drop(w);
        w->px = (u8 *)malloc((size_t)W_ * H_ * 4);
        if (!w->px) {
            last_error = 8;
            return false;
        }
        w->pw = W_;
        w->ph = H_;
    }
    const bool alpha = fl & 2 && bl && bl[3] & 1 && s->bits == 32;
    for (i32 y = 0; y < H_; y++) {
        const i32 sy = s->up ? s->h - 1 - (fy + y) : fy + y;
        const u8 *p = s->px + (i64)sy * s->stride + fx * (s->bits / 8);
        u8 *o = w->px + (size_t)y * W_ * 4;
        i32 x = 0;
        if (s->bits == 32 && !(fl & 1)) {
            x = points(o, p, W_, alpha);
            p += x * 4;
            o += x * 4;
        }
        for (; x < W_; x++, p += s->bits / 8, o += 4) {
            u32 r = p[2], g = p[1], b = p[0], a = alpha ? p[3] : 255;
            if (alpha && a && a < 255) {
                r = r * 255 / a;
                g = g * 255 / a;
                b = b * 255 / a;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
            }
            if (fl & 1 && (r | g << 8 | b << 16) == (key & 0xFFFFFF)) a = 0;
            o[0] = (u8)r;
            o[1] = (u8)g;
            o[2] = (u8)b;
            o[3] = (u8)a;
        }
    }
    w->dirty = true;
    wstate *q = ws();
    if (!q->hud.id && host(now)->register_hud(host(now)->ctx, hud_all, now, &q->hud) != VISE_OK)
        once(19, "its window cannot be shown");
    return true;
}
#define W(t, n, a) static MS t w_##n a
W(u16, RegisterClassW, (const u64 *c)) {
    wstate *s = ws();
    const wc *n = (const wc *)c[8];
    if (!n || (u64)n < 0x10000) {
        last_error = 87;
        return 0;
    }
    for (wclass *k = s->classes; k; k = k->next)
        if (n_same(k->name, n)) {
            last_error = 1410;
            return 0;
        }
    static u16 atoms = 0xC100;
    wclass *k = (wclass *)malloc(sizeof *k);
    if (!k) return 0;
    memset(k, 0, sizeof *k);
    k->f = (proc_t)c[1];
    for (u32 i = 0; i < 63 && n[i]; i++) k->name[i] = n[i];
    k->atom = atoms++;
    k->next = s->classes;
    s->classes = k;
    return k->atom;
}
W(u16, RegisterClassExW, (const u64 *c)) {
    u64 q[9] = {};
    q[1] = c[1];
    q[8] = c[8];
    return w_RegisterClassW(q);
} // WNDCLASSEXW { size+style, proc, .., name at 64 }
W(i64, DefWindowProcW, (void *h, u32 m, u64 a, i64 b));
W(void *, CreateWindowExW,
  (u32 ex, const wc *cn, const wc *t, u32 st, i32 x, i32 y, i32 w, i32 h, void *par, void *menu, void *inst,
   void *arg)) {
    wstate *s = ws();
    wclass *c = s->classes;
    while (c && !((u64)cn < 0x10000 ? c->atom == (u16)(u64)cn : n_same(c->name, cn))) c = c->next;
    if (!c) {
        last_error = 1407;
        return 0;
    }
    hwin *q = g_new<hwin>(G_WIN);
    if (!q) return 0;
    const i32 D = (i32)0x80000000;
    if (x == D) x = y = 0;
    if (w == D) {
        w = scr_w(now);
        h = scr_h(now);
    }
    q->c = c;
    q->f = c->f;
    q->x = x;
    q->y = y;
    q->w = w;
    q->h = h;
    q->style = st;
    q->ex = ex;
    q->tid = my_id();
    q->alpha = 255;
    for (u32 i = 0; t && i < 63 && t[i]; i++) q->title[i] = t[i];
    hwin **p = &s->wins;
    while (*p) p = &(*p)->next;
    *p = q;
    struct {
        void *arg, *inst, *menu, *par;
        i32 h, w, y, x, st, pad;
        const wc *t, *c;
        u32 ex;
    } cs = {arg, inst, menu, par, h, w, y, x, (i32)st, 0, t, cn, ex};
    if (!call_win(q, 0x81, 0, (i64)&cs) || call_win(q, 1, 0, (i64)&cs) == -1) {
        q->gone = true;
        for (p = &s->wins; *p; p = &(*p)->next)
            if (*p == q) {
                *p = q->next;
                break;
            }
        g_del<hwin>(q, G_WIN);
        return 0;
    }
    if (st & 0x10000000) {
        q->shown = true;
        call_win(q, 0x18, 1, 0);
    }
    return q;
}
W(i32, DestroyWindow, (void *h)) {
    hwin *w = hw(h);
    if (!w || w->gone) return 0;
    w->gone = true;
    w->shown = false;
    call_win(w, 2, 0, 0);
    call_win(w, 0x82, 0, 0);
    wstate *s = ws();
    for (hwin **p = &s->wins; *p; p = &(*p)->next)
        if (*p == w) {
            *p = w->next;
            break;
        }
    for (u32 i = 0; i < s->n;)
        if (s->q[i].h == h) {
            memmove(s->q + i, s->q + i + 1, (s->n - i - 1) * sizeof(wmsg));
            memmove(s->q_tid + i, s->q_tid + i + 1, (s->n - i - 1) * 4);
            s->n--;
        } else
            i++;
    for (auto &t : s->tm)
        if (t.h == h) t.due = 0;
    if (s->cap == h) s->cap = 0;
    canvas_drop(w);
    free(w->px);
    g_del<hwin>(w, G_WIN);
    return 1;
}
W(i64, DefWindowProcW, (void *h, u32 m, u64 a, i64 b)) {
    if (m == 0x81 || m == 0x14) return 1;
    if (m == 0x84) return 1;
    if (m == 0x10) w_DestroyWindow(h);
    return 0;
}
W(i32, ShowWindow, (void *h, i32 c)) {
    hwin *w = hw(h);
    if (!w) return 0;
    const bool was = w->shown, on_ = c != 0;
    if (was != on_) {
        w->shown = on_;
        if (on_)
            w->style |= 0x10000000;
        else
            w->style &= ~0x10000000u;
        call_win(w, 0x18, on_, 0);
    }
    return was;
}
W(i32, SetWindowPos, (void *h, void *, i32 x, i32 y, i32 cx, i32 cy, u32 fl)) {
    hwin *w = hw(h);
    if (!w) return h == GAME_WIN ? 0 : 0;
    const bool mv = !(fl & 2) && (x != w->x || y != w->y), sz = !(fl & 1) && (cx != w->w || cy != w->h);
    if (mv) {
        w->x = x;
        w->y = y;
    }
    if (sz) {
        w->w = cx;
        w->h = cy;
    }
    if (fl & 0x40) w_ShowWindow(h, 5);
    if (fl & 0x80) w_ShowWindow(h, 0);
    if (mv) call_win(w, 3, 0, (u32)(w->x & 0xFFFF) | (u32)w->y << 16);
    if (sz) call_win(w, 5, 0, (u32)(w->w & 0xFFFF) | (u32)w->h << 16);
    return 1;
}
W(i32, GetWindowRect, (void *h, i32 *r)) {
    if (h == GAME_WIN) {
        r[0] = r[1] = 0;
        r[2] = scr_w(now);
        r[3] = scr_h(now);
        return 1;
    }
    hwin *w = hw(h);
    if (!w) return 0;
    r[0] = w->x;
    r[1] = w->y;
    r[2] = w->x + w->w;
    r[3] = w->y + w->h;
    return 1;
}
W(i32, GetClientRect, (void *h, i32 *r)) {
    if (!w_GetWindowRect(h, r)) return 0;
    r[2] -= r[0];
    r[3] -= r[1];
    r[0] = r[1] = 0;
    return 1;
}
W(i32, ClientToScreen, (void *h, i32 *p)) {
    i32 r[4];
    if (!w_GetWindowRect(h, r)) return 0;
    p[0] += r[0];
    p[1] += r[1];
    return 1;
}
W(i32, ScreenToClient, (void *h, i32 *p)) {
    i32 r[4];
    if (!w_GetWindowRect(h, r)) return 0;
    p[0] -= r[0];
    p[1] -= r[1];
    return 1;
}
W(i32, IsWindow, (void *h)) {
    return h == GAME_WIN || g_is<hwin>(h, G_WIN);
}
W(i32, IsWindowVisible, (void *h)) {
    hwin *w = g_is<hwin>(h, G_WIN);
    return h == GAME_WIN || (w && w->shown);
}
W(i32, IsIconic, (void *)) {
    return 0;
} // the window in front: the game's, or the mod's own one it asked for, as long as that is shown
W(void *, GetForegroundWindow, ()) {
    wstate *s = ws();
    hwin *w = s->front ? g_is<hwin>(s->front, G_WIN) : 0;
    if (!w || !w->shown || w->gone) s->front = 0;
    return s->front ? s->front : GAME_WIN;
}
W(i32, SetForegroundWindow, (void *h)) {
    wstate *s = ws();
    void *was = w_GetForegroundWindow();
    if (h == was) return 1;
    hwin *w = 0;
    if (h != GAME_WIN && (!(w = hw(h)) || !w->shown)) return 0;
    hwin *o = was == GAME_WIN ? 0 : (hwin *)was;
    s->front = w;
    if (o) {
        post(o, 6, 0, (i64)h, o->tid);
        post(o, 8, (u64)h, 0, o->tid);
    }
    if (w) {
        post(w, 6, 1, (i64)was, w->tid);
        post(w, 7, (u64)was, 0, w->tid);
    }
    return 1;
}
W(i32, GetClassNameW, (void *h, wc *o, i32 n)) {
    if (n < 1) return 0;
    hwin *w = 0;
    if (h != GAME_WIN && !(w = hw(h))) return 0;
    const wc G[] = {'V', 'I', 'S', 'L', ' ', 'g', 'a', 'm', 'e', 0};
    const wc *s = w ? w->c->name : G;
    i32 i = 0;
    while (i < n - 1 && s[i]) {
        o[i] = s[i];
        i++;
    }
    o[i] = 0;
    return i;
}
W(u32, GetWindowThreadProcessId, (void *h, u32 *pid)) {
    hwin *w = 0;
    if (h != GAME_WIN && !(w = hw(h))) return 0;
    if (pid) *pid = 4242;
    return w ? w->tid : 4243;
}
W(i32, EnumWindows, (MS i32(*f)(void *, i64), i64 a)) {
    void *l[33];
    u32 n = 0;
    for (hwin *w = ws()->wins; w && n < 32; w = w->next) l[n++] = w;
    l[n++] = GAME_WIN;
    for (u32 i = 0; i < n; i++)
        if (w_IsWindow(l[i]) && !f(l[i], a)) return 0;
    return 1;
}
W(i32, SetLayeredWindowAttributes, (void *h, u32 key, u8 a, u32 fl)) {
    hwin *w = hw(h);
    if (!w) return 0;
    if (fl & 2) w->alpha = a;
    if (fl & 1) {
        w->key = key;
        w->has_key = true;
    }
    return 1;
}
W(i32, UpdateLayeredWindow,
  (void *h, void *, const i32 *at, const i32 *sz, void *dc, const i32 *from, u32 key, const u8 *bl, u32 fl)) {
    hwin *w = hw(h);
    return w && layer(w, at, sz, dc, from, key, bl, fl);
}
W(i32, UpdateLayeredWindowIndirect, (void *h, const u64 *i)) {
    hwin *w = hw(h);
    return w && layer(w, (const i32 *)i[2], (const i32 *)i[3], (void *)i[4], (const i32 *)i[5], (u32)i[6],
                      (const u8 *)i[7], (u32)i[8]);
}
W(i32, PrintWindow, (void *h, void *dc, u32)) {
    hwin *w = g_is<hwin>(h, G_WIN);
    gdc *c = g_is<gdc>(dc, G_DC);
    if (!w) {
        once(20, "it wants a picture of the game's own window: not possible");
        return 0;
    }
    if (!w->px || !c || !c->sel || c->sel->bits != 32) return 0;
    gdib *s = c->sel;
    for (i32 y = 0; y < s->h && y < w->ph; y++)
        for (i32 x = 0; x < s->w && x < w->pw; x++) {
            const u8 *p = w->px + ((size_t)y * w->pw + x) * 4;
            u8 *o = s->px + (i64)(s->up ? s->h - 1 - y : y) * s->stride + x * 4;
            o[0] = (u8)(p[2] * p[3] / 255);
            o[1] = (u8)(p[1] * p[3] / 255);
            o[2] = (u8)(p[0] * p[3] / 255);
            o[3] = p[3];
        }
    return 1;
}
W(i32, GetSystemMetrics, (i32 i)) {
    return i == 0 || i == 16 || i == 78 ? scr_w(now) : i == 1 || i == 17 || i == 79 ? scr_h(now) : i == 80 ? 1 : 0;
}
W(i32, PostMessageW, (void *h, u32 m, u64 a, i64 b)) {
    u32 t = my_id();
    if (h) {
        hwin *w = hw(h);
        if (!w) return 0;
        t = w->tid;
    }
    return post(h, m, a, b, t);
}
W(i32, PostThreadMessageW, (u32 t, u32 m, u64 a, i64 b)) {
    return post(0, m, a, b, t);
}
W(i64, SendMessageW, (void *h, u32 m, u64 a, i64 b)) {
    hwin *w = hw(h);
    return w ? call_win(w, m, a, b) : 0;
}
W(void, PostQuitMessage, (i32 c)) {
    wstate *s = ws();
    s->quit = true;
    s->quit_code = c;
    s->quit_tid = my_id();
}
W(i32, PeekMessageW, (wmsg * o, void *h, u32 lo, u32 hi, u32 fl)) {
    breath();
    want a = {ws(), my_id(), h, lo, hi};
    return msg_there(&a) && msg_take(a, o, fl & 1);
}
W(i32, GetMessageW, (wmsg * o, void *h, u32 lo, u32 hi)) {
    want a = {ws(), my_id(), h, lo, hi};
    block(msg_there, &a, -1);
    if (!msg_take(a, o, true)) return -1;
    return o->m != 0x12;
}
W(i64, DispatchMessageW, (const wmsg *m)) {
    if (m->m == 0x113 && m->l) {
        ((MS void (*)(void *, u32, u64, u32))m->l)(m->h, 0x113, m->w, m->t);
        return 0;
    }
    hwin *w = g_is<hwin>(m->h, G_WIN);
    return w ? call_win(w, m->m, m->w, m->l) : 0;
}
struct both {
    on_wait w;
    wait_as a;
    want m;
    bool any;
};
static bool both_ok(void *p) {
    both &b = *(both *)p;
    if (b.w.n && wait_ok(&b.a)) return true;
    return b.any = msg_there(&b.m);
}
W(u32, MsgWaitForMultipleObjectsEx, (u32 n, const H *h, u32 ms, u32, u32 fl)) {
    both b;
    b.w.n = n;
    b.w.all = fl & 1;
    b.w.which = 0;
    b.any = false;
    if (n > 63) {
        last_error = 87;
        return ~0u;
    }
    for (u32 i = 0; i < n; i++)
        if (!(b.w.e[i] = evn(h[i]))) {
            last_error = 6;
            return ~0u;
        }
    b.a = {&b.w, my_id()};
    b.m = {ws(), my_id(), 0, 0, 0};
    if (!ms ? !both_ok(&b) : !block(both_ok, &b, ms == ~0u ? -1 : (i64)ms * 1000)) return 0x102;
    if (b.any) return n;
    if (b.w.all)
        for (u32 i = 0; i < n; i++) taken(b.w.e[i]);
    else
        taken(b.w.e[b.w.which]);
    return b.w.which;
}
W(u32, MsgWaitForMultipleObjects, (u32 n, const H *h, i32 all, u32 ms, u32 mask)) {
    return w_MsgWaitForMultipleObjectsEx(n, h, ms, mask, all ? 1 : 0);
}
W(u64, SetTimer, (void *h, u64 id, u32 ms, void *f)) {
    static u64 ids = 100;
    wstate *s = ws();
    if (h && !hw(h)) return 0;
    if (!h) id = ++ids;
    wtimer *t = 0;
    for (auto &k : s->tm)
        if (k.due && k.h == h && k.id == id) t = &k;
    if (!t)
        for (auto &k : s->tm)
            if (!k.due) {
                t = &k;
                break;
            }
    if (!t) return 0;
    const i64 e = (ms < 10 ? 10 : ms) * 1000ll;
    *t = {h, id, f, us() + e, e, h ? ((hwin *)h)->tid : my_id()};
    return id ? id : 1;
}
W(i32, KillTimer, (void *h, u64 id)) {
    for (auto &k : ws()->tm)
        if (k.due && k.h == h && k.id == id) {
            k.due = 0;
            return 1;
        }
    return 0;
}
W(i64, SetWindowLongPtrW, (void *h, i32 i, i64 v)) {
    hwin *w = hw(h);
    if (!w) return 0;
    last_error = 0;
    i64 was = 0;
    auto sw = [&](auto &x) {
        was = (i64)x;
        x = (__typeof__(x + 0))v;
    };
    if (i == -21)
        sw(w->user);
    else if (i == -4) {
        was = (i64)w->f;
        w->f = (proc_t)v;
    } else if (i == -16)
        sw(w->style);
    else if (i == -20)
        sw(w->ex);
    else if (i >= 0 && i < 64 && !(i & 7))
        sw(w->extra[i / 8]);
    else
        last_error = 1413;
    return was;
}
W(i64, GetWindowLongPtrW, (void *h, i32 i)) {
    hwin *w = hw(h);
    if (!w) return 0;
    return i == -21                       ? (i64)w->user
           : i == -4                      ? (i64)w->f
           : i == -16                     ? w->style
           : i == -20                     ? w->ex
           : i >= 0 && i < 64 && !(i & 7) ? (i64)w->extra[i / 8]
                                          : 0;
}
// there is no mouse: its place is where the mod puts it, and no message of it ever comes
W(i32, GetCursorPos, (i32 * p)) {
    wstate *s = ws();
    p[0] = s->cx;
    p[1] = s->cy;
    return 1;
}
W(i32, SetCursorPos, (i32 x, i32 y)) {
    wstate *s = ws();
    const i32 *c = s->clip;
    s->cx = x < c[0] ? c[0] : x >= c[2] ? c[2] - 1 : x;
    s->cy = y < c[1] ? c[1] : y >= c[3] ? c[3] - 1 : y;
    return 1;
}
W(i32, ClipCursor, (const i32 *r)) {
    wstate *s = ws();
    const i32 all[4] = {0, 0, scr_w(now), scr_h(now)};
    memcpy(s->clip, r ? r : all, 16);
    return w_SetCursorPos(s->cx, s->cy);
}
W(i32, GetClipCursor, (i32 * r)) {
    memcpy(r, ws()->clip, 16);
    return 1;
}
W(void *, LoadCursorW, (void *, const wc *n)) {
    return (u64)n < 0x10000 ? (void *)(0x20000 + (u64)n) : 0;
}
W(void *, SetCursor, (void *c)) {
    wstate *s = ws();
    void *was = s->cur;
    s->cur = c;
    return was;
}
W(void *, GetCapture, ()) {
    return ws()->cap;
}
W(void *, SetCapture, (void *h)) {
    wstate *s = ws();
    if (!hw(h)) return 0;
    void *was = s->cap;
    s->cap = h;
    return was;
}
W(i32, ReleaseCapture, ()) {
    ws()->cap = 0;
    return 1;
}
// the clipboard is the mod's own
W(i32, OpenClipboard, (void *)) {
    wstate *s = ws();
    if (s->clip_open) {
        last_error = 5;
        return 0;
    }
    s->clip_open = true;
    return 1;
}
W(i32, CloseClipboard, ()) {
    wstate *s = ws();
    if (!s->clip_open) {
        last_error = 1418;
        return 0;
    }
    s->clip_open = false;
    return 1;
}
W(i32, EmptyClipboard, ()) {
    wstate *s = ws();
    if (!s->clip_open) {
        last_error = 1418;
        return 0;
    }
    for (u32 i = 0; i < s->n_clip; i++) put(s->clip_h[i]);
    s->n_clip = 0;
    return 1;
}
W(void *, SetClipboardData, (u32 f, void *h)) {
    wstate *s = ws();
    if (!s->clip_open || !h) {
        last_error = 1418;
        return 0;
    }
    for (u32 i = 0; i < s->n_clip; i++)
        if (s->clip_f[i] == f) {
            if (s->clip_h[i] != h) put(s->clip_h[i]);
            s->clip_h[i] = h;
            return h;
        }
    if (s->n_clip == 16) return 0;
    s->clip_f[s->n_clip] = f;
    s->clip_h[s->n_clip++] = h;
    return h;
}
W(void *, GetClipboardData, (u32 f)) {
    wstate *s = ws();
    if (!s->clip_open) {
        last_error = 1418;
        return 0;
    }
    for (u32 i = 0; i < s->n_clip; i++)
        if (s->clip_f[i] == f) return s->clip_h[i];
    return 0;
}
W(i32, IsClipboardFormatAvailable, (u32 f)) {
    wstate *s = ws();
    for (u32 i = 0; i < s->n_clip; i++)
        if (s->clip_f[i] == f) return 1;
    return 0;
}
#undef W
static bool big_window(asi_desc *d) {
    wstate *s = (wstate *)d->win;
    if (s)
        for (hwin *w = s->wins; w; w = w->next)
            if (w->shown && !w->gone && w->alpha > 1 && w->px && w->pw * w->ph > 0x40000) return true;
    return false;
}
static void windows_gone(asi_desc *d) {
    wstate *s = (wstate *)d->win;
    if (!s) return;
    for (int i = 0; i < 8; i++)
        if (dead_of[i] == d) dead_canvas[i] = 0;
    for (hwin *w = s->wins, *n; w; w = n) {
        n = w->next;
        free(w->px);
        g_del<hwin>(w, G_WIN);
    }
    for (wclass *c = s->classes, *n; c; c = n) {
        n = c->next;
        free(c);
    }
    free(s);
    d->win = 0;
}
