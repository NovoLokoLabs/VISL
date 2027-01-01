// Read-only, mod-owned memory images. Do not forward arbitrary COM interfaces.
struct TrioStream {
    const void *vt;
    u32 refs, count, pos;
    u8 *data;
    asi_desc *owner;
};
// Cooperative tasks share the bridge. Track streams across plugin unloads,
// and reject other stream types without looking inside a caller's object.
static TrioStream *streams[64];
static bool tr_owned(const TrioStream *s) {
    for (auto *entry : streams)
        if (entry && entry == s) return entry->owner == now;
    return false;
}
static void tr_free(TrioStream *s) {
    for (auto &entry : streams)
        if (entry == s) entry = nullptr;
    free(s->data);
    put(s);
}
static void drop_streams(asi_desc *owner) {
    for (auto *entry : streams)
        if (entry && entry->owner == owner) tr_free(entry);
}
static MS u32 tr_add(TrioStream *s) {
    return tr_owned(s) ? ++s->refs : 0;
}
static MS u32 tr_release(TrioStream *s) {
    if (!tr_owned(s)) return 0;
    if (--s->refs) return s->refs;
    tr_free(s);
    return 0;
}
static MS u32 tr_query(TrioStream *s, const u32 *id, void **out) {
    if (!out) return 0x80004003;
    *out = nullptr;
    if (!tr_owned(s) || !id ||
        !(((id[0] == 0 || id[0] == 12) && !id[1] && id[2] == 192 && id[3] == 0x46000000) ||
          (id[0] == 0x0c733a30 && id[1] == 0x11ce2a1c && id[2] == 0xaa00e5ad && id[3] == 0x3d774400)))
        return 0x80004002;
    tr_add(s);
    *out = s;
    return 0;
}
static MS u32 tr_read(TrioStream *s, void *out, u32 n, u32 *got) {
    if (got) *got = 0;
    if (!tr_owned(s)) return 0x80030006;
    if (!out && n) return 0x80004003;
    const u32 k = n < s->count - s->pos ? n : s->count - s->pos;
    if (k) memcpy(out, s->data + s->pos, k);
    s->pos += k;
    if (got) *got = k;
    return k < n;
}
static MS u32 tr_write(TrioStream *, const void *, u32, u32 *done) {
    if (done) *done = 0;
    return 0x80030005;
}
static MS u32 tr_seek(TrioStream *s, i64 d, u32 origin, u64 *pos) {
    if (!tr_owned(s)) return 0x80030006;
    i64 base = origin == 0 ? 0 : origin == 1 ? s->pos : s->count;
    if (origin > 2 || d < -base || d > s->count - base) return 0x80030001;
    s->pos = (u32)(base + d);
    if (pos) *pos = s->pos;
    return 0;
}
static MS u32 tr_stat(TrioStream *s, void *out, u32) {
    if (!out) return 0x80004003;
    if (!tr_owned(s)) return 0x80030006;
    u64 stat[10] = {0, 2, s->count};
    memcpy(out, stat, sizeof stat);
    return 0;
}
static MS u32 tr_unsupported(TrioStream *, ...) {
    return 0x80030001;
}
static const void *const tr_vt[] = {(void *)tr_query,       (void *)tr_add,         (void *)tr_release,
                                    (void *)tr_read,        (void *)tr_write,       (void *)tr_seek,
                                    (void *)tr_unsupported, (void *)tr_unsupported, (void *)tr_unsupported,
                                    (void *)tr_unsupported, (void *)tr_unsupported, (void *)tr_unsupported,
                                    (void *)tr_stat,        (void *)tr_unsupported};
W(void *, SHCreateMemStream, (const u8 *bytes, u32 count)) {
    if (!now || (!bytes && count)) return nullptr;
    TrioStream **slot = nullptr;
    u64 used = count;
    for (auto &entry : streams) {
        if (!entry)
            slot = &entry;
        else
            used += entry->count;
    }
    if (!slot || used > 16u * 1024 * 1024) return nullptr;
    auto *s = (TrioStream *)get(sizeof(TrioStream), true);
    if (!s) return nullptr;
    s->data = (u8 *)malloc(count ? count : 1);
    if (!s->data) {
        put(s);
        return nullptr;
    }
    if (count) memcpy(s->data, bytes, count);
    s->vt = tr_vt;
    s->count = count;
    s->refs = 1;
    s->owner = now;
    *slot = s;
    return s;
}
W(i32, GdipLoadImageFromStream, (void *stream, void **out)) {
    if (!out) return 2;
    *out = nullptr;
    auto *s = (TrioStream *)stream;
    if (!tr_owned(s)) return 2;
    if (s->count < 16) return 13;
    gimg *m = png_read(s->data, s->count);
    if (!m) m = bmp_read(s->data, s->count);
    if (!m) m = jpg_read(s->data, s->count);
    if (!m) return 13;
    *out = m;
    return 0;
}
W(u32, GetRawInputDeviceList, (void *, u32 *count, u32 cb)) {
    if (!count || cb != 16) {
        last_error = 87;
        return ~0u;
    }
    *count = 0; // Virtual controllers are exposed over XInput only.
    return 0;
}
W(u32, GetRawInputDeviceInfoW, (H, u32, void *, u32 *)) {
    last_error = 6;
    return ~0u;
}
W(i32, GetThreadTimes, (H, u64 *, u64 *, u64 *, u64 *)) {
    // VISL tasks are cooperative. There is no separate Windows CPU time.
    last_error = 120;
    return 0;
}
