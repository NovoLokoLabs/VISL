// ViceHook's drawing, pictures, events and menus, included by vh.h. What a script draws is written down and shown by
// VISL's drawing function in the same or the next picture; places are 0..1 of the screen, colours 0xRRGGBBAA.
static void vh_hud(void *u, const vise_draw_api_v1 *H);
static vmod *vdrawn() {
    vmod *m = vs();
    if (!m->hud) {
        vise_handle_t h;
        m->hud = true;
        if (host(now)->register_hud(host(now)->ctx, vh_hud, now, &h) != VISE_OK)
            once(25, "it cannot draw: no more places for it");
    }
    return m;
}
static vlist *vtarget(vmod *m) {
    return m->rec ? m->layer[m->rec - 1] : &m->list;
}
static vdraw *vcmd(u8 k, const void *more = 0, u32 n = 0) {
    vmod *m = vdrawn();
    vlist *l = vtarget(m);
    if (!l || l->n >= 8192 || l->tn + n > 1u << 20) return 0;
    if (l->n == l->cap) {
        const u32 c = l->cap ? l->cap * 2 : 32;
        vdraw *q = (vdraw *)malloc(c * sizeof *q);
        if (!q) return 0;
        if (l->v) {
            memcpy(q, l->v, l->n * sizeof *q);
            free(l->v);
        }
        l->v = q;
        l->cap = c;
    }
    if (n && l->tn + n > l->tcap) {
        const u32 c = (l->tn + n) * 2 + 64;
        u8 *q = (u8 *)malloc(c);
        if (!q) return 0;
        if (l->t) {
            memcpy(q, l->t, l->tn);
            free(l->t);
        }
        l->t = q;
        l->tcap = c;
    }
    vdraw *d = &l->v[l->n++];
    memset(d, 0, sizeof *d);
    d->k = k;
    if (n) {
        d->at = l->tn;
        d->n = n;
        memcpy(l->t + l->tn, more, n);
        l->tn = (l->tn + n + 3) & ~3u;
        if (l->tn > l->tcap) l->tn = l->tcap;
    }
    return d;
}
static void vlist_end(vlist *l) {
    if (l->v) free(l->v);
    if (l->t) free(l->t);
    memset(l, 0, sizeof *l);
}
#define BOX(d) d->x = x, d->y = y, d->w = w, d->h = h
static bool box_ok(float x, float y, float w, float h) {
    return fin(x) && fin(y) && fin(w) && fin(h);
}
W(void, drawRect, (float x, float y, float w, float h, u32 c)) {
    if (!box_ok(x, y, w, h) || !(c & 255)) return;
    if (vdraw *d = vcmd(V_RECT)) BOX(d), d->c0 = c;
}
static void vtext(const char *s, float x, float y, float size, u32 c, i32 al, i32 font) {
    if (!s || !*s || !fin(x) || !fin(y) || !fin(size) || size <= 0 || !(c & 255)) return;
    const size_t n = len(s);
    if (vdraw *d = vcmd(V_TEXT, s, n < 8192 ? (u32)n : 8192))
        d->x = x, d->y = y, d->h = size, d->c0 = c, d->al = al == 1 || al == 2 ? (u8)al : 0, d->font = (u8)font;
}
W(void, drawText, (const char *s, float x, float y, float z, u32 c, i32 al)) {
    vtext(s, x, y, z, c, al, 0);
}
W(void, drawTextFont, (const char *s, float x, float y, float z, u32 c, i32 al, i32 f)) {
    vtext(s, x, y, z, c, al, f);
}
W(void, drawLine, (float x, float y, float x2, float y2, float w, u32 c)) {
    if (!box_ok(x, y, x2, y2) || !fin(w) || w <= 0) return;
    if (vdraw *d = vcmd(V_LINE)) d->x = x, d->y = y, d->w = x2, d->h = y2, d->a = w, d->c0 = c;
}
W(void, drawPoly, (const float *p, i32 n, u32 c)) {
    if (!p || n < 3 || n > 64) return;
    for (i32 i = 0; i < n * 2; i++)
        if (!fin(p[i])) return;
    if (vdraw *d = vcmd(V_POLY, p, (u32)n * 8)) d->c0 = c;
}
W(void, drawGradient, (float x, float y, float w, float h, u32 a, u32 b, i32 across, float r, float line)) {
    if (!box_ok(x, y, w, h)) return;
    if (vdraw *d = vcmd(V_FADE))
        BOX(d), d->c0 = a, d->c1 = b, d->al = across != 0, d->a = fin(r) ? r : 0, d->b = fin(line) ? line : 0;
}
W(void, drawBlur, (float x, float y, float w, float h, float z, u32 c)) {
    if (fin(z) && z >= 0 && w > 0 && h > 0) w_drawRect(x, y, w, h, c);
} // as VISE: only the colour
W(void, clipBegin, (float x, float y, float w, float h)) {
    if (vdraw *d = box_ok(x, y, w, h) ? vcmd(V_CLIP) : 0) BOX(d);
}
W(void, clipEnd, ()) {
    vcmd(V_UNCLIP);
}
W(void, beginMask, (const u8 *a, i32 w, i32 h)) {
    if (!a || w < 1 || h < 1 || w > 512 || h > 512) return;
    if (vdraw *d = vcmd(V_MASK, a, (u32)(w * h))) d->al = 0, d->c0 = w, d->c1 = h;
}
W(void, endMask, ()) {
    vcmd(V_UNMASK);
}
// ---- layers: a list of drawings that is kept
static void layer_done() {
    vs()->rec = 0;
}
W(i32, layerBegin, (i32 n)) {
    vmod *m = vs();
    if (m->rec || n < 0 || n > V_LAYERS) return -1;
    if (!n) {
        while (n < V_LAYERS && m->layer[n]) n++;
        if (n == V_LAYERS || !(m->layer[n] = (vlist *)malloc(sizeof(vlist)))) return -1;
        memset(m->layer[n], 0, sizeof(vlist));
        n++;
    }
    vlist *l = m->layer[n - 1];
    if (!l) return -1;
    l->n = l->tn = 0;
    m->rec = n;
    return n;
}
W(void, layerEnd, ()) {
    layer_done();
}
W(void, layerDraw, (i32 n, float x, float y)) {
    vmod *m = vs();
    if (n < 1 || n > V_LAYERS || !fin(x) || !fin(y) || m->rec == (u32)n || !m->layer[n - 1]) return;
    if (vdraw *d = vcmd(V_LAYER)) d->id = n, d->x = x, d->y = y;
}
W(void, layerFree, (i32 n)) {
    vmod *m = vs();
    if (n < 1 || n > V_LAYERS || !m->layer[n - 1]) return;
    if (m->rec == (u32)n) m->rec = 0;
    if (m->phone == (u32)n) m->phone = 0;
    vlist_end(m->layer[n - 1]);
    free(m->layer[n - 1]);
    m->layer[n - 1] = 0;
}
W(i32, phoneScreenShow, (i32 n)) {
    vmod *m = vdrawn();
    if (n < 0 || n > V_LAYERS || (n && !m->layer[n - 1])) return 0;
    const vh_cell c = cell(n);
    if (!ask("phoneScreenShow", &c, 1)) return 0;
    m->phone = n;
    return 1;
}
// ---- letters: the ones VISL has, plain or bold, whatever font is asked for
static i32 vface(vmod *m, i32 f) {
    return f >= 64 && f - 64 < (i32)m->fonts ? m->font[f - 64] : f < 3;
}
static float vwide(const char *s, size_t n, float px, i32 face) {
    float w = 0;
    for (size_t i = 0; i < n;) {
        u32 c = (u8)s[i++];
        if (c >= 0xC0) {
            int k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3F >> k;
            while (k-- && i < n) c = c << 6 | (s[i++] & 63);
        }
        visl_glyph g;
        w += visl_letter && visl_letter(face, c, px, &g) ? g.adv : px * 0.5f;
    }
    return w;
}
static float vpx(float size) {
    const float p = size * 1080;
    return p < 6 ? 6 : p > 400 ? 400 : p;
}
W(float, getTextWidthFont, (const char *s, float z, i32 f)) {
    if (!s || !fin(z) || z <= 0) return 0;
    vmod *m = vdrawn();
    float most = 0;
    for (;;) {
        const char *e = s;
        while (*e && *e != '\n') e++;
        most = mx(most, vwide(s, e - s, vpx(z), vface(m, f)));
        if (!*e) break;
        s = e + 1;
    }
    return most / 1920;
}
W(float, getTextWidth, (const char *s, float z)) {
    return w_getTextWidthFont(s, z, 0);
}
W(float, getTextHeight, (const char *s, float z, i32)) {
    if (!s || !*s || !fin(z) || z <= 0) return 0;
    u32 n = 1;
    for (; *s; s++) n += *s == '\n';
    return n * vpx(z) * 1.33f / 1080;
}
W(i32, createFont, (const char *s, i32 w, i32 slant)) {
    if (!s || !*s || w < 0 || w > 999) return -1;
    vmod *m = vdrawn();
    const u32 key = crc_of((const u8 *)s, len(s)) ^ (u32)w << 1 ^ (slant != 0);
    for (u32 i = 0; i < m->fonts; i++)
        if (m->font_key[i] == key) return 64 + i;
    if (m->fonts >= 64) return -1;
    once(26, "it asks for a font of its own: VISL's letters are used");
    m->font_key[m->fonts] = key;
    m->font[m->fonts] = w >= 600;
    return 64 + m->fonts++;
}
W(i32, textStyleCreate, (const vstyle *s)) {
    vmod *m = vs();
    if (!s || s->size < 8) return -1;
    vstyle t;
    memset(&t, 0, sizeof t);
    memcpy(&t, s, s->size < sizeof t ? s->size : sizeof t);
    for (const float f : (const float[]){t.px, t.line, t.sx, t.sy, t.blur, t.track, t.gap})
        if (!fin(f)) return -1;
    for (u32 i = 0; i < 64; i++) {
        if (m->style[i]) {
            if (!memcmp(m->style[i], &t, sizeof t)) return i;
            continue;
        }
        if (!(m->style[i] = (vstyle *)malloc(sizeof t))) return -1;
        *m->style[i] = t;
        return i;
    }
    return -1;
}
W(void, drawTextStyled, (const char *s, float x, float y, float w, float h, i32 st)) {
    if (!s || !*s || st < 0 || st > 63 || !vs()->style[st] || !box_ok(x, y, w, h)) return;
    const size_t n = len(s);
    if (vdraw *d = vcmd(V_STYLED, s, n < 8192 ? (u32)n : 8192)) BOX(d), d->id = st;
}
W(void, drawGameText, (const char *f, const char *s, float x, float y, float w, float h, i32 st)) {
    if (f && *f) w_drawTextStyled(s, x, y, w, h, st);
}
// ---- pictures. Small ones share a page, so that the game's few places for live pictures last
static gimg *half(gimg *a) {
    gimg *b = img_new(a->w / 2, a->h / 2, FA);
    if (b)
        for (i32 y = 0; y < b->h; y++)
            for (i32 x = 0; x < b->w; x++)
                for (int c = 0; c < 4; c++) {
                    const u8 *p = a->px + (i64)y * 2 * a->stride + (i64)x * 8 + c;
                    b->px[(i64)y * b->stride + x * 4 + c] = (u8)((p[0] + p[4] + p[a->stride] + p[a->stride + 4]) / 4);
                }
    img_del(a);
    return b;
}
static void vpaint(vmod *m, vtex *t, const u8 *bgra, u32 stride) {
    vpage &p = m->page[t->page - 1];
    for (u32 y = 0; y < t->h; y++) {
        u8 *o = p.px + ((size_t)(t->y + y) * p.w + t->x) * 4;
        const u8 *q = bgra + (size_t)y * stride;
        for (u32 x = 0; x < t->w; x++, o += 4, q += 4) {
            o[0] = q[2];
            o[1] = q[1];
            o[2] = q[0];
            o[3] = q[3];
        }
    }
    p.dirty = 1;
}
static bool vplace(vmod *m, vtex *t, u32 w, u32 h) { // where its points go
    const bool small = w <= 256 && h <= 256;
    const bool had = t->page && small && m->page[t->page - 1].shared && t->w >= w && t->h >= h;
    t->w = w;
    t->h = h;
    if (had) return true;
    if (small)
        for (auto &o : m->tex)
            if (!o.on && o.page && m->page[o.page - 1].shared && o.w >= w && o.h >= h) {
                t->page = o.page;
                t->x = o.x;
                t->y = o.y;
                o.page = 0;
                return true;
            }
    if (small)
        for (u32 i = 0; i < 12; i++) {
            vpage &p = m->page[i];
            if (!p.px || !p.shared) continue;
            if (p.x + w > p.w) {
                p.y += p.row + 2;
                p.x = p.row = 0;
            }
            if (p.y + h > p.h) continue;
            t->page = i + 1;
            t->x = p.x;
            t->y = p.y;
            p.x += w + 2;
            if (h > p.row) p.row = h;
            return true;
        }
    for (u32 i = 0; i < 12; i++) {
        vpage &p = m->page[i];
        if (p.w) continue;
        memset(&p, 0, sizeof p);
        p.w = small ? 512 : w;
        p.h = small ? 512 : h;
        p.shared = small;
        if (!(p.px = (u8 *)malloc((size_t)p.w * p.h * 4))) {
            p.w = 0;
            return false;
        }
        memset(p.px, 0, (size_t)p.w * p.h * 4);
        t->page = i + 1;
        t->x = t->y = 0;
        if (small) {
            p.x = w + 2;
            p.row = h;
        }
        return true;
    }
    return false;
}
static void vtex_off(vmod *m, vtex *t) {
    if (t->path) free(t->path);
    t->path = 0;
    if (t->page && !m->page[t->page - 1].shared) {
        vpage &p = m->page[t->page - 1];
        if (p.canvas && VD.destroy_canvas) VD.destroy_canvas((void *)host(m->d)->ctx, p.canvas);
        if (p.px) free(p.px);
        memset(&p, 0, sizeof p);
        t->page = 0;
    }
    t->on = 0;
}
static i32 vtex_new(vmod *m) {
    for (int go = 0; go < 2; go++)
        for (u32 i = 0; i < V_TEX; i++)
            if (!m->tex[i].on && (go || !m->tex[i].page)) {
                memset(&m->tex[i], 0, sizeof m->tex[i]);
                return i;
            }
    return -1;
}
static void vtex_in(void *u, const void *b, size_t n) {
    vtex *t = (vtex *)u;
    vmod *m = vmods;
    while (m && !(t >= m->tex && t < m->tex + V_TEX)) m = m->next;
    if (!m) return;
    m->files = 0;
    if (t->on != 1 || !t->path) return;
    gimg *g = b ? png_read((const u8 *)b, n) : 0;
    if (b && !g) g = bmp_read((const u8 *)b, n);
    while (g && (g->w > 1920 || g->h > 1920)) g = half(g);
    if (g && g->fmt != FA && g->fmt != FP) {
        gimg *q = img_new(g->w, g->h, FA);
        if (q)
            for (i32 y = 0; y < g->h; y++)
                for (i32 x = 0; x < g->w; x++) {
                    const i32 by = bytes_of(g->fmt);
                    const u8 *s = g->px + (i64)y * g->stride + (i64)x * by;
                    u8 *o = q->px + (i64)y * q->stride + (i64)x * 4;
                    o[0] = s[0];
                    o[1] = s[1];
                    o[2] = s[2];
                    o[3] = 255;
                }
        img_del(g);
        g = q;
    }
    const bool ok = g && vplace(m, t, g->w, g->h);
    if (ok) {
        vpaint(m, t, g->px, g->stride);
        t->on = 2;
    } else {
        t->on = 3;
        asi_desc *const was = now;
        now = m->d;
        text s;
        say(s << "a picture of it cannot be shown: " << t->path, VISE_LOG_WARN);
        now = was;
    }
    if (g) img_del(g);
}
static asi_file *vfile(const char *s, char *o, size_t room) { // a path from ViceHook's folder or the mod's own
    for (const char *q = s;; q++) {
        if ((q == s || q[-1] == '/' || q[-1] == '\\') && own_path(q, o, room) && *o)
            if (asi_file *f = look(o))
                if (!f->dir) return f;
        if (!*q) return 0;
    }
}
W(i32, createTexture, (const char *s)) {
    if (!s || !*s) return -1;
    vmod *m = vdrawn();
    char n[160];
    asi_file *f = vfile(s, n, sizeof n);
    if (!f) {
        once(27, "a picture is not there: ", s);
        return -1;
    }
    for (u32 i = 0; i < V_TEX; i++)
        if (m->tex[i].on && m->tex[i].path && same(m->tex[i].path, n)) return i + 1;
    const u8 *b = (const u8 *)f->data;
    const bool png = f->n >= 24 && be(b) == 0x89504E47, bmp = f->n >= 26 && b[0] == 'B' && b[1] == 'M';
    if (!png && !bmp) {
        once(28, "only .png and .bmp pictures work: ", s);
        return -1;
    }
    const i32 i = vtex_new(m);
    if (i < 0) return -1;
    vtex &t = m->tex[i];
    const size_t k = len(n) + 1;
    if (!(t.path = (char *)malloc(k))) return -1;
    memcpy(t.path, n, k);
    if (png)
        t.w = be(b + 16), t.h = be(b + 20);
    else {
        i32 h;
        memcpy(&t.w, b + 18, 4);
        memcpy(&h, b + 22, 4);
        t.h = h < 0 ? -h : h;
    }
    t.on = 1;
    t.want = 1;
    return i + 1;
}
W(i32, createTextureFromPixels, (const u8 *p, i32 w, i32 h)) {
    if (!p || w < 1 || h < 1 || w > 2048 || h > 2048) return -1;
    vmod *m = vdrawn();
    const i32 i = vtex_new(m);
    if (i < 0) return -1;
    vtex &t = m->tex[i];
    if (!vplace(m, &t, w, h)) return -1;
    vpaint(m, &t, p, w * 4);
    t.on = 2;
    return i + 1;
}
// small pictures of vehicles, weapons and people: like VISE only those ViceHook has made on a PC, copied into the mod's
// folder as cache/thumbs/<kind>/<key>_<size>.png (or <key>.png)
static const char *thumb_why = "";
W(i32, thumbGet, (const char *kind, const char *key, i32 size)) {
    size_t n = 0;
    if (!kind || !(same(kind, "vehicle") || same(kind, "weapon") || same(kind, "ped"))) {
        thumb_why = "unknown thumb kind (expected vehicle, weapon or ped)";
        return -1;
    }
    while (key && n < 17 && ((key[n] >= '0' && key[n] <= '9') || (key[n] >= 'a' && key[n] <= 'f'))) n++;
    if (!key || key[n] || (n != 8 && n != 16)) {
        thumb_why = "invalid thumb key (expected 8 or 16 lowercase hex digits)";
        return -1;
    }
    if (size < 16 || size > 1024) {
        thumb_why = "thumb size must be 16 to 1024";
        return -1;
    }
    for (int i = 0; i < 4; i++) {
        text t;
        char o[160];
        t << "cache/thumbs/";
        if (i > 1) t << "1794606036/";
        t << kind << "/" << key;
        if (!(i & 1)) {
            t << "_";
            if (size > 999) t << "1";
            if (size > 99) {
                const char c[2] = {(char)('0' + size / 100 % 10), 0};
                t << c;
            }
            const char c[3] = {(char)('0' + size / 10 % 10), (char)('0' + size % 10), 0};
            t << c;
        }
        t << ".png";
        if (!vfile(t.b, o, sizeof o)) continue;
        const i32 r = w_createTexture(t.b);
        thumb_why = r < 0 ? "could not load cached thumbnail texture" : "";
        return r;
    }
    thumb_why = "thumbnail not cached in the mod's cache/thumbs";
    return -1;
}
W(i32, thumbGetError, (char *o, i32 cap)) {
    return out8(o, cap, thumb_why);
}
static vtex *vt(i32 n) {
    vmod *m = vs();
    return n > 0 && n <= V_TEX && m->tex[n - 1].on ? &m->tex[n - 1] : 0;
}
W(i32, setTexturePixels, (i32 n, const u8 *p, i32 w, i32 h)) {
    vtex *t = vt(n);
    vmod *m = vs();
    if (!t || !p || t->path || w < 1 || h < 1 || w > 2048 || h > 2048) return 0;
    if (t->w != (u32)w || t->h != (u32)h) {
        vtex_off(m, t);
        t->page = 0;
        if (!vplace(m, t, w, h)) return 0;
        t->on = 2;
    }
    vpage &g = m->page[t->page - 1];
    if (!g.px) {
        if (!(g.px = (u8 *)malloc((size_t)g.w * g.h * 4))) return 0;
    }
    vpaint(m, t, p, w * 4);
    return 1;
}
W(void, releaseTexture, (i32 n)) {
    vtex *t = vt(n);
    if (!t) return;
    if (!t->path) {
        vtex_off(vs(), t);
        return;
    }
    char *const p = t->path;
    t->path = 0;
    vtex_off(vs(), t);
    t->path = p;
    t->on = 1;
    t->want = 0;
}
W(void, preloadTextures, (const i32 *, i32)) {
} // loaded as soon as they are named; a released one comes back when it is drawn again
W(i32, getImageInfo, (i32 n, i32 *w, i32 *h, i32 *f, i32 *ms)) {
    vtex *t = vt(n);
    if (!t || t->on == 3) return 0;
    if (w) *w = t->w;
    if (h) *h = t->h;
    if (f) *f = 1;
    if (ms) *ms = 0;
    return 1;
}
static void vimage(i32 n, float u, float v, float uw, float vh, float x, float y, float w, float h, u32 c, bool add) {
    vtex *const t = vt(n);
    if (!t || !box_ok(x, y, w, h) || !box_ok(u, v, uw, vh) || w <= 0 || !(c & 255)) return;
    if (h <= 0) {
        if (add || !t->w || uw <= 0) return;
        h = w * 16 / 9 * (t->h * vh) / (t->w * uw);
    }
    if (t->on == 1 && !t->want) t->want = 1;
    if (vdraw *d = vcmd(V_IMG))
        BOX(d), d->id = n, d->a = u, d->b = v, d->c = u + uw, d->d = v + vh, d->c0 = c, d->add = add;
}
static u32 seen(float o) {
    return !fin(o) || o <= 0 ? 0 : 0xFFFFFF00u | (u32)(mn(o, 1) * 255 + 0.5f);
}
W(void, drawImage, (i32 n, float x, float y, float w, float h, float o)) {
    vimage(n, 0, 0, 1, 1, x, y, w, h, seen(o), false);
}
W(void, drawImageAdd, (i32 n, float x, float y, float w, float h, u32 c)) {
    vimage(n, 0, 0, 1, 1, x, y, w, h, c, true);
}
W(void, drawImageFrame, (i32 n, i32 f, float x, float y, float w, float h, float o)) {
    if (f >= 0) w_drawImage(n, x, y, w, h, o);
}
W(void, drawImagePart, (i32 n, float a, float b, float c, float d, float x, float y, float w, float h, float o)) {
    vimage(n, a, b, c, d, x, y, w, h, seen(o), false);
}
W(void, drawImagePartSdf,
  (i32 n, float a, float b, float c, float d, float x, float y, float w, float h, u32 k, float)) {
    vimage(n, a, b, c, d, x, y, w, h, k, false);
}
// ---- showing it
struct vview {
    const vise_draw_api_v1 *H;
    vmod *m;
    float x, y, kx, ky;
    const vdraw *mask;
    const u8 *grid;
    int deep, clips;
};
#define RGBA(c) ((c) >> 24) / 255.f, ((c) >> 16 & 255) / 255.f, ((c) >> 8 & 255) / 255.f
static float through(const vview &v, float x, float y) {
    if (!v.mask) return 1;
    const float a = x / v.H->viewport_width, b = y / 1080;
    if (a < 0 || b < 0 || a >= 1 || b >= 1) return 0;
    return v.grid[(u32)(b * v.mask->c1) * v.mask->c0 + (u32)(a * v.mask->c0)] / 255.f;
}
template <class F> static void pieces(const vview &v, float x, float y, float w, float h, F f) {
    if (!v.mask) {
        f(x, y, w, h, 1.f);
        return;
    }
    const int N = 8;
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            const float a = x + w * i / N, b = y + h * j / N;
            if (const float o = through(v, a + w / N / 2, b + h / N / 2)) f(a, b, w / N, h / N, o);
        }
}
static void vline(const vview &v, const char *s, size_t n, float x, float y, float px, i32 face, u32 c, i32 al,
                  float o) {
    if (!n || !(c & 255)) return;
    v.H->draw_text_px(v.H->ctx, x, y, {s, n}, px, face, RGBA(c), (c & 255) / 255.f * o, al);
}
static void vstyled(const vview &v, const vdraw &d, const char *s, float x, float y) {
    const vstyle &st = *v.m->style[d.id];
    const i32 face = vface(v.m, st.font);
    const float bw = d.w * v.kx, bh = d.h * v.ky;
    float px = mx(st.px * v.ky, 6);
    const bool wrap = bw > 0 && (st.fit == 1 || st.fit == 2);
    struct {
        u32 at, n;
    } L[48];
    u32 n = 0;
    for (int go = 0; go < 12; go++) {
        n = 0;
        float most = 0;
        for (u32 i = 0; i <= d.n && n < 48;) {
            u32 e = i, cut = 0;
            while (e < d.n && s[e] != '\n') {
                u32 q = e + 1;
                while (q < d.n && s[q] != ' ' && s[q] != '\n') q++;
                if (wrap && cut && vwide(s + i, q - i, px, face) > bw) break;
                cut = e = q;
            }
            L[n++] = {i, e - i};
            most = mx(most, vwide(s + i, e - i, px, face));
            i = e + 1;
        }
        if (st.fit != 2 || px <= 6 || ((bw <= 0 || most <= bw) && (bh <= 0 || n * px * 1.33f <= bh))) break;
        px = mx(px * 0.9f, 6);
    }
    const float ax = st.al == 1   ? x + bw / 2
                     : st.al == 2 ? x + bw
                                  : x,
                step = px * (st.gap > 0 ? st.gap : 1.33f), o = through(v, x + bw / 2, y + px / 2),
                out = st.line_c & 255 ? mn(st.line * v.ky, 16) : 0;
    const u32 a = st.top, b = st.bottom & 255 ? st.bottom : st.top;
    for (u32 i = 0; i < n; i++) {
        const char *t = s + L[i].at;
        const float ly = y + step * i;
        if (st.shade & 255) vline(v, t, L[i].n, ax + st.sx * v.ky, ly + st.sy * v.ky, px, face, st.shade, st.al, o);
        if (out > 0)
            for (int k = 0; k < 8; k++) {
                static const i32 X[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, Y[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
                vline(v, t, L[i].n, ax + X[k] * out * (k & 1 ? 1 : .8f), ly + Y[k] * out, px, face, st.line_c, st.al,
                      o);
            }
        u32 c = 0;
        for (int k = 0; k < 32; k += 8) c |= (((a >> k & 255) + (b >> k & 255)) / 2) << k;
        vline(v, t, L[i].n, ax, ly, px, face, c, st.al, o);
    }
}
static void vplay(vview &v, const vlist &l) {
    const vise_draw_api_v1 *H = v.H;
    void *const c = H->ctx;
    const vdraw *const m0 = v.mask;
    const u8 *const g0 = v.grid;
    int open = 0;
    for (u32 i = 0; i < l.n; i++) {
        const vdraw &d = l.v[i];
        const float x = v.x + d.x * v.kx, y = v.y + d.y * v.ky, w = d.w * v.kx, h = d.h * v.ky,
                    A = (d.c0 & 255) / 255.f;
        switch (d.k) {
        case V_RECT:
            pieces(v, x, y, w, h, [&](float a, float b, float e, float f, float o) {
                H->draw_rect(c, a, b, e, f, RGBA(d.c0), A * o, 0);
            });
            break;
        case V_TEXT: {
            const char *s = (const char *)l.t + d.at;
            const float px = mx(d.h * v.ky, 6);
            u32 at = 0;
            for (u32 k = 0, n = 0; k <= d.n; k++)
                if (k == d.n || s[k] == '\n') {
                    vline(v, s + at, k - at, x, y + px * 1.33f * n, px, vface(v.m, d.font), d.c0, d.al,
                          through(v, x, y + px / 2));
                    at = k + 1;
                    n++;
                }
            break;
        }
        case V_LINE: {
            const float x2 = v.x + d.w * v.kx, y2 = v.y + d.h * v.ky;
            H->draw_line(c, x, y, x2, y2, RGBA(d.c0), A * through(v, (x + x2) / 2, (y + y2) / 2), mx(d.a * v.ky, 1));
            break;
        }
        case V_POLY: {
            const float *p = (const float *)(l.t + d.at);
            const u32 n = d.n / 8;
            float lo = 1e9f, hi = -1e9f;
            for (u32 k = 0; k < n; k++) {
                const float q = v.y + p[k * 2 + 1] * v.ky;
                lo = mn(lo, q);
                hi = mx(hi, q);
            }
            if (hi - lo < 0.5f) break;
            const u32 N = (u32)mn(mx((hi - lo) / 2, 1), 90);
            const float t = (hi - lo) / N; // stripes; the ends between the crossings at half height
            for (u32 r = 0; r < N; r++) {
                const float q = lo + t * (r + 0.5f);
                float X[64];
                u32 k = 0;
                for (u32 j = 0; j < n; j++) {
                    const float *a = p + j * 2, *b = p + (j + 1) % n * 2;
                    const float ay = v.y + a[1] * v.ky, by = v.y + b[1] * v.ky;
                    if ((ay <= q) != (by <= q)) {
                        float e = v.x + (a[0] + (b[0] - a[0]) * (q - ay) / (by - ay)) * v.kx;
                        u32 z = k++;
                        while (z && X[z - 1] > e) {
                            X[z] = X[z - 1];
                            z--;
                        }
                        X[z] = e;
                    }
                }
                for (u32 j = 0; j + 1 < k; j += 2)
                    H->draw_rect(c, X[j], lo + t * r, X[j + 1] - X[j], t, RGBA(d.c0),
                                 A * through(v, (X[j] + X[j + 1]) / 2, q), 0);
            }
            break;
        }
        case V_IMG: {
            const vtex &t = v.m->tex[d.id - 1];
            if (t.on != 2 || !t.page || !visl_part) break;
            const vpage &p = v.m->page[t.page - 1];
            if (!p.canvas) break;
            pieces(v, x, y, w, h, [&](float a, float b, float e, float f, float o) {
                const float u0 = d.a + (d.c - d.a) * (a - x) / w, u1 = u0 + (d.c - d.a) * e / w,
                            v0 = d.b + (d.d - d.b) * (b - y) / h, v1 = v0 + (d.d - d.b) * f / h;
                const float q[12] = {a,
                                     b,
                                     e,
                                     f,
                                     RGBA(d.c0),
                                     A * o,
                                     (t.x + u0 * t.w) / p.w,
                                     (t.y + v0 * t.h) / p.h,
                                     (t.x + u1 * t.w) / p.w,
                                     (t.y + v1 * t.h) / p.h};
                visl_part(p.canvas, q);
            });
            break;
        }
        case V_FADE: {
            const u32 a = d.c0, b = d.c1;
            const float r = mn(d.a * v.ky, mn(w, h) / 2), z = d.b * v.ky;
            if (z > 0) {
                H->draw_rect_outline(c, x, y, w, h, RGBA(a), A, r, z);
                break;
            }
            if (r > 1) {
                u32 k = 0;
                for (int s = 0; s < 32; s += 8) k |= (((a >> s & 255) + (b >> s & 255)) / 2) << s;
                H->draw_rect(c, x, y, w, h, RGBA(k), (k & 255) / 255.f, r);
                break;
            }
            H->draw_rect_gradient(c, x, y, w, h, RGBA(a), A * through(v, x + w / 2, y + h / 2), RGBA(b),
                                  (b & 255) / 255.f * through(v, x + w / 2, y + h / 2), d.al ? 0 : 1);
            break;
        }
        case V_CLIP:
            H->push_clip_rect(c, x, y, w, h);
            open++;
            break;
        case V_UNCLIP:
            if (open) {
                H->pop_clip_rect(c);
                open--;
            }
            break;
        case V_MASK:
            v.mask = &d;
            v.grid = l.t + d.at;
            break;
        case V_UNMASK:
            v.mask = m0;
            v.grid = g0;
            break;
        case V_STYLED:
            vstyled(v, d, (const char *)l.t + d.at, x, y);
            break;
        case V_LAYER:
            if (v.deep < 4 && v.m->layer[d.id - 1]) {
                vview q = v;
                q.x = x;
                q.y = y;
                q.deep++;
                vplay(q, *v.m->layer[d.id - 1]);
            }
            break;
        }
    }
    while (open--) H->pop_clip_rect(c);
    v.mask = m0;
    v.grid = g0;
}
static void menu_show(vmod *m, const vise_draw_api_v1 *H);
static void vh_hud(void *u, const vise_draw_api_v1 *H) {
    asi_desc *d = (asi_desc *)u;
    vmod *m = (vmod *)d->vh;
    if (!m || d->dead) return;
    memcpy(&VD, H, sizeof VD);
    if (!m->drew) m->drew = true;
    for (auto &p : m->page) {
        if (!p.px || !p.dirty) continue;
        if (!p.canvas && !(p.canvas = H->create_canvas(H->ctx, p.w, p.h))) continue;
        if (H->update_canvas(H->ctx, p.canvas, p.px, (size_t)p.w * p.h * 4, p.w * 4)) {
            p.dirty = 0;
            if (!p.shared) {
                free(p.px);
                p.px = 0;
            }
        }
    }
    vview v = {H, m, 0, 0, H->viewport_width, H->viewport_height, 0, 0, 0, 0};
    vplay(v, m->list);
    if (m->phone && m->layer[m->phone - 1] && visl_call) {
        vh_cell o[5] = {};
        asi_desc *const was = now;
        now = d;
        const int k = visl_call("phone_rect", 0, 0, o, 5);
        now = was;
        if (k >= 4 && o[0].t == 1) {
            vview q = v;
            q.x = (float)num(o[0]) * v.kx;
            q.y = (float)num(o[1]) * v.ky;
            q.kx *= (float)num(o[2]);
            q.ky *= (float)num(o[3]);
            H->push_clip_rect(H->ctx, q.x, q.y, q.kx, q.ky);
            vplay(q, *m->layer[m->phone - 1]);
            H->pop_clip_rect(H->ctx);
        }
    }
    menu_show(m, H);
}
// ---- events: the same ones that Luau scripts and .visl plugins send
static bool ev_name_ok(const char *s, bool any) {
    if (!s || !*s || len(s) > VISE_EVENT_MAX_NAME_BYTES) return false;
    if (any && s[0] == '*' && !s[1]) return true;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_' ||
              *s == ':' || *s == '.' || *s == '-'))
            return false;
    return true;
}
static void vh_event(void *u, vise_str_view_t n, vise_str_view_t j) {
    vsub *s = (vsub *)u;
    char *b = (char *)malloc(n.len + j.len + 8);
    if (!b) return;
    memcpy(b, n.data, n.len);
    b[n.len] = 0;
    char *q = b + n.len + 1;
    if (j.len)
        memcpy(q, j.data, j.len);
    else {
        memcpy(q, "null", 4);
        j.len = 4;
    }
    q[j.len] = 0;
    if (s->fn) vrun(s->d, [&] { s->fn(b, q, s->ctx); });
    free(b);
}
W(i32, eventSubscribe, (H, const char *n, MS void (*fn)(const char *, const char *, void *), void *ctx)) {
    if (!ev_name_ok(n, true) || !fn) return 0;
    vsub *s = (vsub *)malloc(sizeof *s);
    if (!s) return 0;
    *s = {++vh_ids, {}, fn, ctx, now, vs()->subs};
    if (host(now)->subscribe_event(host(now)->ctx, {n, len(n)}, vh_event, s, &s->h) != VISE_OK) {
        free(s);
        return 0;
    }
    vs()->subs = s;
    return s->id;
}
W(i32, eventUnsubscribe, (i32 id)) {
    for (vsub *s = vs()->subs; s; s = s->next)
        if (s->id == id && s->fn) {
            s->fn = 0;
            host(now)->unsubscribe_event(host(now)->ctx, s->h);
            return 1;
        }
    return 0;
}
W(i32, eventEmit, (const char *n, const char *j)) {
    if (!ev_name_ok(n, false) || (j && len(j) > 32768)) return 0;
    if (!j || !*j) j = "null";
    vh_cell o[1] = {};
    const vh_cell c = {3, (u32)len(j), (u64)j};
    char *own = 0;
    if (visl_call && visl_call("json", &c, 1, o, 1) > 0 && o[0].t == 3 && (own = (char *)get(o[0].n + 1, false))) {
        memcpy(own, (const void *)o[0].v, o[0].n);
        own[o[0].n] = 0;
        j = own;
    } // words that are no JSON go as a JSON text
    struct freed {
        char *p;
        ~freed() {
            if (p) put(p);
        }
    } later{own};
    return host(now)->emit_event(host(now)->ctx, {n, len(n)}, {j, len(j)}, VISE_EVENT_EMIT_DEFERRED) == VISE_OK;
}
// ---- menus: pages of rows that any mod can ask for and use. A menu mod may show them; when there is none, VISL shows
// them itself (Settings > ViceHook mods, or menuPageOpen)
struct vitem {
    u32 size;
    i32 kind;
    const char *label, *options;
    i32 value, min, max, step, link;
    MS void (*fn)(i32, i32, i32, void *);
    void *ctx;
};
static_assert(sizeof(vitem) == 64, "");
struct vmenu {
    i32 id;
    vmod *m;
    char title[132];
    vitem *it;
    u32 n, cap;
    vmenu *next;
};
static vmenu *menus;
static u32 menu_rev = 1;
static i32 menu_open, menu_age;
static vmenu *mpage(i32 id) {
    for (vmenu *p = menus; p; p = p->next)
        if (p->id == id) return p;
    return 0;
}
static vitem *mitem(i32 p, i32 i) {
    vmenu *m = mpage(p);
    return m && i >= 0 && (u32)i < m->n ? &m->it[i] : 0;
}
static u32 parts(const char *s) {
    u32 n = 1;
    for (; *s; s++) n += *s == '\n';
    return n;
}
static bool fits(const vitem &i, i32 v) {
    if (i.kind == 1) return v == 0 || v == 1;
    if (i.kind == 2) return v >= 0 && (u32)v < parts(i.options);
    if (i.kind == 3) return v >= i.min && v <= i.max && i.step > 0 && ((i64)v - i.min) % i.step == 0;
    return true;
}
W(i32, menuPageAdd, (H, const char *t)) {
    if (!clean(t, 128)) return 0;
    vmenu *p = (vmenu *)get(sizeof *p, true);
    if (!p) return 0;
    p->id = ++vh_ids;
    p->m = vs();
    memcpy(p->title, t, len(t) + 1);
    vmenu **q = &menus;
    while (*q) q = &(*q)->next;
    *q = p;
    menu_rev++;
    vdrawn();
    const vh_cell c[2] = {cell(p->id), {3, (u32)len(t), (u64)t}};
    ask("menu_row", c, 2);
    return p->id;
}
W(i32, menuItemAdd, (i32 page, const vitem *v)) {
    vmenu *p = mpage(page);
    if (!p || !v || v->size < sizeof *v || !clean(v->label, 255) || v->kind < 0 || v->kind > 5 || p->n >= 4096 ||
        (v->options && len(v->options) > 32768))
        return -1;
    vitem i = *v;
    if (!i.options) i.options = "";
    if (!fits(i, i.value) || (i.kind == 4 && !mpage(i.link))) return -1;
    if (p->n == p->cap) {
        const u32 c = p->cap ? p->cap * 2 : 8;
        vitem *q = (vitem *)again(p->it, c * sizeof *q, false);
        if (!q) return -1;
        p->it = q;
        p->cap = c;
    }
    const size_t a = len(i.label) + 1, b = len(i.options) + 1;
    char *t = (char *)get(a + b, false);
    if (!t) return -1;
    memcpy(t, i.label, a);
    memcpy(t + a, i.options, b);
    i.label = t;
    i.options = t + a;
    p->it[p->n] = i;
    menu_rev++;
    return p->n++;
}
W(i32, menuItemSet, (i32 p, i32 i, i32 v)) {
    vitem *t = mitem(p, i);
    if (!t || !fits(*t, v) || t->kind < 1 || t->kind > 3) return 0;
    if (t->value != v) {
        t->value = v;
        menu_rev++;
    }
    return 1;
}
W(i32, menuPageOpen, (i32 p)) {
    if (!mpage(p)) return 0;
    menu_open = p;
    menu_age = 0;
    return 1;
}
W(i32, menuTakeOpen, ()) {
    const i32 p = menu_open;
    menu_open = 0;
    return p;
}
W(u32, menuRegistryVersion, ()) {
    return menu_rev;
}
W(i32, menuPageList, (i32 * o, i32 cap)) {
    i32 n = 0;
    for (vmenu *p = menus; p; p = p->next, n++)
        if (o && n < cap) o[n] = p->id;
    return n;
}
W(i32, menuPageInfo, (i32 id, char *o, i32 cap)) {
    vmenu *p = mpage(id);
    out8(o, cap, p ? p->title : "");
    return p ? (i32)p->n : -1;
}
W(i32, menuItemInfo, (i32 p, i32 i, vitem *o, char *l, i32 lc, char *t, i32 tc)) {
    vitem *v = mitem(p, i);
    if (!v || !o || o->size < sizeof *o) return -1;
    *o = *v;
    out8(l, lc, v->label);
    out8(t, tc, v->options);
    o->label = l;
    o->options = t;
    o->fn = 0;
    o->ctx = 0;
    return 1;
}
W(i32, menuItemUse, (i32 p, i32 i, i32 v)) {
    vitem *t = mitem(p, i);
    if (!t || !fits(*t, v)) return 0;
    if (t->kind == 4) return w_menuPageOpen(t->link);
    if (t->kind >= 1 && t->kind <= 3 && t->value != v) {
        t->value = v;
        menu_rev++;
    }
    if (!t->fn) return 1;
    const vitem c = *t;
    return vrun(mpage(p)->m->d, [&] { c.fn(p, i, c.kind == 0 ? 0 : v, c.ctx); });
}
static struct {
    vmod *m;
    i32 page, back[8];
    u32 deep, at, was;
    i64 next;
} mv; // VISL's own view of them
static void menu_shut() {
    mv.m = 0;
    mv.page = 0;
    mv.deep = 0;
    ask("menu_held");
}
static void menu_to(i32 page) {
    vmenu *p = mpage(page);
    if (!p) return;
    mv.m = p->m;
    mv.page = page;
    mv.at = 0;
    asi_desc *const was = now;
    now = p->m->d;
    vdrawn();
    const vh_cell c = cell(1);
    ask("menu_held", &c, 1);
    now = was;
}
static void menu_tick(vmod *m) {
    if (menu_open && ++menu_age > 3 * (i32)w_getPluginCount()) {
        if (mv.page && mv.deep < 8) mv.back[mv.deep++] = mv.page;
        menu_to(menu_open);
        menu_open = 0;
        mv.was = ~0u;
    }
    if (mv.m != m) return;
    vmenu *p = mpage(mv.page);
    if (!p) {
        menu_shut();
        return;
    }
    vpad k;
    vpad_get(&k);
    u32 b = k.b;
    if (k.ly > 20000) b |= 1;
    if (k.ly < -20000) b |= 2;
    const vh_cell c = cell(1);
    ask("menu_held", &c, 1);
    u32 hit = b & ~mv.was;
    const i64 t = us();
    if (hit)
        mv.next = t + 400000;
    else if (b & 15 && t > mv.next) {
        hit = b & 15;
        mv.next = t + 90000;
    }
    mv.was = b;
    if (p->n && hit & 1) mv.at = (mv.at + p->n - 1) % p->n;
    if (p->n && hit & 2) mv.at = (mv.at + 1) % p->n;
    if (hit & 0x2000) {
        if (mv.deep)
            menu_to(mv.back[--mv.deep]);
        else
            menu_shut();
        return;
    }
    vitem *i = mitem(mv.page, mv.at);
    if (!i) return;
    const i32 page = mv.page, at = mv.at;
    i32 v = i->value;
    const i32 by = hit & 4 ? -1 : hit & 8 ? 1 : 0;
    if (i->kind == 1 && (by || hit & 0x1000))
        v = !v;
    else if (i->kind == 2 && (by || hit & 0x1000)) {
        const i32 n = parts(i->options);
        v = (v + n + (by ? by : 1)) % n;
    } else if (i->kind == 3 && by)
        v += by * i->step;
    else if (!((i->kind == 0 || i->kind == 4) && hit & 0x1000))
        return;
    if (!fits(*i, v)) return;
    if (i->kind == 4) {
        if (mv.deep < 8) mv.back[mv.deep++] = page;
        menu_to(i->link);
        return;
    }
    w_menuItemUse(page, at, v);
}
static void menu_show(vmod *m, const vise_draw_api_v1 *H) {
    vmenu *p = mv.m == m ? mpage(mv.page) : 0;
    if (!p) return;
    void *const c = H->ctx;
    const u32 rows = p->n < 14 ? p->n : 14, from = mv.at < rows ? 0 : mv.at - rows + 1;
    const float x = 60, y = 120, w = 560;
    H->draw_rect(c, x, y, w, 74 + rows * 44, 0.05f, 0.05f, 0.08f, 0.88f, 0);
    H->draw_text_px(c, x + 20, y + 14, {p->title, len(p->title)}, 30, 1, 1, 0.45f, 0.75f, 1, 0);
    for (u32 r = 0; r < rows; r++) {
        const vitem &i = p->it[from + r];
        const float q = y + 64 + r * 44;
        if (from + r == mv.at) H->draw_rect(c, x + 6, q, w - 12, 42, 1, 0.45f, 0.75f, 0.35f, 0);
        H->draw_text_px(c, x + 20, q + 9, {i.label, len(i.label)}, 22, 0, 1, 1, 1, i.kind == 5 ? 0.6f : 1, 0);
        text t;
        const char *s = t.b;
        if (i.kind == 1)
            t << (i.value ? "on" : "off");
        else if (i.kind == 4)
            t << ">";
        else if (i.kind == 3) {
            char d[12];
            w__itoa(i.value, d, 10);
            t << d;
        } else if (i.kind == 2) {
            s = i.options;
            for (i32 k = i.value; k && *s; s++) k -= *s == '\n';
        }
        size_t n = 0;
        while (s[n] && s[n] != '\n') n++;
        if (n) H->draw_text_px(c, x + w - 20, q + 9, {s, n}, 22, 0, 1, 0.85f, 0.92f, 1, 2);
    }
}
static void menus_gone(vmod *m) {
    if (mv.m == m) mv.m = 0, mv.page = 0, mv.deep = 0;
    for (vmenu **q = &menus; *q;) {
        vmenu *p = *q;
        if (p->m != m) {
            q = &p->next;
            continue;
        }
        for (u32 i = 0; i < p->n; i++) put((void *)p->it[i].label);
        put(p->it);
        *q = p->next;
        put(p);
        menu_rev++;
    }
}
// ---- poses: many bones at once
struct vbone {
    i32 tag, flags;
    float rot[3], pos[3], scale[3];
    i32 done;
};
W(i32, pedBonesSet, (const vent *ped, vbone *b, i32 n, i32 stride)) {
    if (!ped || !b || n < 1 || n > 512 || stride < (i32)sizeof(vbone)) return 0;
    i32 k = 0;
    for (i32 i = 0; i < n; i++) {
        vbone *q = (vbone *)((u8 *)b + (size_t)i * stride);
        const vh_cell c[2] = {{3, 16, (u64)ped}, {3, 44, (u64)q}};
        q->done = ask("bone", c, 2) != 0;
        k += q->done;
    }
    return k;
}
// ---- what works here
W(i32, getHookFeature, (const char *n)) {
    if (!n || !*n) return -1;
    static const struct {
        const char *n;
        char f;
    } ALL[] = {
#define F(n, f) {#n, f},
#define L(n, s, f) {#n, f},
#include "vhlist.h"
#undef F
#undef L
    };
    for (auto &x : ALL) {
        const char *a = x.n, *b = n;
        while (*a && *a == *b) a++, b++;
        if (*a != *b) continue;
        if (x.f == '?') {
            const vh_cell c = {3, (u32)len(n), (u64)n};
            return ask("feature", &c, 1) != 0;
        }
        return x.f ? x.f - '0' : -1;
    }
    return -1;
}
// the five names VISE's own loader uses; a mod has no business with them
W(i32, vise_compat_vicehook_init, (const void *, void *)) {
    return VISE_ERR_NOT_SUPPORTED;
}
W(void, vise_compat_vicehook_shutdown, (const void *)) {}
W(void, vise_compat_vicehook_set_native_exists, (void *, void *)) {}
W(i32, vise_compat_vicehook_get_stats, (void *)) {
    return 0;
}
W(i32, vise_compat_vicehook_configure, (const void *, void *)) {
    return 0;
}
// ---- once a frame, start and end
static void sh_ticks(vmod *m);
struct stick;
static void t_vh(void *u, double) {
    asi_desc *d = (asi_desc *)u;
    vmod *m = (vmod *)d->vh;
    if (!m || d->dead) return;
    m->frame++;
    m->list.n = m->list.tn = 0;
    m->rec = 0;
    run(d, [&] {
        keys_tick(d, m);
        perf_tick(m);
        for (int i = 0; i < 64; i++) {
            vh_cell o[4] = {};
            if (!visl_call || visl_call("next_call", 0, 0, o, 4) < 3 || o[0].t != 1 || num(o[0]) == 0) break;
            auto fn = (MS void (*)(i32, void *))(u64)num(o[0]);
            const i32 id = (i32)num(o[1]);
            void *c = (void *)(u64)num(o[2]);
            if ((u64)fn < 3) {
                if ((u64)fn == 2) {
                    if (m->phone == (u32)(u64)c) w_phoneScreenShow(0);
                    continue;
                }
                if (c) w_phoneScreenShow((i32)(u64)c);
                char q[12];
                int k = 11;
                q[k] = 0;
                u32 e = (u32)id;
                do q[--k] = (char)(48 + e % 10);
                while (e /= 10);
                text j;
                j << "{\"id\":" << (const char *)(q + k) << "}";
                w_eventEmit("phone_card", j.b);
                continue;
            } // a card was opened, or the phone put away
            vrun(d, [&] { fn(id, c); });
        } // a row was chosen
        const i32 op = (i32)ask("menu_asked");
        if (op) w_menuPageOpen(op);
        menu_tick(m);
        if (!m->files && visl_file)
            for (auto &t : m->tex)
                if (t.on == 1 && t.want == 1) {
                    if (!visl_file(t.path, vtex_in, &t)) {
                        t.want = 2;
                        m->files = 1;
                    }
                    break;
                }
    });
    if (!d->dead) sh_ticks(m);
}
static bool vh_start(asi_desc *d) {
    vmod *m = (vmod *)malloc(sizeof *m);
    if (!m) return false;
    memset(m, 0, sizeof *m);
    m->d = d;
    d->vh = (u64)m;
    vmod **q = &vmods;
    while (*q) q = &(*q)->next;
    *q = m;
    vise_handle_t h;
    return host(d)->register_tick(host(d)->ctx, t_vh, d, &h) == VISE_OK;
}
static void vh_leave(asi_desc *d) {
    vmod *m = (vmod *)d->vh;
    if (!m) return;
    for (u32 i = m->n_gone; i--;) vrun(d, [&] { ((vh_fn)m->gone[i])(); });
} // unloadHandlerRegister, the last one first
static void vh_free(asi_desc *d) {
    vmod *m = (vmod *)d->vh;
    if (!m) return;
    now = d;
    menus_gone(m);
    now = 0;
    for (vmod **q = &vmods; *q; q = &(*q)->next)
        if (*q == m) {
            *q = m->next;
            break;
        }
    vlist_end(&m->list);
    for (auto *l : m->layer)
        if (l) {
            vlist_end(l);
            free(l);
        }
    for (auto &t : m->tex)
        if (t.path) free(t.path);
    for (auto &p : m->page)
        if (p.px) free(p.px);
    for (auto *s : m->style)
        if (s) free(s);
    for (vsub *s = m->subs, *n; s; s = n) {
        n = s->next;
        free(s);
    }
    for (vscript *s = m->scripts, *n; s; s = n) {
        n = s->next;
        put(s);
    }
    for (stick *t = m->ticks; t;) {
        stick *n = *(stick **)((u8 *)t + 24);
        put(t);
        t = n;
    }
    free(m);
    d->vh = 0;
}
