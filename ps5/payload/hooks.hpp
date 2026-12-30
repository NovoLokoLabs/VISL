// hooks for native plugins. Needs rd / wr / prd / pwr / logf / g_base / SH from the file that includes it (the payload,
// or test/hooks.cpp)
#pragma once
#include "x86.hpp"
#define SLOT(i) (PLUG_RVA + (uint32_t)(i) * (uint32_t)sizeof(vm_slot))
// The game's code reaches 2 GB. A mod in memory farther away gets a small jump of its own behind the slots.
#define FAR_JUMP(i) (PLUG_RVA + SLOT_N * (uint32_t)sizeof(vm_slot) + (uint32_t)(i) * 16u)
static_assert(SLOT_N * (sizeof(vm_slot) + 16) <= PLUG_HEAD, "room for the far jumps");
static bool slot_out(uint32_t i, vm_slot &s) { // the game's own bytes back, only if our jump is still there
    uint8_t b[8];
    if (s.n < 5 || s.n > 24 || !rd(s.rva, b, 8)) return false;
    const int32_t r = (int32_t)((int64_t)s.to - (int64_t)(g_base + s.rva + 5));
    if (b[0] != 0xe9 || memcmp(b + 1, &r, 4)) {
        logf("hook at %x: another payload changed it, it stays", s.rva);
        return false;
    }
    if (!wr(s.rva, s.was, 8) || !rd(s.rva, b, 8) || memcmp(b, s.was, 8)) return false;
    const uint32_t z = 0;
    wr(SLOT(i), &z, 4);
    logf("hook at %x is out", s.rva);
    return true;
}
static int slot_in(uint32_t i, uint32_t rva, uint64_t to, const uint8_t *want, uint32_t len) {
    if (rva < 0x1000 || rva >= g_book.edge(0x8F69000u)) return VISE_ERR_INVALID_ARG;
    vm_slot s;
    for (uint32_t k : {SITE,   SITE2,  SITE3,  SITE4,         SITE5,         SITE6,         SHOP1,
                       SHOP2,  ROWS,   QUIET,  RACK[0].rva(), RACK[1].rva(), RACK[2].rva(), RACK[3].rva(),
                       GLASS1, GLASS2, GLASS3, WHO[0][0],     WHO[1][0],     WHO[2][0]})
        if (k == rva || spot_at(rva)) {
            logf("hook at %x: VISL itself is there", rva);
            return VISE_ERR_ALREADY_REGISTERED;
        }
    for (uint32_t k = 0; k < SLOT_N; k++)
        if (rd(SLOT(k), &s, sizeof s) && s.live && (k == i || (rva < s.rva + s.n && s.rva < rva + 24)))
            return VISE_ERR_ALREADY_REGISTERED;
    uint8_t b[40], c[8];
    if (!rd(rva, b, sizeof b)) return VISE_ERR_UNAVAILABLE;
    if (len > 32 || memcmp(b, want, len)) {
        logf("hook at %x: the game function is not the one the plugin was built for", rva);
        return VISE_ERR_NOT_FOUND;
    }
    if (b[0] == 0xe9 || b[0] == 0xff || b[0] == 0xcc) {
        logf("hook at %x: another payload is already there", rva);
        return VISE_ERR_NOT_SUPPORTED;
    }
    memset(&s, 0, sizeof s);
    int took = 0;
    const int n =
        x86::move(b, sizeof b, g_base + rva, g_base + SLOT(i) + offsetof(vm_slot, code), s.code, sizeof s.code, took);
    if (!n) {
        logf("hook at %x: the first instructions of that function cannot be moved", rva);
        return VISE_ERR_NOT_SUPPORTED;
    }
    if (to < 0x10000 || to >> 47) return VISE_ERR_INVALID_ARG;
    int64_t d = (int64_t)to - (int64_t)(g_base + rva + 5);
    if (d != (int32_t)d) {
        uint8_t j[16] = {0xff, 0x25, 0, 0, 0, 0}, c2[16];
        memcpy(j + 6, &to, 8);
        if (!wr(FAR_JUMP(i), j, 16) || !rd(FAR_JUMP(i), c2, 16) || memcmp(j, c2, 16)) return VISE_ERR_UNAVAILABLE;
        to = g_base + FAR_JUMP(i);
        d = (int64_t)to - (int64_t)(g_base + rva + 5);
        if (d != (int32_t)d) return VISE_ERR_INVALID_ARG;
    }
    const int32_t r = (int32_t)d;
    memcpy(s.was, b, 24);
    s.rva = rva;
    s.n = (uint32_t)took;
    s.to = to;
    s.live = 1;
    b[0] = 0xe9;
    memcpy(b + 1, &r, 4);
    if (!wr(SLOT(i), &s, sizeof s) || !wr(rva, b, 8) || !rd(rva, c, 8) || memcmp(b, c, 8)) {
        wr(rva, s.was, 8);
        s.live = 0;
        wr(SLOT(i), &s, 4);
        return VISE_ERR_UNAVAILABLE;
    }
    logf("hook at %x is in (%d bytes moved)", rva, took);
    return VISE_OK;
}
static void hook_service() { // called often: the game's script waits for the answer
    struct {
        uint32_t seq, ack, drop, op, slot, len;
        int32_t res;
        uint32_t pad;
        uint64_t rva, to, back;
        uint8_t want[32];
    } q;
    static_assert(offsetof(vm_shared, hk_want) - offsetof(vm_shared, hk_seq) == 56 && sizeof q == 88,
                  "order of the hook letter");
    uint32_t k[2];
    if (!prd(SH(plug_magic), k, 4) || k[0] != PLUG_MAGIC || !prd(SH(hk_seq), k, 8) || k[0] == k[1] ||
        !prd(SH(hk_seq), &q, sizeof q) || q.slot >= SLOT_N)
        return;
    uint64_t at = 0;
    vm_slot s;
    int32_t r = VISE_ERR_NOT_SUPPORTED;
    if (!prd(SH(plug_at), &at, 8) || at != g_base + PLUG_RVA) at = 0;
    if (at && q.op == 1)
        r = q.rva > 0xffffffffull ? VISE_ERR_INVALID_ARG : slot_in(q.slot, (uint32_t)q.rva, q.to, q.want, q.len);
    else if (at && q.op == 2)
        r = !rd(SLOT(q.slot), &s, sizeof s)  ? VISE_ERR_UNAVAILABLE
            : !s.live || slot_out(q.slot, s) ? VISE_OK
                                             : VISE_ERR_UNAVAILABLE;
    pwr(g_base + SH(hk_res), &r, 4);
    pwr(g_base + SH(hk_ack), &q.seq, 4);
    if (q.op == 1 && !r && (usleep(2000), u32_of(SH(hk_drop)) == q.seq) && rd(SLOT(q.slot), &s, sizeof s) && s.live)
        slot_out(q.slot, s);
}
static bool hooks_clear() { // before the plugins' memory gets new content
    uint8_t b;
    if (!rd(PLUG_RVA, &b, 1)) return true;
    bool ok = true, any = false;
    vm_slot s;
    for (uint32_t i = 0; i < SLOT_N; i++)
        if (rd(SLOT(i), &s, sizeof s) && s.live) {
            any = true;
            ok = slot_out(i, s) && ok;
        }
    if (any) usleep(300000);
    return ok;
}
