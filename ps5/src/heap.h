#pragma once
// the memory mods get: blocks with a 16-byte head {size | used, size of the one before}, joined when freed; in pieces,
// a new one from the game when full. Free blocks hang in lists by size, so that a block is found at once however many
// there are (it was a walk through all of them: a quarter of the time of a mod's menu)
struct blk {
    u64 sz, prev;
    blk *up, *dn;
}; // up, dn: only in a free one, the free ones of about its size
struct piece {
    u8 *lo, *hi;
};
static piece pc[MORE_N + 1];
static u32 pc_n;
enum { BINS = 256 };
static blk *bins[BINS];
static u64 bin_on[BINS / 64];
static u32 h_mends;
static inline blk *nxt(blk *b) {
    return (blk *)((u8 *)b + (b->sz & ~15ull));
}
static inline u32 bin_of(u64 z) {
    if (z < 1024) return (u32)(z >> 4);
    const u32 l = 63 - (u32)__builtin_clzll(z), i = 64 + (l - 10) * 8 + (u32)(z >> (l - 3) & 7);
    return i < BINS ? i : BINS - 1;
}
static void bin_in(blk *b) {
    const u32 i = bin_of(b->sz);
    b->up = 0;
    b->dn = bins[i];
    if (bins[i]) bins[i]->up = b;
    bins[i] = b;
    bin_on[i >> 6] |= 1ull << (i & 63);
}
static bool in_pieces(const void *q) {
    for (u32 i = 0; i < pc_n; i++)
        if ((const u8 *)q >= pc[i].lo && (const u8 *)q < pc[i].hi) return true;
    return false;
}
static bool bin_good(blk *b) {
    return (b->up ? in_pieces(b->up) && b->up->dn == b : bins[bin_of(b->sz)] == b) &&
           (!b->dn || (in_pieces(b->dn) && b->dn->up == b));
}
static void bin_mend() { // a mod wrote into memory it had given back: the lists are made anew from the heads
    h_mends++;
    for (auto &x : bins) x = 0;
    for (auto &x : bin_on) x = 0;
    for (u32 i = 0; i < pc_n; i++)
        for (blk *b = (blk *)pc[i].lo; (u8 *)b < pc[i].hi - 32 && b->sz >= 32 && b->sz < (1ull << 32); b = nxt(b))
            if (!(b->sz & 1)) bin_in(b);
}
static bool bin_out(blk *b) { // false: the lists were made anew, look again
    if (!bin_good(b)) {
        bin_mend();
        if (!bin_good(b)) return false;
    }
    const u32 i = bin_of(b->sz);
    if (b->up)
        b->up->dn = b->dn;
    else
        bins[i] = b->dn;
    if (b->dn) b->dn->up = b->up;
    if (!bins[i]) bin_on[i >> 6] &= ~(1ull << (i & 63));
    return true;
}
static void piece_add(u64 at, u64 n) {
    at = (at + 15) & ~15ull;
    n = (n - 16) & ~15ull;
    piece &p = pc[pc_n];
    p.lo = (u8 *)at;
    p.hi = p.lo + n;
    blk *b = (blk *)p.lo;
    b->sz = n - 32;
    b->prev = 0;
    blk *e = (blk *)(p.hi - 32);
    e->sz = 32 | 1;
    e->prev = b->sz;
    pc_n++;
    bin_in(b);
}
static void heap_init() {
    pc_n = 0;
    S.heap_used = 0;
    for (auto &x : bins) x = 0;
    for (auto &x : bin_on) x = 0;
    piece_add(S.heap, S.heap_sz);
    for (u32 i = 0; i < S.more_n && i < MORE_N; i++) piece_add(S.more[i], S.more_sz[i]);
}
static blk *bin_find(u64 need) {
    const u32 i = bin_of(need);
    u32 n = 0;
    for (blk *b = bins[i]; b && n < 16; b = b->dn, n++) {
        if (!in_pieces(b)) {
            bin_mend();
            return bin_find(need);
        }
        if (b->sz >= need) return b;
    }
    for (u32 k = i + 1; k < BINS;) {
        const u64 m = bin_on[k >> 6] >> (k & 63);
        if (!m) {
            k = (k | 63) + 1;
            continue;
        }
        return bins[k + (u32)__builtin_ctzll(m)];
    } // all of these are big enough
    if (n == 16)
        for (blk *b = bins[i]; b; b = b->dn) {
            if (!in_pieces(b)) {
                bin_mend();
                return bin_find(need);
            }
            if (b->sz >= need) return b;
        }
    return 0;
}
static void *heap_take(u64 need) {
    blk *b = 0;
    for (int t = 0; t < 4; t++) {
        b = bin_find(need);
        if (!b) return 0;
        if (bin_out(b)) break;
        b = 0;
    }
    if (!b) return 0;
    if (b->sz - need >= 64) {
        blk *r = (blk *)((u8 *)b + need);
        r->sz = b->sz - need;
        r->prev = need;
        nxt(r)->prev = r->sz;
        b->sz = need;
        bin_in(r);
    }
    S.heap_used += (u32)b->sz;
    if (S.heap_used > S.heap_peak) S.heap_peak = S.heap_used;
    b->sz |= 1;
    return (u8 *)b + 16;
}
static void heap_give(void *q) {
    if (!in_pieces(q)) return;
    blk *b = (blk *)((u8 *)q - 16);
    if (!(b->sz & 1)) return;
    b->sz &= ~15ull;
    S.heap_used -= (u32)b->sz; // given back twice: nothing
    blk *n = nxt(b);
    if (!(n->sz & 1) && bin_out(n)) b->sz += n->sz;
    if (b->prev) {
        blk *w = (blk *)((u8 *)b - b->prev);
        if (!(w->sz & 1) && bin_out(w)) {
            w->sz += b->sz;
            b = w;
        }
    }
    nxt(b)->prev = b->sz;
    bin_in(b);
}
