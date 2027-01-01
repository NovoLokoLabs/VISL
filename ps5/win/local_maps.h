// Small anonymous Windows sections local to one VISL plugin. Never map system or executable memory.
// VISL calls Windows plugins serially. A view outlives the handle that created it.
struct LocalSection {
    asi_desc *owner;
    wc name[128];
    void *raw;
    u8 *base;
    u32 bytes, handles, views;
};
struct LocalMapHandle {
    LocalSection *section;
};
struct LocalView {
    LocalSection *section;
    u8 *base;
};
static LocalSection local_sections[12];
static LocalMapHandle local_handles[32];
static LocalView local_views[64];
static void release_section(LocalSection &s) {
    if (s.handles || s.views) return;
    put(s.raw);
    s = {};
}
static bool close_section(H h) {
    for (auto &slot : local_handles)
        if (h == &slot && slot.section && slot.section->owner == now) {
            auto &s = *slot.section;
            slot = {};
            --s.handles;
            release_section(s);
            return true;
        }
    return false;
}
static void drop_sections(asi_desc *owner) {
    for (auto &v : local_views)
        if (v.section && v.section->owner == owner) v = {};
    for (auto &h : local_handles)
        if (h.section && h.section->owner == owner) h = {};
    for (auto &s : local_sections)
        if (s.owner == owner && owner) {
            put(s.raw);
            s = {};
        }
}
W(H, CreateFileMappingW, (H file, void *, u32 protection, u32 hi, u32 bytes, const wc *name)) {
    last_error = 87;
    if (!now || (u64)file != ~u64(0) || protection != 4 || hi || !bytes) return nullptr;
    size_t n = 0;
    while (name && n < 128 && name[n]) ++n;
    if (n == 128) return nullptr;
    LocalMapHandle *slot = nullptr;
    for (auto &h : local_handles)
        if (!h.section) {
            slot = &h;
            break;
        }
    last_error = 8;
    if (!slot) return nullptr;
    LocalSection *empty = nullptr;
    u64 used = 0;
    for (auto &s : local_sections) {
        if (!s.owner) {
            empty = &s;
            continue;
        }
        used += s.bytes;
        if (n && s.owner == now && !memcmp(s.name, name, n * sizeof(wc)) && !s.name[n]) {
            slot->section = &s;
            ++s.handles;
            last_error = 183;
            return slot;
        }
    }
    if (!empty || used + bytes > (8u << 20)) return nullptr;
    void *raw = get((size_t)bytes + 65535, true);
    if (!raw) return nullptr;
    auto &s = *empty;
    s.owner = now;
    s.raw = raw;
    s.base = (u8 *)(((u64)raw + 65535) & ~65535ull);
    s.handles = 1;
    s.bytes = bytes;
    if (n) memcpy(s.name, name, n * sizeof(wc));
    slot->section = &s;
    last_error = 0;
    return slot;
}
W(void *, MapViewOfFile, (H h, u32 access, u32 hi, u32 offset, size_t length)) {
    last_error = 6;
    for (auto &slot : local_handles)
        if (h == &slot && slot.section && slot.section->owner == now) {
            auto &s = *slot.section;
            last_error = 87;
            if (hi || offset % 65536 || offset >= s.bytes || length > s.bytes - offset ||
                !(access == 2 || access == 4 || access == 6 || access == 0xf001f))
                return nullptr;
            for (auto &v : local_views)
                if (!v.section) {
                    v = {&s, s.base + offset};
                    ++s.views;
                    last_error = 0;
                    return v.base;
                }
            last_error = 8;
            break;
        }
    return nullptr;
}
W(i32, UnmapViewOfFile, (const void *ptr)) {
    for (auto &v : local_views)
        if (v.section && ptr == v.base && v.section->owner == now) {
            auto &s = *v.section;
            v = {};
            --s.views;
            release_section(s);
            return 1;
        }
    last_error = 487;
    return 0;
}
