// Read-only resources from the current plugin's own image. No external module
// lookup.
struct KResources {
    const u8 *p;
    u32 total, base, bytes;
    u32 word(u32 off) const {
        u32 v;
        memcpy(&v, p + off, 4);
        return v;
    }
    u16 half(u32 off) const {
        u16 v;
        memcpy(&v, p + off, 2);
        return v;
    }
    bool section(u32 off, u32 n) const {
        return off <= bytes && n <= bytes - off;
    }
    bool start(H mod) {
        if (!now || !now->image || (mod && (u64)mod != now->image) || now->size < 256 || now->size > 0xffffffffu)
            return false;
        p = (const u8 *)now->image;
        total = (u32)now->size;
        if (half(0) != 0x5a4d) return false;
        u32 nt = word(60);
        if (nt > total - 160 || word(nt) != 0x4550 || half(nt + 24) != 0x20b) return false;
        base = word(nt + 152);
        bytes = word(nt + 156);
        return base && bytes >= 16 && base < total && bytes <= total - base;
    }
    bool match(u32 id, const wc *name) const {
        if (!name) return true;
        if ((u64)name <= 65535) return id == (u64)name;
        if (!(id >> 31)) return false;
        u32 off = id & 0x7fffffff;
        if (!section(off, 2)) return false;
        u32 n = half(base + off);
        if (n > 128 || !section(off + 2, 2 * n)) return false;
        for (u32 i = 0; i < n; i++) {
            u16 x = half(base + off + 2 + i * 2), y = name[i];
            if (!y || ((x < 128 && y < 128) ? low((char)x) != low((char)y) : x != y)) return false;
        }
        return !name[n];
    }
    H find(const wc *name, const wc *type) const {
        const wc *keys[3] = {type, name, nullptr};
        u32 off = 0;
        for (u32 depth = 0; depth < 3; depth++) {
            if (!section(off, 16)) return nullptr;
            u32 n = half(base + off + 12) + half(base + off + 14);
            off += 16;
            if (n > 4096 || !section(off, n * 8)) return nullptr;
            bool ok = false;
            for (u32 i = 0; i < n; i++) {
                u32 a = base + off + i * 8;
                if (!match(word(a), keys[depth])) continue;
                u32 entry = word(a + 4);
                if ((entry >> 31) != (depth < 2)) return nullptr;
                off = entry & 0x7fffffff;
                ok = true;
                break;
            }
            if (!ok) return nullptr;
        }
        if (!section(off, 16)) return nullptr;
        return (H)(p + base + off);
    }
    u32 length(H entry) const {
        u64 off = (u64)entry - (u64)p - base;
        if (off > bytes - 16) return 0;
        u32 a = word(base + off), n = word(base + off + 4);
        return a >= base && section(a - base, n) ? n : 0;
    }
};
W(H, FindResourceW, (H mod, const wc *name, const wc *type)) {
    KResources r;
    H entry = r.start(mod) && name && type ? r.find(name, type) : nullptr;
    if (entry && r.length(entry)) return entry;
    kerr(1813);
    return nullptr;
}
W(u32, SizeofResource, (H mod, H entry)) {
    KResources r;
    return r.start(mod) ? r.length(entry) : 0;
}
W(H, LoadResource, (H mod, H entry)) {
    KResources r;
    if (!r.start(mod) || !r.length(entry)) return nullptr;
    return (H)(r.p + r.word((u64)entry - (u64)r.p));
}
W(H, LockResource, (H data)) {
    KResources r;
    if (!r.start(nullptr)) return nullptr;
    return (u64)data - (u64)r.p - r.base < r.bytes ? data : nullptr;
}
