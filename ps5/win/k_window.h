// Use VISL's per-plugin synthetic desktop, never the host's windows.
static bool kwin(H h) {
    return h == GAME_WIN || (h && hw(h) && !hw(h)->gone);
}
W(i32, GetWindowLongW, (H h, i32 i)) {
    return h == GAME_WIN ? (i == -16 ? 0x10000000 : 0) : (i32)w_GetWindowLongPtrW(h, i);
}
W(u64, GetClassLongPtrW, (H h, i32 i)) {
    hwin *w = h == GAME_WIN ? nullptr : hw(h);
    if (!w || !w->c) return 0;
    return i == -24 ? (u64)w->c->f : i == -32 ? w->c->atom : 0;
}
W(i64, CallWindowProcW, (proc_t fn, H h, u32 m, u64 a, i64 b)) {
    return fn && (u64)fn > 65535 ? fn(h, m, a, b) : w_DefWindowProcW(h, m, a, b);
}
W(H, FindWindowExW, (H parent, H after, const wc *klass, const wc *title)) {
    for (hwin *w = ws()->wins; w; w = w->next) {
        if (w->gone || w->parent != parent) continue;
        if (after) {
            if (after == w) after = nullptr;
            continue;
        }
        if (klass && (!w->c || ((u64)klass <= 65535 ? w->c->atom != (u64)klass : !n_same(klass, w->c->name)))) continue;
        if (!title || n_same(title, w->title)) return w;
    }
    return nullptr;
}
W(H, GetWindow, (H h, u32 cmd)) {
    if (!kwin(h)) return nullptr;
    auto *w = h == GAME_WIN ? nullptr : hw(h);
    if (cmd == 4) return w ? w->parent : nullptr;
    if (cmd == 5) return w_FindWindowExW(h, nullptr, nullptr, nullptr);
    H parent = w ? w->parent : nullptr;
    if (cmd == 2) return w_FindWindowExW(parent, h, nullptr, nullptr);
    H prev = nullptr;
    for (auto *x = ws()->wins; x; x = x->next)
        if (!x->gone && x->parent == parent) {
            if (!cmd) return x;
            if (cmd == 3 && x == h) return prev;
            prev = x;
        }
    return cmd == 1 ? prev : nullptr;
}
static KProp *kprop(H h, const wc *n, bool add) {
    auto s = kstate(add);
    if (!s || !n || !kwin(h)) return nullptr;
    u64 atom = (u64)n <= 65535 ? (u64)n : 0;
    KProp *slot = nullptr;
    for (auto &x : s->props) {
        if (!x.h) slot = &x;
        if (x.h == h && x.atom == atom && (atom || n_same(n, x.key))) return &x;
    }
    if (!slot || !add || (!atom && !kwcopy(slot->key, 64, n))) return nullptr;
    slot->h = h;
    slot->atom = atom;
    return slot;
}
W(H, GetPropW, (H h, const wc *n)) {
    auto p = kprop(h, n, false);
    return p ? p->value : nullptr;
}
W(i32, SetPropW, (H h, const wc *n, H v)) {
    auto p = kprop(h, n, true);
    if (!p) return kerr(87);
    p->value = v;
    return 1;
}
W(i32, GetWindowDisplayAffinity, (H h, u32 *v)) {
    if (!kwin(h) || !v) return kerr(87);
    *v = 0;
    return 1;
}
W(i32, SetWindowDisplayAffinity, (H h, u32 v)) {
    return !v && kwin(h) ? 1 : kerr(50);
}
W(H, SetThreadDpiAwarenessContext, (H v)) {
    auto s = kstate();
    if (!s || !v) return nullptr;
    H was = s->dpi;
    s->dpi = v;
    return was;
}
W(H, MonitorFromWindow, (H h, u32 flags)) {
    return (kwin(h) || flags) ? (H)1 : nullptr;
}
W(i32, GetMonitorInfoW, (H h, u32 *p)) {
    if (h != (H)1 || !p || (p[0] != 40 && p[0] != 104)) return kerr(87);
    p[1] = p[2] = p[5] = p[6] = 0;
    p[3] = p[7] = scr_w(now);
    p[4] = p[8] = scr_h(now);
    p[9] = 1;
    if (*p == 104) kwcopy((wc *)(p + 10), 32, "\\\\.\\DISPLAY1");
    return 1;
}
W(i32, GetGUIThreadInfo, (u32 id, u32 *p)) {
    if (!p || *p != 72) return kerr(87);
    H h = w_GetForegroundWindow();
    if (id && id != w_GetWindowThreadProcessId(h, nullptr)) return kerr(1444);
    memset(p + 1, 0, 68);
    H *q = (H *)(p + 2);
    q[0] = q[1] = h;
    q[2] = ws()->cap;
    return 1;
}
W(u32, GetMessageTime, ()) {
    return w_GetTickCount();
}
W(i32, EqualRect, (const KRect *a, const KRect *b)) {
    return a && b && !memcmp(a, b, sizeof *a);
}
static KRgn *krgn(H h) {
    auto s = kstate(false);
    if (s)
        for (auto &r : s->regions)
            if (&r == h && r.used) return &r;
    return nullptr;
}
static bool kempty(KRect r) {
    return r.a >= r.c || r.b >= r.d;
}
static i32 ktype(KRect r) {
    return kempty(r) ? 1 : 2;
}
W(H, CreateRectRgn, (i32 a, i32 b, i32 c, i32 d)) {
    auto s = kstate();
    if (s)
        for (auto &r : s->regions)
            if (!r.used) {
                r = {true, {a, b, c, d}, nullptr};
                return &r;
            }
    kerr(8);
    return nullptr;
}
W(i32, DeleteObjectK, (H h)) {
    auto r = krgn(h);
    if (!r) return w_DeleteObject(h);
    if (r->window) return 0;
    *r = {};
    return 1;
}
W(i32, EqualRgn, (H x, H y)) {
    auto a = krgn(x), b = krgn(y);
    return a && b && ((kempty(a->r) && kempty(b->r)) || w_EqualRect(&a->r, &b->r));
}
W(i32, CombineRgn, (H o, H x, H y, i32 op)) {
    auto t = krgn(o), a = krgn(x), b = krgn(y);
    if (!t || !a || (!b && op != 5) || op < 1 || op > 5) return kerr(87);
    KRect r = a->r;
    if (op != 5) {
        auto s = b->r;
        KRect i{r.a > s.a ? r.a : s.a, r.b > s.b ? r.b : s.b, r.c < s.c ? r.c : s.c, r.d < s.d ? r.d : s.d};
        if (op == 1)
            r = kempty(i) ? KRect{} : i;
        else if (op == 2) {
            if (kempty(r) || w_EqualRect(&i, &r))
                r = s;
            else if (kempty(s) || w_EqualRect(&i, &s)) {
            } else if ((r.a == s.a && r.c == s.c && i.b <= i.d) || (r.b == s.b && r.d == s.d && i.a <= i.c))
                r = {r.a < s.a ? r.a : s.a, r.b < s.b ? r.b : s.b, r.c > s.c ? r.c : s.c, r.d > s.d ? r.d : s.d};
            else
                return kerr(50);
        } else if (w_EqualRect(&r, &s))
            r = {};
        else if (op == 4 && kempty(i)) {
        } else
            return kerr(50);
    }
    t->r = r;
    return ktype(r);
}
W(i32, SetWindowRgn, (H h, H v, i32)) {
    auto s = kstate();
    auto p = krgn(v);
    if (!kwin(h) || !s || (v && (!p || p->window))) return kerr(87);
    for (auto &r : s->regions)
        if (r.window == h) r = {};
    if (p) p->window = h;
    return 1;
}
W(i32, GetWindowRgn, (H h, H v)) {
    auto s = kstate(false);
    auto p = krgn(v);
    if (!s || !p || !kwin(h)) return 0;
    for (auto &r : s->regions)
        if (r.window == h) {
            p->r = r.r;
            return ktype(r.r);
        }
    return 0;
}
