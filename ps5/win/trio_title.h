// Narrow GDI support for BikeLife's single-line bitmap title.
W(void *, CreateFontA, (i32 height, i32, i32, i32, i32 weight, u32, u32, u32, u32, u32, u32, u32, u32, const char *)) {
    if (height < -512 || height > 512) return nullptr;
    auto *f = g_new<gfont>(G_TITLE);
    if (!f) return nullptr;
    f->face = weight >= 600;
    f->size = height ? (float)(height < 0 ? -height : height) : 16.f;
    return f;
}
W(i32, EnumFontFamiliesExA, (void *, void *, void *, i64, u32)) {
    return 0; // No installed Windows typefaces. The mod chooses its fallback.
}
W(i32, SetBkMode, (void *p, i32 mode)) {
    auto *c = g_is<gdc>(p, G_DC);
    if (!c || (mode != 1 && mode != 2)) return 0;
    i32 old = c->mode;
    c->mode = mode;
    return old ? old : 2;
}
W(u32, SetTextColor, (void *p, u32 color)) {
    auto *c = g_is<gdc>(p, G_DC);
    if (!c) return ~0u;
    u32 old = c->color;
    c->color = color;
    return old;
}
W(i32, DrawTextA, (void *p, const char *str, i32 count, i32 *rc, u32 flags)) {
    auto *c = g_is<gdc>(p, G_DC);
    if (!c || !c->sel || !str || !rc || count < -1 || count > 255 || !(flags & 32) ||
        (flags & ~(1u | 2u | 4u | 32u | 2048u)))
        return 0;
    gdib *d = c->sel;
    if (rc[0] < 0 || rc[1] < 0 || rc[2] > d->w || rc[3] > d->h || rc[2] <= rc[0] || rc[3] <= rc[1]) return 0;
    const int w = rc[2] - rc[0], h = rc[3] - rc[1];
    wc s[256];
    i32 n = 0;
    while (n < 255 && (count < 0 || n < count) && str[n]) {
        s[n] = (u8)str[n];
        ++n;
    }
    if (!n || (count < 0 && n == 255 && str[n])) return 0;
    s[n] = 0;
    gfont f = c->font ? *c->font : TITLE0;
    if (!visl_letter) return 0;
    f.size = mn(f.size, h / 1.2f);
    float width = wide(&f, s, n);
    if (!(width > 0)) return 0;
    if (width > w) f.size *= w / width;
    const i32 stride = d->up ? -d->stride : d->stride;
    u8 *base = d->px + (d->up ? d->h - 1 - rc[1] : rc[1]) * d->stride + rc[0] * (d->bits / 8);
    gimg m = {G_BMP, w, h, stride, d->bits == 32 ? F32 : F24, base, false};
    ggr g = {G_GR, &m, {1, 0, 0, 1, 0, 0}, nullptr, 0};
    gfmt fmt = {G_FMT, 0x1000, flags & 3u, (flags & 4u) >> 2, 0};
    float box[] = {0, 0, (float)w, (float)h};
    u32 col = c->color;
    write_text(&g, s, n, &f, box, &fmt, 0xff000000u | ((col & 255) << 16) | (col & 0xff00) | ((col >> 16) & 255));
    return (i32)(f.size * 1.2f + 0.5f);
}
W(i32, PlaySoundA, (const char *n, void *mod, u32 flags)) {
    if (!n || (flags & 4) || (flags & 0x10000)) return w_PlaySoundW((const wc *)n, mod, flags);
    wc path[512];
    for (int i = 0; i < 512; ++i) {
        if ((u8)n[i] > 127) return 0;
        path[i] = (u8)n[i];
        if (!path[i]) return w_PlaySoundW(path, mod, flags);
    }
    return 0;
}
W(u32, CoInitializeEx, (void *, u32)) {
    return 0x80004001;
} // No COM audio engine
W(i32, TerminateThread, (H, u32)) {
    last_error = 5;
    return 0;
} // Only the scheduler owns VISL tasks
