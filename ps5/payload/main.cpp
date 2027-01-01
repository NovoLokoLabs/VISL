// VISL: runs GTA VI PC script mods (VISE Luau) on the PS5. PPSA38500, PPSA01547 and PPSA29660, made for 01.002.001.
//  - web app on port 9470 + home screen icon: which mods are on (/data/vi-loader/enabled.txt)
//  - when the game has finished starting: own memory in the game, core image, natives table, hook at the script
//  interpreter, mods
// Never stops or debugs the game (no ptrace, no SIGSTOP).
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/sysctl.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/user.h>
#include <time.h>
extern "C" {
#include <ps5/kernel.h>
#include <ps5/klog.h>
}
#include "web.hpp"
#include "vise.h"
#include "sound.hpp"
#include "../build/ps5/image.h"
extern "C" {
extern const uint8_t img_bin[], img_end[], rel_bin[], nat_bin[], nat_end[], stub_bin[], stub_end[], bigmap_bin[],
    bigmap_end[], saves_bin[], saves_end[], win_bin[], win_end[], winvh_bin[], winvh_end[], iconelf[], iconelf_end[];
}
#define INC(n, e, f)                                                                                                   \
    __asm__(".section .rodata\n.global " #n "\n.global " #e "\n.balign 16\n" #n ":\n.incbin \"" f "\"\n" #e            \
            ":\n.previous\n")
INC(img_bin, img_end, "build/ps5/image.bin");
INC(rel_bin, rel_end, "build/ps5/reloc.bin");
INC(nat_bin, nat_end, "build/natives.bin");
INC(stub_bin, stub_end, "build/ps5/stub.bin");
INC(bigmap_bin, bigmap_end, "build/ps5/bigmap.bin");
INC(saves_bin, saves_end, "build/ps5/saves.bin");
INC(win_bin, win_end, "build/win.visl");
INC(winvh_bin, winvh_end, "build/winvh.visl");
INC(iconelf, iconelf_end, "build/visl-icon.elf");
typedef struct {
    char pad[45];
    char msg[3075];
} notify_t;
extern "C" int sceKernelSendNotificationRequest(int, notify_t *, size_t, int);
extern "C" int sceKernelGetAppInfo(pid_t, void *);
std::string g_dir = "/data/visl";
static FILE *g_log;
void logf(const char *fmt, ...) {
    char b[1200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    char tm[16];
    const time_t now = time(0);
    snprintf(tm, sizeof tm, "%02d:%02d:%02d ", (int)(now / 3600 % 24), (int)(now / 60 % 60), (int)(now % 60));
    memmove(b + 9, b, sizeof b - 10);
    memcpy(b, tm, 9);
    b[sizeof b - 1] = 0;
    std::lock_guard<std::mutex> l(g_mu);
    g_lines.push_back(b);
    if (g_lines.size() > 200) g_lines.pop_front();
    if (g_log) {
        fprintf(g_log, "%s\n", b);
        fflush(g_log);
    }
    klog_printf("[visl] %s\n", b);
}
static void state(const char *s) {
    std::lock_guard<std::mutex> l(g_mu);
    g_state = s;
}
// what the player sees: one emoji and a title, then one short line. What is switched off on the way is kept for the one
// message at the end
static std::string g_off;
static void off(const char *what) {
    if (g_off.find(what) == std::string::npos) g_off += (g_off.empty() ? "" : ", ") + std::string(what);
}
static void notify(const char *fmt, ...) {
    static notify_t n;
    va_list ap;
    memset(&n, 0, sizeof n);
    va_start(ap, fmt);
    vsnprintf(n.msg, 2000, fmt, ap);
    va_end(ap);
    std::string t = n.msg;
    for (auto &c : t)
        if (c == '\n') c = '|';
    logf("NOTE %s", t.c_str());
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}
static int64_t now_ms() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// ---- the game process
static bool title_is(pid_t pid) {
    uint8_t i[0x100];
    memset(i, 0, sizeof i);
    if (sceKernelGetAppInfo(pid, i)) return false;
    for (size_t k = 0; k + 9 <= sizeof i; k++)
        for (int t = 0; t < 3; t++)
            if (!memcmp(i + k, TITLES[t], 9)) {
                g_title = t;
                return true;
            }
    return false;
}
static pid_t find_game() {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t sz = 0;
    pid_t r = -1;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return -1;
    sz += 4096;
    uint8_t *b = (uint8_t *)malloc(sz);
    if (!b) return -1;
    if (!sysctl(mib, 4, b, &sz, NULL, 0))
        for (uint8_t *p = b; p < b + sz;) {
            kinfo_proc *k = (kinfo_proc *)p;
            if (k->ki_structsize <= 0) break;
            p += k->ki_structsize;
            if (k->ki_pid > 0 && !strncmp(k->ki_comm, "eboot.bin", 9) && title_is(k->ki_pid)) {
                r = k->ki_pid;
                break;
            }
        }
    free(b);
    return r;
}
static bool alive(pid_t pid) {
    return find_game() == pid;
}
static uint64_t g_dmap, g_cr3, g_base;
static pid_t g_pid;
static bool get_cr3(pid_t pid) {
    intptr_t p = kernel_get_proc(pid);
    if (!p || !KERNEL_OFFSET_VMSPACE_VM_PMAP) return false;
    uint64_t v = (uint64_t)kernel_getlong(p + KERNEL_OFFSET_PROC_P_VMSPACE), d[2];
    if (!v || kernel_copyout((intptr_t)(v + KERNEL_OFFSET_VMSPACE_VM_PMAP + 32), d, sizeof d)) return false;
    g_dmap = d[0] - d[1];
    g_cr3 = d[1];
    return g_cr3 != 0;
}
static uint64_t v2p(uint64_t va, uint64_t *lim) {
    uint64_t e = g_cr3 & 0x000ffffffffff000ull;
    for (int sh = 39; sh >= 12; sh -= 9) {
        e = (uint64_t)kernel_getlong((intptr_t)(g_dmap + e + ((va >> sh) & 0x1ff) * 8));
        if (!(e & 1) || (e & 0x000ffffffffff000ull) >= 1ull << 40) return ~0ull;
        if ((e & 0x80) || sh == 12) {
            e &= (1ull << 52) - (1ull << sh);
            e |= va & ((1ull << sh) - 1);
            *lim = (e | ((1ull << sh) - 1)) + 1;
            return e;
        }
        e &= 0x000ffffffffff000ull;
    }
    return ~0ull;
}
static bool rw(uint64_t rva, void *buf, size_t len, bool wr) {
    uint8_t *p = (uint8_t *)buf;
    uint64_t va = g_base + rva;
    while (len) {
        uint64_t lim = 0, pa = v2p(va, &lim);
        if (pa == ~0ull || lim <= pa) return false;
        size_t c = std::min<size_t>(
            {(size_t)(lim - pa), len,
             0x1000}); /* 4 KB at most: the SDK copies through a pipe, 8 KB or more waits forever in it */
        if (wr ? kernel_copyin(p, (intptr_t)(g_dmap + pa), c) : kernel_copyout((intptr_t)(g_dmap + pa), p, c))
            return false;
        va += c;
        p += c;
        len -= c;
    }
    return true;
}
static bool rd(uint64_t a, void *b, size_t n) {
    return rw(a, b, n, false);
}
static bool wr(uint64_t a, const void *b, size_t n) {
    return rw(a, (void *)b, n, true);
}
static uint64_t sym(const char *const *mods, const char *name) {
    for (; *mods; mods++) {
        uint32_t h = 0;
        if (kernel_dynlib_handle(g_pid, *mods, &h) || !h) continue;
        intptr_t a = kernel_dynlib_dlsym(g_pid, h, name);
        if (a > 0) return (uint64_t)a;
    }
    return 0;
}

// ---- into the game
#include "book.hpp"
INC(prints_bin, prints_end, "build/prints.bin");
INC(known_bin, known_end, "build/known.bin");
INC(sites_bin, sites_end, "build/ps5/sites.bin");
extern "C" {
extern const uint8_t prints_bin[], prints_end[], known_bin[], sites_bin[];
}
static book::Book g_book; // every place below goes through it
static inline uint32_t at(uint32_t v) {
    return g_book.at(v);
}
#define SITE at(0xF8ECA0u)              /* start of the script interpreter */
#define ST g_book.edge(0xE7C5580u)      /* 40 free bytes behind the game's data, zero again afterwards */
#define PAD0_H (at(0xE063630u) + 0x5b0) /* the game's controller handle */
#define MODS_N at(0xD797178u)           /* filled once the game has finished starting */
#define GAME_MS at(0xE799610u)          /* the game's clock in ms */
#define SH(f) (VM_RVA + (uint32_t)offsetof(vm_shared, f))
static const uint8_t ORIG[8] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56};
static bool hook_set(uint32_t at, uint32_t to) {
    uint8_t b[8];
    memcpy(b, ORIG, 8);
    if (to) {
        int32_t r = (int32_t)(to - (at + 5));
        b[0] = 0xe9;
        memcpy(b + 1, &r, 4);
        b[5] = 0x90;
    }
    uint8_t c[8];
    return wr(at, b, 8) && rd(at, c, 8) && !memcmp(b, c, 8);
}
static uint32_t hook_target(uint32_t at) {
    uint8_t b[8];
    int32_t r;
    if (!rd(at, b, 8)) return 1;
    if (!memcmp(b, ORIG, 8)) return 0;
    if (b[0] != 0xe9) return 1;
    memcpy(&r, b + 1, 4);
    return at + 5 + r;
}
static uint32_t site_target() {
    return hook_target(SITE);
}
#define SITE2                                                                                                          \
    at(0x51A870u) /* last step of the animation: the finished frame goes onto the skeleton (same first 8 bytes) */
#define SITE3                                                                                                          \
    at(0x4C56A0u) /* a character's finished frame is ready: where the pose goes in, as VISE does (same first 8 bytes)  \
                   */
struct who_t {
    struct row {
        uint32_t a, b;
        uint32_t operator[](int k) const {
            return k ? b : at(a);
        }
    };
    row operator[](int i) const {
        static const row R[3] = {{0x6C3A540u, VM_PED1_ENTRY}, {0x6C59CB0u, VM_PED2_ENTRY}, {0x6D98BF0u, VM_VEH_ENTRY}};
        return R[i];
    }
};
static const who_t WHO; /* the game makes a person (two commands) or a car: only when a mod wants a say */
#define SITE5                                                                                                          \
    at(0x894FB40u) /* the clothes of a character (job: +0x28 frame, +0x30 its list, +0x38 owner): only when a mod      \
                      holds a pose the clothes shall follow */
static bool cloth_hook() {
    uint8_t b[16];
    static const uint8_t want[16] = {0x4c, 0x8b, 0x67, 0x38, 0x48, 0x8b, 0x4f, 0x28,
                                     0x48, 0x8b, 0x57, 0x30, 0xbf, 1,    0,    0}; // reads exactly those three
    return !hook_target(SITE5) && rd(SITE5 + 0x2d, b, 16) && !memcmp(b, want, 16) && hook_set(SITE5, VM_CLOTH_ENTRY);
}
#define SHOP1 at(0x6BF4AE0u) /* a script of the game asks for a list of items (gun shop) */
#define SHOP2 at(0x6BF1220u) /* a script of the game asks if an item is blocked: starts with other bytes */
static const uint8_t ORIG2[8] = {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x83, 0x7f};
static uint32_t shop2_target() {
    uint8_t b[8];
    int32_t r;
    if (!SHOP2 || !rd(SHOP2, b, 8)) return 1;
    if (!memcmp(b, ORIG2, 8)) return 0;
    if (b[0] != 0xe9) return 1;
    memcpy(&r, b + 1, 4);
    return SHOP2 + 5 + r;
}
static bool shop2_set(uint32_t to) {
    uint8_t b[8], c[8];
    memcpy(b, ORIG2, 8);
    if (to) {
        const int32_t r = (int32_t)(to - (SHOP2 + 5));
        b[0] = 0xe9;
        memcpy(b + 1, &r, 4);
        b[5] = 0x90;
    }
    return wr(SHOP2, b, 8) && rd(SHOP2, c, 8) && !memcmp(b, c, 8);
}
static bool shop_hook() {
    return SHOP1 && !hook_target(SHOP1) && !shop2_target() && shop2_set(VM_BLOCK_ENTRY) &&
           hook_set(SHOP1, VM_LIST_ENTRY);
}
// the shelves of a store: four commands of its script. {place, ours, its first 8 bytes}
struct rack_site {
    uint32_t a, to;
    uint8_t was[8];
    uint32_t rva() const {
        return at(a);
    }
    uint32_t target() const {
        uint8_t b[8];
        int32_t r;
        if (!rva() || !rd(rva(), b, 8)) return 1;
        if (!memcmp(b, was, 8)) return 0;
        if (b[0] != 0xe9) return 1;
        memcpy(&r, b + 1, 4);
        return rva() + 5 + r;
    }
    bool set(bool in) const {
        uint8_t b[8], c[8];
        memcpy(b, was, 8);
        if (in) {
            const int32_t r = (int32_t)(to - (rva() + 5));
            b[0] = 0xe9;
            memcpy(b + 1, &r, 4);
            b[5] = 0x90;
        }
        return wr(rva(), b, 8) && rd(rva(), c, 8) && !memcmp(b, c, 8);
    }
    bool ours() const {
        const uint32_t t = target();
        return t >= VM_RVA && t < VM_RVA + VM_SIZE;
    }
};
#define PUSHES {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56}
static const rack_site RACK[4] = {{0x6C9F650u, VM_RACK4_ENTRY, PUSHES},
                                  {0x6CA17B0u, VM_RACK3_ENTRY, {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x83}},
                                  {0x6C9E180u, VM_RACK2_ENTRY, PUSHES},
                                  {0x6C9F050u, VM_RACK1_ENTRY, PUSHES}};
#define ROWS                                                                                                           \
    at(0x52BF075u) /* the Settings menu: the game's rows of a page are made. another payload has its jump right in     \
                      front of this, both work together */
static const uint8_t ROWS_WAS[8] = {0x41, 0x8b, 0x94, 0x24, 0x1c, 0x02, 0, 0};
#define QUIET                                                                                                          \
    at(0x6D9CD9u) /* how loud a radio station is. another payload's two changes for its own station stand behind this, \
                     both work together */
static const uint8_t QUIET_WAS[7] = {0x48, 0x8b, 0x85, 0x50, 0xfd, 0xff, 0xff};
static uint32_t quiet_target() {
    uint8_t b[7];
    int32_t r;
    if (!QUIET || !rd(QUIET, b, 7)) return 1;
    if (!memcmp(b, QUIET_WAS, 7)) return 0;
    if (b[0] != 0xe9) return 1;
    memcpy(&r, b + 1, 4);
    return QUIET + 5 + r;
}
static bool quiet_set(bool in) {
    uint8_t b[7], c[7];
    memcpy(b, QUIET_WAS, 7);
    if (in) {
        const int32_t r = (int32_t)(VM_QUIET_ENTRY - (QUIET + 5));
        b[0] = 0xe9;
        memcpy(b + 1, &r, 4);
        memset(b + 5, 0x90, 2);
    }
    return wr(QUIET, b, 7) && rd(QUIET, c, 7) && !memcmp(b, c, 7);
}
static uint32_t rows_target() {
    uint8_t b[8];
    int32_t r;
    if (!ROWS || !rd(ROWS, b, 8)) return 1;
    if (!memcmp(b, ROWS_WAS, 8)) return 0;
    if (b[0] != 0xe9) return 1;
    memcpy(&r, b + 1, 4);
    return ROWS + 5 + r;
}
static bool rows_set(bool in) {
    uint8_t b[8], c[8];
    memcpy(b, ROWS_WAS, 8);
    if (in) {
        const int32_t r = (int32_t)(VM_ROWS_ENTRY - (ROWS + 5));
        b[0] = 0xe9;
        memcpy(b + 1, &r, 4);
        memset(b + 5, 0x90, 3);
    }
    return wr(ROWS, b, 8) && rd(ROWS, c, 8) && !memcmp(b, c, 8);
}
static void quiet_out() {
    const uint32_t t = quiet_target();
    if (t >= VM_RVA && t < VM_RVA + VM_SIZE) quiet_set(false);
}
static void rows_out() {
    const uint32_t t = rows_target();
    if (t >= VM_RVA && t < VM_RVA + VM_SIZE) rows_set(false);
}
static bool rows_hook() {
    uint8_t b = 0;
    return !rows_target() && rd(ROWS - 5, &b, 1) && b == 0xe8 && rows_set(true);
}
static void rack_out() {
    for (auto &r : RACK)
        if (r.ours()) r.set(false);
}
static bool rack_hook() {
    for (auto &r : RACK)
        if (r.target()) return false;
    for (auto &r : RACK)
        if (!r.set(true)) {
            rack_out();
            return false;
        }
    return true;
}
#define GLASS1 at(0x177B520u) /* a window of a car is hit */
#define GLASS2 at(0x1770C50u) /* may this piece of a car be hit */
#define GLASS3 at(0x4050690u) /* the piece itself: starts with other bytes */
static const uint8_t ORIG3[8] = {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x89, 0xd1};
static uint32_t glass3_target() {
    uint8_t b[8];
    int32_t r;
    if (!GLASS3 || !rd(GLASS3, b, 8)) return 1;
    if (!memcmp(b, ORIG3, 8)) return 0;
    if (b[0] != 0xe9) return 1;
    memcpy(&r, b + 1, 4);
    return GLASS3 + 5 + r;
}
static bool glass3_set(uint32_t to) {
    uint8_t b[8], c[8];
    memcpy(b, ORIG3, 8);
    if (to) {
        const int32_t r = (int32_t)(to - (GLASS3 + 5));
        b[0] = 0xe9;
        memcpy(b + 1, &r, 4);
        b[5] = 0x90;
    }
    return wr(GLASS3, b, 8) && rd(GLASS3, c, 8) && !memcmp(b, c, 8);
}
static bool glass_hook() {
    return GLASS1 && GLASS2 && !hook_target(GLASS1) && !hook_target(GLASS2) && !glass3_target() &&
           glass3_set(VM_GPIECE_ENTRY) && hook_set(GLASS2, VM_GMAY_ENTRY) && hook_set(GLASS1, VM_GHIT_ENTRY);
}
#define SITE6 at(0x1F6B340u) /* the words of a label: only when a mod has words for a label the game does not have */
static bool text_ours() {
    uint8_t c[8];
    int32_t r;
    if (!SITE6 || !rd(SITE6 + 8, c, 8) || c[0] != 0xe9) return false;
    memcpy(&r, c + 1, 4);
    const uint32_t t = SITE6 + 13 + r;
    return t >= VM_RVA && t < VM_RVA + VM_SIZE;
}
static void text_out() {
    static const uint8_t was[8] = {0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec};
    if (text_ours()) wr(SITE6 + 8, was, 8);
}
static bool text_hook() {
    // another payload has a jump at the start (its own rows' names) and its code comes back 8 bytes in: ours goes
    // there, so both work, in any order
    if (text_ours()) return true;
    uint8_t b[17], c[8];
    uint64_t v = 0;
    static const uint8_t want[17] = {0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x48,
                                     0x49, 0x89, 0xcf, 0x49, 0x89, 0xfe, 0x89, 0x75};
    if (!SITE6 || !rd(SITE6, c, 8) || !rd(SITE6 + 8, b, 17) || memcmp(b, want, 17) ||
        (memcmp(c, ORIG, 8) && c[0] != 0xe9) || !rd(at(0xA3B7D20u) + 16, &v, 8) || v != g_base + at(0x8BCDBE0u))
        return false;
    const int32_t r = (int32_t)(VM_TEXT_ENTRY - (SITE6 + 13));
    memcpy(c, want, 8);
    c[0] = 0xe9;
    memcpy(c + 1, &r, 4);
    return wr(SITE6 + 8, c, 8) && text_ours();
}
#include "spots.hpp"
#define SITE3_OLD (g_book.known ? 0x26AA6C0u : 0u) /* VISL up to 0.5.8 */
#define MEM_SLOT (at(0xA2901B8u) + 0x248)          /* the "memory:" reader's function table: start reading */
#define MEM_GO at(0x83FF820u)
static bool mem_hook(bool in) { // reads out of memory wait until their place in memory is there (vm_mem_go in model.h)
    uint64_t v = 0;
    const uint64_t own = g_base + MEM_GO, us = g_base + VM_MEM_GO;
    if (!rd(MEM_SLOT, &v, 8)) return false;
    if (v == (in ? us : own)) return true;
    if (in ? v != own : v < g_base + VM_RVA || v >= g_base + VM_RVA + VM_SIZE)
        return !in; // not as expected / not ours: hands off
    const uint64_t to = in ? us : own;
    return wr(MEM_SLOT, &to, 8) && rd(MEM_SLOT, &v, 8) && v == to;
}
// the game's reader of texture pixels: ours in front, only the file with the mod textures goes to vm_tex_go (tex.h).
// The small code stays in when VISL goes, the game may still want those textures.
#define SITE4 at(0x8E0800u)
static bool tex_stub(uint8_t *c) { // the small code as this VISL writes it: ours? to vm_tex_go (nobody there: back) :
                                   // somebody looks at the other reads? to vm_tex_swap : the 6 bytes, back to the game
    static const uint8_t C[] = {0x48, 0x3b, 0x3d, 0x59, 0,    0,    0,    0x75, 0x0f, 0x48, 0x8b, 0x05,
                                0x58, 0,    0,    0,    0x48, 0x85, 0xc0, 0x74, 0x02, 0xff, 0xe0, 0xc3,
                                0x48, 0x8b, 0x05, 0x51, 0,    0,    0,    0x48, 0x85, 0xc0, 0x74, 0x02,
                                0xff, 0xe0, 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0xe9};
    static_assert(sizeof C == VM_TEX_GAME + 7, "the game's own reader goes on there");
    memset(c, 0, 0x78);
    memcpy(c, C, sizeof C);
    const int32_t back = (int32_t)(SITE4 + 6 - (VM_TEX_STUB + sizeof C + 4));
    memcpy(c + sizeof C, &back, 4);
    c[0x60] = 1;
    return true;
}
static bool tex_hook() {
    if (!g_book.has("own textures")) return false;
    for (uint32_t f : {0x3817A40u, 0x84E06A0u, 0x2917FA0u, 0x219A830u, 0x17AC2F0u, 0x695730u}) {
        uint32_t v = 0;
        if (!rd(at(f), &v, 4) || v != (f == 0x2917FA0u ? 0x41574155u : 0xE5894855u)) {
            logf("textures: the game function at %x is not as expected (%x)", f, v);
            return false;
        }
    }
    const uint32_t t = hook_target(SITE4);
    if (t == VM_TEX_STUB) return true;
    if (t) return false;
    uint8_t c[0x78], d[0x78];
    return tex_stub(c) && wr(VM_TEX_STUB, c, sizeof c) && rd(VM_TEX_STUB, d, sizeof d) && !memcmp(c, d, sizeof c) &&
           hook_set(SITE4, VM_TEX_STUB);
}
static bool swap_hook() { // the small code of an older VISL (up to 0.7) stays as it is while the game runs: it may be
                          // in use right now, and it does not know of these
    uint8_t c[0x78], d[0x78];
    return tex_hook() && tex_stub(c) && rd(VM_TEX_STUB, d, sizeof d) && !memcmp(c, d, VM_TEX_GAME + 11);
}
static bool site_set(uint32_t to) { // 0: all hooks out (the pose ones only if they are ours)
    if (!to) {
        mem_hook(false);
        text_out();
        rack_out();
        rows_out();
        quiet_out();
        spots_out();
    }
    if (!to)
        for (uint32_t s :
             {SITE2, SITE3, SITE5, SITE6, SITE3_OLD, SHOP1, GLASS1, GLASS2, WHO[0][0], WHO[1][0], WHO[2][0]}) {
            uint32_t t = hook_target(s);
            if (t >= VM_RVA && t < VM_RVA + VM_SIZE) hook_set(s, 0);
        }
    if (const uint32_t t = to ? 0 : glass3_target(); t >= VM_RVA && t < VM_RVA + VM_SIZE) glass3_set(0);
    if (const uint32_t t = to ? 0 : shop2_target(); t >= VM_RVA && t < VM_RVA + VM_SIZE) shop2_set(0);
    return hook_set(SITE, to);
}
static uint32_t free_spot(size_t n) { // n + 32 zero bytes in the padding behind the game's code; places another payload
                                      // may use later come last
    const uint32_t lo_ = g_book.edge(0x8F692E0), len = g_book.edge(0x8F6C000) - lo_;
    if (!len || len > 0x4000) return 0;
    static uint8_t z[0x4000];
    if (!rd(lo_, z, len)) return 0;
    for (int pass = g_book.known ? 0 : 1; pass < 2; pass++) {
        size_t run = 0, lo = pass ? 0 : 0x8F6B3C0 - 0x8F692E0, hi = pass ? len : 0x8F6B700 - 0x8F692E0;
        for (size_t i = lo; i < hi; i++) {
            run = z[i] ? 0 : run + 1;
            if (run == n + 32) return lo_ + (uint32_t)((i - n - 15) & ~15ull);
        }
    }
    return 0;
}
#include "saves.hpp"
static uint32_t g_ring;
static bool g_ring_late; // data in story saves: where the game's saves are told
struct ost {
    uint64_t out;
    uint32_t req, pad;
    uint64_t res;
};
#define PH(n) (0x1122334455667700ull + (n))
static bool fill(std::vector<uint8_t> &s, uint64_t ph, uint64_t v) {
    for (size_t i = 0; i + 8 <= s.size(); i++)
        if (!memcmp(&s[i], &ph, 8)) {
            memcpy(&s[i], &v, 8);
            return true;
        }
    return false;
}
struct call {
    uint64_t fn, a[6], out, res;
}; // out: a value for the function to read and write, at OUT
#define OUT (g_base + ST)
static bool game_call(call &k) { // one system call on the script thread
    std::vector<uint8_t> s(stub_bin, stub_end), z(s.size(), 0);
    ost o = {k.out, 1, 0, 0}, c, zero = {};
    if (!rd(ST, &c, sizeof c)) return false;
    if (memcmp(&c, &zero, sizeof c)) {
        logf("the small work area is in use by another payload");
        return false;
    }
    const uint32_t cave = free_spot(s.size());
    if (!cave) {
        logf("no free spot for the starter");
        return false;
    }
    bool ok = fill(s, PH(0), g_base + ST) && fill(s, PH(7), k.fn);
    for (int i = 0; i < 6; i++) ok = ok && fill(s, PH(1 + i), k.a[i]);
    const int32_t back = (int32_t)(SITE + 6 - (cave + s.size()));
    memcpy(&s[s.size() - 4], &back, 4);
    if (!ok || !wr(cave, s.data(), s.size()) || !wr(ST, &o, sizeof o) || !site_set(cave)) {
        site_set(0);
        wr(ST, &zero, sizeof zero);
        wr(cave, z.data(), z.size());
        return false;
    }
    // the starter stays until the game runs a script: that can take minutes (logos, menus, loading a save)
    const int64_t t0 = now_ms();
    int64_t next = t0 + 2000, say = t0 + 10000;
    c = o;
    while (c.req != 2) {
        usleep(20000);
        const int64_t t = now_ms();
        if (t >= next) {
            next = t + 1000;
            if (!alive(g_pid)) {
                logf("the game closed before a script ran");
                return false;
            }
        }
        if (!rd(ST, &c, sizeof c)) return false;
        if (t >= say) {
            say = t + 15000;
            uint32_t ms = 0, md = 0;
            rd(GAME_MS, &ms, 4);
            rd(MODS_N, &md, 2);
            logf("waiting for the first script: %lld s, step %u, hook %s, game time %u, start value %u",
                 (long long)(t - t0) / 1000, c.req, site_target() == cave ? "there" : "CHANGED", ms, md);
        }
    }
    site_set(0);
    usleep(200000);
    wr(ST, &zero, sizeof zero);
    wr(cave, z.data(), z.size());
    logf("starter at %x: answer %llx, out %llx after %lld ms", cave, (unsigned long long)c.res,
         (unsigned long long)c.out, (long long)(now_ms() - t0));
    k.res = c.res;
    k.out = c.out;
    return true;
}
static bool clear_starter(uint32_t t) { // a starter left by a VISL that was closed while it waited
    std::vector<uint8_t> s(stub_bin, stub_end), c(s.size()), z(s.size(), 0);
    if (t < g_book.edge(0x8F692E0) || t + s.size() > g_book.edge(0x8F6C000) || !rd(t, c.data(), c.size())) return false;
    if (!fill(s, PH(0), g_base + ST) || memcmp(s.data(), c.data(), 40)) return false;
    site_set(0);
    usleep(500000);
    ost o = {};
    wr(ST, &o, sizeof o);
    wr(t, z.data(), z.size());
    logf("the starter from before is out");
    return true;
}
// what memory the game has left, and why it says no; everything it hands out here goes straight back
static void memory_report(uint64_t at, uint64_t end) {
    static const char *const K[] = {"libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx", 0};
    const uint64_t er = sym(K, "__error"), mm = sym(K, "mmap"), un = sym(K, "munmap");
    call k = {sym(K, "sceKernelAvailableFlexibleMemorySize"), {OUT}};
    if (k.fn && game_call(k))
        logf("MEM small pool free: %llu KB (%x)", (unsigned long long)k.out >> 10, (unsigned)k.res);
    k = {sym(K, "sceKernelAvailableDirectMemorySize"), {0, end, 0x4000, OUT + 16, OUT}};
    if (k.fn && game_call(k))
        logf("MEM big pool, largest free block: %llu KB (%x)", (unsigned long long)k.out >> 10, (unsigned)k.res);
    if (!er || !mm || !un) return;
    struct {
        const char *n;
        uint64_t a, len, prot, fl;
    } t[] = {{"16 KB anywhere", 0, 0x4000, 3, 0x1002},
             {"own size anywhere", 0, VM_SIZE, 3, 0x1002},
             {"16 KB behind the game", at, 0x4000, 3, 0x5012},
             {"384 KB behind the game", at, VM_SIZE, 3, 0x5012}};
    for (auto &q : t) {
        call m = {mm, {q.a, q.len, q.prot, q.fl, ~0ull, 0}};
        if (!game_call(m)) return;
        int e = 0;
        if (m.res == ~0ull) {
            call x = {er};
            if (!game_call(x)) return;
            kernel_proc_copyout(g_pid, (intptr_t)x.res, &e, 4);
            logf("MEM %s: no, error %d", q.n, e);
        } else {
            logf("MEM %s: yes, %llx", q.n, (unsigned long long)m.res);
            call f = {un, {m.res, q.len}};
            if (!game_call(f)) return;
            logf("MEM given back (%x)", (unsigned)f.res);
        }
    }
}
static uint64_t g_big_at, g_big_key, g_wide_at, g_wide_sz;
static uint64_t g_work, g_work_sz, g_more[MORE_N], g_grow[2];
static uint32_t g_more_sz[MORE_N], g_more_n, g_mdl_n;
static bool touch(uint64_t at, uint64_t n) {
    static uint8_t page[0x1000];
    for (uint64_t o = 0; o < n; o += sizeof page)
        if (kernel_proc_copyin(g_pid, page, (intptr_t)(at + o), std::min<uint64_t>(sizeof page, n - o))) {
            logf("memory at %llx not usable", (unsigned long long)(at + o));
            return false;
        }
    return true;
}
// natives, mailbox, Luau heap: from the game's main memory manager (the one behind its 0x5D0100), asked without the
// wrapper that stops the game when it is full.
static bool work_memory() {
    uint64_t o = 0, vt = 0, f = 0;
    if (!rd(at(0xE7911A8), &o, 8) || !o || !rd(o - g_base, &vt, 8) || vt < g_base || vt >= g_base + VM_RVA ||
        !rd(vt - g_base, &f, 8) || f < g_base || f >= g_base + g_book.edge(0x8F692E0)) {
        logf("the game's memory manager is not as expected (%llx %llx %llx)", (unsigned long long)o,
             (unsigned long long)vt, (unsigned long long)f);
        return false;
    }
    g_grow[0] = f;
    g_grow[1] = o;
    logf("memory manager %llx, function %llx", (unsigned long long)o, (unsigned long long)(f - g_base));
    static const std::vector<uint8_t> zero(0x10000, 0);
    for (uint64_t n : {(uint64_t)WK_SIZE}) {
        call k = {f, {o, n, 16}};
        if (!game_call(k)) return false;
        logf("work memory: %llu KB: %llx", (unsigned long long)n >> 10, (unsigned long long)k.res);
        if (!k.res || (k.res & 15)) continue;
        bool ok = true;
        for (uint64_t p = 0; p < n && ok; p += zero.size())
            ok = wr(k.res - g_base + p, zero.data(),
                    zero.size()); // through the page tables: a missing page is an error here, never a wait
        if (!ok) {
            logf("work memory is not all there");
            return false;
        }
        g_work = k.res;
        g_work_sz = n;
        g_more_n = 0;
        return true;
    }
    return false;
}
// The SDK looks the memory up in the game's own list, which the game may be changing right then: a "no" can be wrong
// (2026-12-30: no mods started), so it is asked again.
static int run_rights(uint64_t at, uint64_t n, int most = 40) {
    int e = -1, i = 0;
    for (; i < most; i++) {
        if (i) usleep(50000);
        e = kernel_mprotect(g_pid, (intptr_t)at, n, 7);
        if (!e) break;
    }
    if (i) logf("rights for %llx: %s after %d tries", (unsigned long long)at, e ? "refused" : "given", e ? i : i + 1);
    return e;
}
static bool own_memory() {
    static const char *const K[] = {"libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx", 0};
    uint8_t b;
    bool there = true;
    for (uint32_t o = 0; o < VM_SIZE && there; o += 0x4000) there = rd(VM_RVA + o, &b, 1);
    const uint64_t at = g_base + VM_RVA;
    if (!there) {
        const uint64_t mm = sym(K, "mmap");
        if (!mm) {
            logf("mmap not found");
            return false;
        }
        call m = {mm, {at, VM_SIZE, 3, 0x5012, ~0ull, 0}};
        if (!game_call(m)) return false; // exactly there, and only if nothing is there
        if (m.res != at) {
            logf("no memory for the core (%llx)", (unsigned long long)m.res);
            memory_report(at, 0x309600000);
            return false;
        }
    }
    uint32_t was = 0;
    if (there) rd(SH(magic), &was, 4);
    const int mp = run_rights(at, VM_SIZE, was == VM_MAGIC ? 1 : 40);
    if (!there && !touch(at, VM_SIZE)) return false;
    logf("own memory %llx, %u KB%s, protect %d", (unsigned long long)at, VM_SIZE >> 10, there ? " (from before)" : "",
         mp);
    if (mp) {
        uint32_t k = 0;
        if (!there || !rd(SH(magic), &k, 4) || k != VM_MAGIC) return false;
    } // -1 is normal here when the VISL from before ran in it: it has the rights already
    static const uint8_t T[] = {0xb8, 0x4c, 0x49, 0x56, 0x01, 0xc3}; // mov eax, 0x156494C; ret
    call t = {at + VM_SIZE - 64};
    if (!wr(VM_RVA + VM_SIZE - 64, T, sizeof T) || !game_call(t) || (uint32_t)t.res != 0x156494C) {
        logf("code in the own memory does not run");
        return false;
    }
    uint32_t m = 0;
    g_work = g_work_sz = 0;
    g_mdl_n = 0;
    if (there && rd(SH(mdl_magic), &m, 4) && m == MDL_MAGIC && rd(SH(mdl_n), &g_mdl_n, 4) && g_mdl_n <= MDL_N)
        logf("%u model files from before", g_mdl_n);
    else
        g_mdl_n = 0;
    m = 0;
    if (there && rd(SH(magic), &m, 4) && m == VM_MAGIC) {
        rd(SH(work), &g_work, 8);
        rd(SH(work_sz), &g_work_sz, 8);
        rd(SH(grow_fn), g_grow, 16);
        rd(SH(more), g_more, sizeof g_more);
        rd(SH(more_sz), g_more_sz, sizeof g_more_sz);
        rd(SH(more_n), &g_more_n, 4);
        if (g_more_n > MORE_N) g_more_n = 0;
    }
    g_big_at = g_big_key = 0;
    m = 0;
    if (there && rd(SH(big_magic), &m, 4) && m == BIG_MAGIC) {
        rd(SH(big_at), &g_big_at, 8);
        rd(SH(big_key), &g_big_key, 8);
    }
    g_wide_at = g_wide_sz = 0;
    m = 0;
    if (there && rd(SH(wide_magic), &m, 4) && m == WIDE_MAGIC) {
        rd(SH(wide_at), &g_wide_at, 8);
        rd(SH(wide_sz), &g_wide_sz, 8);
    }
    if (!g_work || !g_work_sz) g_mdl_n = 0;
    if (g_work && g_work_sz)
        logf("work memory from before: %llx, %u more pieces", (unsigned long long)g_work, g_more_n);
    else {
        if (!work_memory()) {
            logf("no work memory");
            memory_report(at, 0x309600000);
            return false;
        }
        m = VM_MAGIC;
        wr(SH(work), &g_work, 8);
        wr(SH(work_sz), &g_work_sz, 8);
        wr(SH(magic), &m, 4);
    }
    return true;
}
// watching the game: through the process, so a game that just closed gives an error and not old page tables
static bool prd(uint32_t rva, void *b, size_t n) {
    return !kernel_proc_copyout(g_pid, (intptr_t)(g_base + rva), b, n);
}
static bool pwr(uint64_t va, const void *b, size_t n) {
    for (size_t o = 0; o < n; o += 0x1000)
        if (kernel_proc_copyin(g_pid, (const uint8_t *)b + o, (intptr_t)(va + o), std::min<size_t>(0x1000, n - o)))
            return false;
    return true;
}
static uint32_t u32_of(uint32_t rva) {
    uint32_t v = 0;
    prd(rva, &v, 4);
    return v;
}
static uint32_t g_logr;
static void pump_log() {
    static std::string ln;
    uint32_t w = u32_of(SH(log_w));
    if (w - g_logr > LOG_SZ) g_logr = w - LOG_SZ;
    while (g_logr != w) {
        char b[512];
        uint32_t o = g_logr % LOG_SZ, n = std::min<uint32_t>({w - g_logr, LOG_SZ - o, sizeof b});
        if (!prd(SH(log) + o, b, n)) return;
        g_logr += n;
        for (uint32_t i = 0; i < n; i++)
            if (b[i] == '\n') {
                if (!ln.empty()) logf("%s", ln.c_str());
                ln.clear();
            } else if (ln.size() < 1000)
                ln += b[i];
    }
}
static void
core_report() { // the core's own counters: is it called, does it see a running script, does the game clock move
    static vm_shared c;
    const uint32_t a = u32_of(GAME_MS);
    if (!prd(VM_RVA + (VM_SHARED - VM_RVA), &c, offsetof(vm_shared, log))) return;
    usleep(200000);
    const uint32_t v2 = u32_of(SH(visits)), m2 = u32_of(GAME_MS);
    logf("core: on %u, calls %u (+%u in 0.2 s), ticks %u, busy %u, errors %u, stack free %u KB, game clock %u (+%u), "
         "letters %u/%u",
         c.on, c.visits, v2 - c.visits, c.ticks, c.busy_skips, c.faults, c.stack_room >> 10, a, m2 - a, c.ack, c.seq);
    int n = 0;
    for (auto &x : c.seen)
        if (x.thread) {
            if (n++ < 3) {
                uint32_t st = 0;
                kernel_proc_copyout(g_pid, (intptr_t)(x.thread + 0x10), &st, 4);
                logf("  script %u: %u calls, state %u%s", x.id, x.visits, st,
                     x.thread == c.pin && x.id == c.pin_id ? ", carries us" : "");
            }
        }
    logf("  %d scripts seen", n);
}
// ---- hooks for native plugins: a plugin asks through the core, the work is done here because only we can read the
// game's code
#include "hooks.hpp"
#include "plugs.hpp"
#include "asi.hpp"
#include "../win/asset_files.h"
#include "big.hpp"
static uint64_t g_plug_at; // the memory of the plugins, 0 = none
static uint32_t g_tex_step;
static std::function<void()> g_meanwhile; // the sound goes on while a letter waits
static bool mail1(uint32_t op, const char *nm, const std::string &name, const uint8_t *d, uint32_t len, uint32_t off,
                  uint32_t total, int *result, int64_t wait_ms,
                  uint64_t big = 0) { // big: the box for more than VM_MAILSZ
    const uint32_t q = u32_of(SH(seq)) + 1, h[4] = {op, len, off, total};
    static_assert(offsetof(vm_shared, total) - offsetof(vm_shared, op) == 12, "order of the letter");
    if ((len && !pwr(len > VM_MAILSZ ? big : g_work + WK_MAIL, d, len)) || !pwr(g_base + SH(op), h, 16) ||
        !pwr(g_base + SH(name), nm, 96) || !pwr(g_base + SH(seq), &q, 4))
        return false;
    int64_t say = now_ms() + 8000, look = now_ms() + 1000; // wait_ms 0: as long as the game runs (it may be paused)
    for (int64_t t = now_ms(); !wait_ms || now_ms() - t < wait_ms;) {
        if (now_ms() > say) {
            say = now_ms() + 30000;
            pump_log();
            logf("waiting for the game to take %s", name.c_str());
            core_report();
        }
        hook_service();
        if (g_meanwhile) g_meanwhile();
        if (u32_of(SH(ack)) == q) {
            *result = (int)u32_of(SH(result));
            pump_log();
            return true;
        }
        if (op == OP_TEX) {
            const uint32_t s = u32_of(SH(tex_step));
            if (s) g_tex_step = s;
            pump_log();
        }
        usleep(op == OP_TEX ? 500 : 4000);
        if (now_ms() > look) {
            look = now_ms() + 1000;
            if (!alive(g_pid)) return false;
        }
    }
    return false;
}
static bool mail(uint32_t op, const std::string &name, const std::string &data, int *result, int64_t wait_ms) {
    char nm[96] = {};
    strncpy(nm, name.c_str(), 95);
    if (data.empty()) return mail1(op, nm, name, nullptr, 0, 0, 0, result, wait_ms);
    uint64_t big = 0;
    uint32_t cap = VM_MAILSZ;
    if (op == OP_FILE && data.size() > VM_MAILSZ && prd(SH(box), &big, 8) && big) {
        cap = std::max(u32_of(SH(box_cap)), VM_MAILSZ);
        if (cap == VM_MAILSZ) big = 0;
    }
    for (size_t o = 0; o < data.size(); o += cap)
        if (!mail1(op, nm, name, (const uint8_t *)data.data() + o, (uint32_t)std::min<size_t>(cap, data.size() - o),
                   (uint32_t)o, (uint32_t)data.size(), result, wait_ms, big) ||
            *result)
            return *result != 0;
    return true;
}
static bool start_elf(const uint8_t *d, size_t n) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return false;
    limit(s, 5);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(9021);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool ok = !connect(s, (sockaddr *)&a, sizeof a);
    while (ok && n) {
        ssize_t k = send(s, d, n, SF);
        if (k <= 0)
            ok = false;
        else
            d += k, n -= k;
    }
    if (ok) shutdown(s, SHUT_WR);
    close(s);
    return ok;
}
#include "phone.hpp"
// ---- saved settings: one file per script, new file first, then it takes the place of the old one
static std::string save_path(const std::string &script) {
    std::string n;
    for (char c : script) n += c == '/' ? '~' : c;
    return g_dir + "/saves/" + n + ".json";
}
static uint32_t g_out;
// ---- copies of the player's saves (copies.hpp): everything on a thread of its own, one order after the other. The
// real disk:
#include <sys/mount.h>
#include <sys/time.h>
#include "copies.hpp"
static uint32_t allowed();
struct RealDisk : copies::Disk {
    copies::Info info(const std::string &p) override {
        struct stat s;
        copies::Info i;
        if (lstat(p.c_str(), &s)) return i;
        i.kind = S_ISREG(s.st_mode) ? 1 : S_ISDIR(s.st_mode) ? 2 : 3;
        i.size = (uint64_t)s.st_size;
        i.at = (int64_t)s.st_mtime;
        i.mode = s.st_mode & 07777;
        i.uid = s.st_uid;
        i.gid = s.st_gid;
        return i;
    }
    bool list(const std::string &d, std::vector<std::string> &o) override {
        o.clear();
        if (info(d).kind != 2 || access(d.c_str(), R_OK | X_OK)) return false;
        DIR *h = opendir(d.c_str());
        if (!h) return false;
        errno = 0;
        while (dirent *e = readdir(h)) {
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) o.push_back(e->d_name);
            errno = 0;
        }
        const bool ok = !errno;
        closedir(h);
        return ok;
    } // all names, also hidden ones: what is not known must be seen
    int64_t read(const std::string &p, uint64_t at_, void *b, size_t n) override {
        if (p != name) {
            shut();
            fd = open(p.c_str(), O_RDONLY | O_NOFOLLOW);
            if (fd < 0) return -1;
            name = p;
        }
        size_t k = 0;
        while (k < n) {
            const ssize_t r = pread(fd, (char *)b + k, n - k, (off_t)(at_ + k));
            if (r < 0) {
                shut();
                return -1;
            }
            if (!r) {
                if (!k) shut();
                break;
            }
            k += (size_t)r;
        }
        return (int64_t)k;
    }
    bool write(const std::string &p, uint64_t at_, const void *b, size_t n) override {
        if (p == name) shut();
        const int f = open(p.c_str(), at_ ? O_WRONLY | O_NOFOLLOW : O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0600);
        if (f < 0) return false;
        size_t k = 0;
        while (k < n) {
            const ssize_t r = pwrite(f, (const char *)b + k, n - k, (off_t)(at_ + k));
            if (r <= 0) break;
            k += (size_t)r;
        }
        return !close(f) && k == n;
    }
    bool sync(const std::string &p) override {
        const int f = open(p.c_str(), O_RDONLY | O_NOFOLLOW);
        if (f < 0) return false;
        const bool ok = !fsync(f) || info(p).kind == 2;
        close(f);
        return ok;
    } // not every disk can do that with a folder
    bool move(const std::string &a, const std::string &b) override {
        shut();
        return !rename(a.c_str(), b.c_str());
    }
    bool gone(const std::string &p) override {
        shut();
        return !(info(p).kind == 2 ? rmdir(p.c_str()) : unlink(p.c_str()));
    }
    bool folder(const std::string &p) override {
        mkdir(p.c_str(), 0777);
        return info(p).kind == 2;
    }
    uint64_t room(const std::string &d) override {
        struct statfs s;
        return statfs(d.c_str(), &s) || s.f_bavail < 0 ? 0 : (uint64_t)s.f_bavail * s.f_bsize;
    }
    bool same_as(const std::string &p, const copies::Info &i) override {
        if (chown(p.c_str(), i.uid, i.gid) || chmod(p.c_str(), (mode_t)i.mode)) return false;
        const timeval t[2] = {{(time_t)i.at, 0}, {(time_t)i.at, 0}};
        return !utimes(p.c_str(), t);
    }

  private:
    std::string name;
    int fd = -1;
    void shut() {
        if (fd >= 0) close(fd);
        fd = -1;
        name.clear();
    }
};
static struct {
    std::mutex mu;
    std::vector<std::string> todo;
    std::string doc, sent;
    std::atomic<bool> asked{false};
    bool fresh = false;
    std::atomic<bool> on{false}, saving{false};
    std::atomic<int64_t> closed_at{0};
} g_cp; // sent: what the game has; fresh: a new game, the first word of a mod makes the copy of this start
static bool game_saves() {
    for (uint32_t a : {0xC042F68u, 0xC042F88u, 0xC05C158u})
        if (at(a) && u32_of(at(a)) == 1) return true;
    uint64_t j = 0;
    uint32_t v = 0;
    return at(0xC042F20u) && rd(at(0xC042F20u), &j, 8) && j > 0xFFFF &&
           !kernel_proc_copyout(g_pid, (intptr_t)(j + 8), &v, 4) && v == 1;
}
static void *copies_thread(void *) {
    static RealDisk disk;
    static copies::Keeper k(disk, g_dir + "/saves/copies", title());
    std::string n = "0";
    int64_t next = 0;
    k.folders = [] {
        std::vector<std::string> v;
        for (auto &u : ls("/user/home")) {
            const std::string d = "/user/home/" + u + "/savedata_prospero/" + title();
            if (is_dir(d)) v.push_back(d);
        }
        return v;
    };
    k.runs = [] { return find_game() > 0; };
    k.saving = [] { return g_cp.on && g_cp.saving; }; // looked at by the main loop: only one thread may read the game
    k.now = [] { return (int64_t)time(0); };
    k.nap = [](int ms) { usleep(ms * 1000); };
    k.say = [](const std::string &s) { logf("saves: %s", s.c_str()); };
    k.stamp = [](int64_t t) {
        char b[32];
        const time_t w = (time_t)t;
        tm m;
        localtime_r(&w, &m);
        strftime(b, sizeof b, "%Y%m%d-%H%M%S", &m);
        return std::string(b);
    };
    k.begin();
    auto show = [&] {
        std::string d = n + "\n" + k.doc();
        std::lock_guard<std::mutex> l(g_cp.mu);
        g_cp.doc.swap(d);
    };
    for (;; usleep(200000)) {
        std::string t;
        bool first = false, asked;
        {
            std::lock_guard<std::mutex> l(g_cp.mu);
            asked = g_cp.asked;
            if (!g_cp.todo.empty()) {
                t = g_cp.todo.front();
                g_cp.todo.erase(g_cp.todo.begin());
                first = g_cp.fresh;
                g_cp.fresh = false;
            }
        }
        if (!t.empty()) {
            const size_t a = t.find('\n');
            const std::string c = a == std::string::npos ? "" : t.substr(a + 1);
            std::string id, why;
            if (!(allowed() & 1024)) {
                n = t.substr(0, a);
                std::lock_guard<std::mutex> l(g_cp.mu);
                g_cp.doc = n + "\n-1\n\n\nswitched off in off.txt\n";
                continue;
            }
            {
                std::lock_guard<std::mutex> l(k.mu);
                k.busy = true;
            }
            show();
            auto copy = [&](bool only_new) {
                const std::string dir = k.folder(why);
                if (dir.empty() || !k.make(false, dir, id, why, only_new))
                    k.tell("no copy: " + why);
                else
                    k.tell("the copy " + id + (only_new ? " holds the saves as they are" : " is made"));
            };
            if (first) copy(true);
            if (c == "backup")
                copy(false);
            else if (c == "cancel")
                k.cancel();
            else if (!c.compare(0, 8, "restore ")) {
                if (k.restore(c.substr(8))) notify("💾 Old saves are waiting: they go in when you close GTA VI");
            }
            {
                std::lock_guard<std::mutex> l(k.mu);
                k.busy = false;
            }
            n = t.substr(0, a);
            show();
            next = now_ms() + 2000;
            continue;
        }
        if (now_ms() < next) continue;
        next = now_ms() + 2000;
        if (asked && g_cp.on) show();
        const int64_t since = g_cp.closed_at;
        if (g_cp.on || !since || now_ms() - since < 10000 || access((k.root + "/queue.txt").c_str(), F_OK) ||
            !(allowed() & 1024))
            continue;
        next = now_ms() + 10000;
        if (k.closed())
            notify("💾 %s", k.queue().there ? "Old saves are not in yet, VISL tries again"
                            : k.last.find("was put in") != std::string::npos
                                ? "Old saves are in"
                                : "Old saves were not put in, see the log");
    }
}
static void copies_order(const std::string &t) {
    std::lock_guard<std::mutex> l(g_cp.mu);
    g_cp.asked = true;
    if (g_cp.todo.size() < 8) g_cp.todo.push_back(t);
}
static void copies_step(bool fresh) {
    std::string d;
    if (!fresh && g_cp.asked) g_cp.saving = game_saves();
    {
        std::lock_guard<std::mutex> l(g_cp.mu);
        if (fresh) {
            g_cp.todo.clear();
            g_cp.doc.clear();
            g_cp.sent.clear();
            g_cp.asked = false;
            g_cp.fresh = true;
            return;
        }
        if (g_cp.doc.empty() || g_cp.doc == g_cp.sent) return;
        d = g_cp.sent = g_cp.doc;
    }
    int r = -1;
    mail(OP_PUT, "@copies", d, &r, 0);
}
static void plugs_again();
static void take_save() {
    const uint32_t q = u32_of(SH(out_seq));
    if (q == g_out) return;
    uint32_t n = u32_of(SH(out_len));
    char nm[96];
    if (n > VM_OUTSZ || !prd(SH(out_name), nm, 96)) return;
    nm[95] = 0;
    std::string t(n, 0);
    for (uint32_t o = 0; o < n; o += 0x1000)
        if (kernel_proc_copyout(g_pid, (intptr_t)(g_work + WK_OUT + o), &t[o], std::min<uint32_t>(0x1000, n - o)))
            return;
    if (!strcmp(nm, "@phone")) {
        phone_doc(t);
        g_out = q;
        pwr(g_base + SH(out_ack), &q, 4);
        return;
    }
    if (!strcmp(nm, "@copies")) {
        copies_order(t);
        g_out = q;
        pwr(g_base + SH(out_ack), &q, 4);
        return;
    }
    if (!strcmp(nm, "@reload")) {
        g_out = q;
        pwr(g_base + SH(out_ack), &q, 4);
        plugs_again();
        return;
    }
    if (!strncmp(nm, "@story", 6)) {
        g_out = q;
        pwr(g_base + SH(out_ack), &q, 4);
        int r = -1;
        if (nm[6] == '?')
            mail(OP_PUT, "@story", saves::find(t), &r, 0);
        else if (nm[6] == '/')
            saves::keep(nm + 7, t);
        return;
    } // data of mods in story saves
    if (!strncmp(nm, "@settings/", 10)) {
        {
            std::lock_guard<std::mutex> l(g_mu);
            sets::told(nm + 10, t);
        }
        g_out = q;
        pwr(g_base + SH(out_ack), &q, 4);
        return;
    } // what a mod lets the player set
    const std::string p = save_path(nm), w = p + ".new";
    FILE *f = strstr(nm, "..") ? nullptr : fopen(w.c_str(), "wb");
    bool ok = f && fwrite(t.data(), 1, n, f) == n;
    if (f) {
        ok = !fflush(f) && !fsync(fileno(f)) && ok;
        ok = !fclose(f) && ok;
    }
    ok = ok && !rename(w.c_str(), p.c_str());
    if (!ok) logf("%s: its settings could not be saved", nm);
    g_out = q;
    pwr(g_base + SH(out_ack), &q, 4);
}
static std::map<std::string, std::string> g_had; // what this start of the game already got
static void send_choices() { // what was chosen on the page goes to its script; only the last 16 are kept there
    std::map<std::string, std::string> go;
    {
        std::lock_guard<std::mutex> l(g_mu);
        for (auto i = g_chosen.begin(); i != g_chosen.end();) {
            if (!g_live.count(i->first)) {
                ++i;
                continue;
            }
            std::string some;
            int n = 0;
            while (!i->second.empty() && n++ < 16) {
                const size_t e = i->second.find('\n');
                some += i->second.substr(0, e + 1);
                i->second.erase(0, e + 1);
            }
            if (!some.empty()) go[i->first] = some;
            sets::store(sets::path(i->first, ".wait"), i->second);
            if (i->second.empty())
                i = g_chosen.erase(i);
            else
                ++i;
        }
    }
    static uint32_t seq = (uint32_t)time(nullptr);
    for (auto &c : go) {
        std::string &t = g_had[c.first];
        for (size_t a = 0; a < c.second.size();) {
            const size_t e = c.second.find('\n', a);
            t += std::to_string(++seq) + "\t" + c.second.substr(a, e + 1 - a);
            a = e + 1;
        }
        while (std::count(t.begin(), t.end(), '\n') > 16) t.erase(0, t.find('\n') + 1);
        int r = -1;
        if (!mail(OP_PUT, "@set/" + c.first, t, &r, 0) || r)
            logf("%s: the game did not take the setting", c.first.c_str());
    }
}
// ---- native plugins (.visl): memory behind VISL's own, taken before the core starts, only when a mod has one
static std::vector<plugs::Plug> g_plugs;
// ---- original .asi files: VISL's Windows part (win/win.cpp) goes in front of them, only when a mod has one
static plugs::Plug g_win;
static asi::Win g_winf;
static bool is_asi(const plugs::Plug &p) {
    return ends(p.name, ".asi") || ends(p.name, ".dll");
}
static uint32_t allowed();
// files a Windows mod may open: settings and texts of its own folder, and over them what it saved before
// (/data/visl/saves/files/<mod>)
static std::string own_dir(const plugs::Plug &p) {
    const size_t c = p.name.find('/');
    return c == std::string::npos ? p.name.substr(0, p.name.size() - 4) : p.name.substr(0, c);
}
static void own_walk(const std::string &dir, const std::string &name, bool all, std::map<std::string, std::string> &o,
                     int depth = 0,
                     std::map<uint64_t, uint32_t> *lib = nullptr, bool stream = false) { // lib: names of what stays on the disk (a big mod)
    static const char *const K[] = {".tsv", ".ini",  ".cfg", ".conf", ".txt", ".json", ".toml",
                                    ".xml", ".yaml", ".yml", ".csv",  ".dat", ".lang"};
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (is_dir(p)) {
            if (lib) (*lib)[asi_hash((name + f).c_str())] = ~0u;
            if (depth < 3) own_walk(p, name + f + "/", all, o, depth + 1, lib, stream);
            continue;
        }
        bool yes = all;
        std::string l = f;
        for (auto &c : l) c = (char)tolower((unsigned char)c);
        for (const char *k : K) yes |= ends(l, k);
        std::string t;
        if (yes && o.size() < 128 && !(stream && ranged_asset((name + f).c_str())) &&
            read_file(p, t, ASI_FILE_MAX) && t.size() <= ASI_FILE_MAX)
            o[name + f] = t;
        if (lib) {
            struct stat s;
            if (!stat(p.c_str(), &s) && s.st_size < 0x7fffffff)
                (*lib)[asi_hash((name + f).c_str())] = (uint32_t)s.st_size;
        }
    }
}
static void
own_heads(plugs::Plug &p, const std::string &dir, const std::string &name, int &out,
          const std::map<std::string, bool> &resident, int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string q = dir + "/" + f;
        if (is_dir(q)) {
            if (depth < 4) own_heads(p, q, name + f + "/", out, resident, depth + 1);
            continue;
        }
        const std::string l = asi::lower(f);
        const bool media = ends(l, ".png") || ends(l, ".bmp") || ends(l, ".wav") || ends(l, ".jpg") || ends(l, ".gif");
        if ((!media || !p.game.empty()) && !ranged_asset((name + f).c_str())) continue;
        if (resident.count(asi::lower(name + f))) continue;
        struct stat s;
        char b[64];
        if (stat(q.c_str(), &s) || s.st_size <= 0 || s.st_size > 0x7fffffff) continue;
        FILE *o = fopen(q.c_str(), "rb");
        if (!o) continue;
        const size_t n = fread(b, 1, sizeof b, o);
        fclose(o);
        out += !asi::own_head(p, name + f, std::string(b, n), (uint32_t)s.st_size);
    }
}
static void own_files(plugs::Plug &p) {
    const bool folder = p.name.find('/') != std::string::npos;
    const bool stream = folder && (!p.game.empty() || asi::says_vh(p.file) || asi::says_sh(p.file));
    std::map<std::string, std::string> saved, defaults;
    std::map<std::string, bool> resident;
    own_walk(g_dir + "/saves/files/" + own_dir(p), "", true, saved);
    const std::string dir = g_dir + "/mods/" + own_dir(p);
    if (folder) own_walk(dir, "", false, defaults, 0, p.game.empty() ? nullptr : &p.lib, stream);
    int out = 0;
    // Save overrides win even on a case-insensitive Windows lookup. Add these
    // before media headers because own_add has a smaller limit than own_head.
    for (const auto *files : {&saved, &defaults})
        for (const auto &f : *files)
            if (resident.emplace(asi::lower(f.first), true).second)
                out += !asi::own_add(p, f.first, f.second);
    if (stream) own_heads(p, dir, "", out, resident);
    if (out) logf("%s: %d of its files are too big or too many, it does not see them", p.name.c_str(), out);
}
static void own_save() { // what Windows mods wrote since
    for (auto &p : g_plugs)
        if (p.err.empty() && p.desc && is_asi(p)) {
            std::vector<asi::Kept> v;
            if (!asi::changed(
                    p,
                    [](uint64_t a, void *b, size_t n) {
                        return a > 0xFFFF && !kernel_proc_copyout(g_pid, (intptr_t)a, b, n);
                    },
                    v))
                continue;
            const std::string root = g_dir + "/saves/files";
            mkdir((g_dir + "/saves").c_str(), 0777);
            mkdir(root.c_str(), 0777);
            const std::string dir = root + "/" + own_dir(p);
            mkdir(dir.c_str(), 0777);
            for (auto &k : v) {
                const std::string f = dir + "/" + k.name, w = f + ".new";
                for (size_t a = dir.size() + 1; (a = f.find('/', a)) != std::string::npos; a++)
                    mkdir(f.substr(0, a).c_str(), 0777);
                if (k.dir) {
                    if (!k.gone) mkdir(f.c_str(), 0777);
                    continue;
                }
                if (k.gone) {
                    unlink(f.c_str());
                    continue;
                }
                std::string old;
                if (read_file(f, old, ASI_FILE_MAX) && old == k.data) continue;
                FILE *o = fopen(w.c_str(), "wb");
                bool ok = o && fwrite(k.data.data(), 1, k.data.size(), o) == k.data.size();
                if (o) {
                    ok = !fflush(o) && !fsync(fileno(o)) && ok;
                    ok = !fclose(o) && ok;
                }
                if (!ok || rename(w.c_str(), f.c_str()))
                    logf("%s: %s could not be saved", p.name.c_str(), k.name.c_str());
            }
        }
}
static void plugs_scan(const std::vector<Mod> &mods) {
    g_plugs.clear();
    for (auto &m : mods)
        if (m.on)
            for (auto &f : m.plugs) {
                plugs::Plug p;
                p.name = f.name;
                p.path = f.path;
                if (is_asi(p) && allowed() & 16384)
                    read_file(g_dir + "/fixes/" + own_dir(p) + ".game", p.game, 1 << 20);
                if (!read_file(f.path, p.file, p.game.empty() ? 32 << 20 : 64 << 20))
                    p.err = "cannot read the file";
                else if (is_asi(p))
                    own_files(p);
                if (!p.err.empty()) {
                } else
                    is_asi(p) ? asi::open(p) : plugs::open(p);
                if (!p.game.empty()) std::string().swap(p.img);
                if (!p.err.empty()) logf("%s: %s", p.name.c_str(), p.err.c_str());
                g_plugs.push_back(std::move(p));
            }
}
// ---- a big mod (one with a .game file): its memory comes from the game's own allocator and is seen a second time in a
// range of addresses of its own (payload/bigmap.c)
static bool pte_of(uint64_t va, uint64_t &at, uint64_t &e, int &sh) {
    uint64_t t = g_cr3 & 0x000ffffffffff000ull;
    for (sh = 39; sh >= 12; sh -= 9) {
        at = g_dmap + t + ((va >> sh) & 0x1ff) * 8;
        e = (uint64_t)kernel_getlong((intptr_t)at);
        if (!(e & 1) || (e & 0x000ffffffffff000ull) >= 1ull << 40) return false;
        if (sh == 12 || (sh < 39 && (e & 0x80))) return true;
        t = e & 0x000ffffffffff000ull;
    }
    return false;
}
static bool
big_run_rights(uint64_t at,
               uint64_t n) { // may code run there? The kernel's note is set first; a page that was there before has its
                             // own mark (the top bit of its entry), taken off in our own new range only
    const int mp = run_rights(at, n, 4);
    int changed = 0, pages = 0;
    uint64_t first = 0;
    for (uint64_t a = at; a < at + n;) {
        uint64_t p, e;
        int sh;
        if (!pte_of(a, p, e, sh)) {
            if (!touch(a, 0x1000) || !pte_of(a, p, e, sh)) {
                logf("big mod: page %llx is not there", (unsigned long long)a);
                return false;
            }
        }
        if (!first) first = e;
        pages++;
        const uint64_t z = 1ull << sh;
        if (e >> 63) {
            if ((a & ~(z - 1)) < at || (a & ~(z - 1)) + z > at + n) {
                logf("big mod: page %llx is part of something larger", (unsigned long long)a);
                return false;
            }
            const uint64_t v = e & ~(1ull << 63);
            uint64_t c = 0;
            if (kernel_copyin(&v, (intptr_t)p, 8) || !pte_of(a, p, c, sh) || c >> 63) {
                logf("big mod: page %llx cannot be made to run code", (unsigned long long)a);
                return false;
            }
            changed++;
        }
        a = (a & ~(z - 1)) + z;
    }
    static bool said;
    if (!said || mp)
        logf("big mod: %llx, %llu KB: rights %d, first page %llx, %d of %d pages changed", (unsigned long long)at,
             (unsigned long long)n >> 10, mp, (unsigned long long)first, changed, pages);
    said = true;
    return true;
}
// memory far from the code: "" and where it is, or why not
static std::string far_memory(const big::Plan &o, uint64_t want, uint64_t &at) {
    static const char *const K[] = {"libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx", 0};
    static big_msg m, r;
    memset(&m, 0, sizeof m);
    m.alloc = g_grow[0];
    m.self = g_grow[1];
    m.query = sym(K, "sceKernelVirtualQuery");
    m.reserve = sym(K, "sceKernelReserveVirtualRange");
    m.map = sym(K, "sceKernelMapDirectMemory");
    if (!m.alloc || !m.self || !m.query || !m.reserve || !m.map)
        return "the system functions for its memory were not found";
    m.want = want;
    m.span = o.span;
    m.n_run = (uint32_t)o.run.size();
    for (size_t i = 0; i < o.run.size(); i++) m.run[i] = o.run[i];
    const uint32_t fn = VM_RVA + 0x10000, msg = VM_RVA + 0x20000; // VISL's own memory, its core is not in it yet
    if (!wr(fn, bigmap_bin, bigmap_end - bigmap_bin) || !wr(msg, &m, sizeof m))
        return "its memory could not be asked for";
    call k = {g_base + fn, {g_base + msg}};
    if (!game_call(k) || !rd(msg, &r, sizeof r)) return "its memory could not be asked for";
    logf("big mod: step %u, answer %llx, %u blocks from the game, %u parts at %llx", r.step, (unsigned long long)r.err,
         r.n_got, r.n_part, (unsigned long long)r.at);
    for (uint32_t i = 0; i < r.n_got && i < 16; i++)
        logf("  block %llx, %llu KB", (unsigned long long)r.got[i].at, (unsigned long long)r.got[i].n >> 10);
    logf("  last piece: %llx..%llx offset %llx rights %x kind %x flags %x", (unsigned long long)r.info.start,
         (unsigned long long)r.info.end, (unsigned long long)r.info.offset, r.info.prot, r.info.type,
         r.info.flags & 0xff);
    if (k.res || r.step) {
        if (r.step < 5)
            for (uint32_t i = 0; i < r.n_got && i < 16; i++)
                if (g_more_n < MORE_N && r.got[i].at) {
                    g_more[g_more_n] = r.got[i].at;
                    g_more_sz[g_more_n++] = (uint32_t)r.got[i].n;
                } // nothing is lost: the scripts can use it
        return r.step == 1 ? "the game has not enough free memory for it"
                           : "the game's memory cannot be used for it (step " + std::to_string(r.step) + ")";
    }
    for (uint32_t i = 0; i < r.n_part; i++)
        if (!big_run_rights(r.part[i].at, r.part[i].n)) return "its memory cannot run code";
    at = r.at;
    return "";
}
// ordinary mods that do not fit in the small memory near the game's code
static void wide_memory(const std::vector<plugs::Plug *> &v) {
    uint64_t need = 0;
    for (auto *p : v) need += (p->size + 0x3fffull) & ~0x3fffull;
    if (!need) return;
    std::string why;
    if (!(allowed() & 16384))
        why = "too big, or too many mods";
    else if (need > WIDE_MOST)
        why = "too big: such mods may take " + std::to_string(WIDE_MOST >> 20) + " MB together";
    else if (g_wide_at && need > g_wide_sz)
        why = "too big for the memory this game already gave: restart the game";
    else if (!g_wide_at) {
        big::Plan o;
        o.span = (need + 0x1fffff) & ~0x1fffffull;
        o.run.push_back({0, need});
        uint64_t at = 0;
        why = far_memory(o, 0x6800000000ull, at);
        if (why.empty()) {
            g_wide_at = at;
            g_wide_sz = need;
            const uint32_t mg = WIDE_MAGIC;
            wr(SH(wide_at), &g_wide_at, 8);
            wr(SH(wide_sz), &g_wide_sz, 8);
            wr(SH(wide_magic), &mg, 4);
        }
    }
    uint64_t at = g_wide_at;
    for (auto *p : v) {
        if (!why.empty()) {
            p->err = why;
            logf("%s: %s", p->name.c_str(), why.c_str());
            continue;
        }
        p->at = at;
        at += (p->size + 0x3fffull) & ~0x3fffull;
        logf("%s: %u KB in the big memory, at %llx", p->name.c_str(), p->size >> 10, (unsigned long long)p->at);
    }
}
static void big_memory() {
    plugs::Plug *b = nullptr;
    for (auto &p : g_plugs)
        if (p.err.empty() && !p.game.empty()) {
            if (b) {
                p.err = "one big mod at a time";
                logf("%s: %s", p.name.c_str(), p.err.c_str());
            } else
                b = &p;
        }
    if (!b) return;
    auto no = [&](const std::string &w) {
        b->err = w;
        logf("%s stays off: %s", b->name.c_str(), w.c_str());
    };
    big::Plan o;
    std::string e;
    if (!big::plan(*b, o, e)) return no(e);
    auto place = [&] {
        b->game_at = g_big_at;
        b->at = g_big_at + o.image;
    };
    logf("%s: %llu KB in %zu pieces, %llu KB of its pictures stay on the disk", b->name.c_str(),
         (unsigned long long)o.bytes >> 10, o.run.size(),
         (unsigned long long)(b->size - std::min<uint64_t>(b->size, o.bytes)) >> 10);
    if (g_big_at) {
        if (g_big_key != o.key) return no("another version of it ran in this game: restart the game");
        place();
        logf("its memory from before: %llx", (unsigned long long)g_big_at);
        return;
    }
    uint64_t at = 0;
    if (const std::string w = far_memory(o, 0x6000000000ull, at); !w.empty()) return no(w);
    g_big_at = at;
    g_big_key = o.key;
    const uint32_t mg = BIG_MAGIC;
    wr(SH(big_at), &g_big_at, 8);
    wr(SH(big_key), &g_big_key, 8);
    wr(SH(big_magic), &mg, 4);
    place();
}
static bool big_go(
    plugs::Plug &p) { // the pieces of the PC game and the image, without what stays on the disk; read back and compared
    char c[0x4000];
    std::string g(0x4000, 0);
    for (auto i = p.pages.begin(); i != p.pages.end();) {
        const uint32_t a = i->first & ~0x3fffu;
        g.assign(0x4000, (char)0xcc);
        for (; i != p.pages.end() && (i->first & ~0x3fffu) == a; ++i) g.replace(i->first & 0x3fff, 0x1000, i->second);
        const uint64_t at = p.game_at + a - g_base;
        if (!wr(at, g.data(), g.size()) || !rd(at, c, sizeof c) || memcmp(c, g.data(), sizeof c)) return false;
    }
    p.img.resize((p.img.size() + 0x3fff) & ~(size_t)0x3fff, 0);
    size_t h = 0;
    for (uint64_t a = 0; a < p.img.size(); a += 0x4000) {
        while (h < p.holes.size() && p.holes[h].second <= a) h++;
        if (h < p.holes.size() && a >= p.holes[h].first) continue;
        const size_t n = std::min<size_t>(0x4000, p.img.size() - a);
        const uint64_t at = p.at + a - g_base;
        if (!wr(at, &p.img[a], n) || !rd(at, c, n) || memcmp(c, &p.img[a], n)) return false;
    }
    return true;
}
static void plug_memory() {
    g_plug_at = 0;
    uint32_t end = PLUG_RVA + PLUG_HEAD;
    int n = 0;
    if (!hooks_clear()) {
        logf("a hook from before cannot be taken out: plugins stay off until the game is restarted");
        for (auto &p : g_plugs)
            if (p.err.empty()) p.err = "restart the game";
        return;
    }
    g_win = {};
    g_winf = {};
    for (auto &p : g_plugs)
        if (p.err.empty() && is_asi(p)) {
            g_win.name = "VISL's Windows part";
            bool vh = false;
            for (auto &q : g_plugs) vh |= q.err.empty() && q.vh;
            vh ? g_win.file.assign((const char *)winvh_bin, winvh_end - winvh_bin)
               : g_win.file.assign((const char *)win_bin, win_end - win_bin);
            if (plugs::open(g_win)) {
                g_win.at = g_base + end;
                end += (g_win.size + 0x3fffu) & ~0x3fffu;
            } else {
                logf("Windows part: %s", g_win.err.c_str());
                for (auto &q : g_plugs)
                    if (is_asi(q)) q.err = "no Windows part";
            }
            break;
        }
    std::vector<plugs::Plug *> wide;
    big_memory();
    for (auto &p : g_plugs)
        if (p.err.empty() && p.game.empty()) {
            const uint32_t sz = (p.size + 0x3fffu) & ~0x3fffu;
            if (n >= (int)PLUG_N) {
                p.err = "too many native mods, " + std::to_string(PLUG_N) + " at most";
                logf("%s: %s", p.name.c_str(), p.err.c_str());
                continue;
            }
            n++;
            if (end + sz > PLUG_RVA + PLUG_MAX) {
                wide.push_back(&p);
                continue;
            }
            p.at = g_base + end;
            end += sz;
        }
    wide_memory(wide);
    n = 0;
    for (auto &p : g_plugs) n += p.err.empty() && p.game.empty();
    for (auto &p : g_plugs) n += p.err.empty() && !p.game.empty();
    if (!n) return;
    uint32_t have = PLUG_RVA;
    uint8_t b;
    while (have < end && rd(have, &b, 1)) have += 0x4000;
    auto off = [&](const char *why) {
        logf("plugins: %s", why);
        for (auto &p : g_plugs)
            if (p.err.empty()) p.err = why;
    };
    if (have < end) {
        static const char *const K[] = {"libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx", 0};
        const uint64_t mm = sym(K, "mmap"), at = g_base + have, sz = end - have;
        call m = {mm, {at, sz, 3, 0x5012, ~0ull, 0}};
        if (!mm || !game_call(m) || m.res != at) return off("the game has no memory for them");
        int e = 0, tries = 0;
        bool ok = false;
        for (; tries < 20 && !ok; tries++) {
            if (tries) usleep(50000);
            e = kernel_mprotect(g_pid, (intptr_t)at, sz, 7);
            ok = !e && touch(at, sz);
        }
        if (!ok || tries > 1)
            logf("plugins: memory at %llx, %llu KB: %s after %d tries (answer %d, errno %d)", (unsigned long long)at,
                 (unsigned long long)sz >> 10, ok ? "usable" : "not usable", tries, e, errno);
        if (!ok) return off("their memory cannot be used");
    }
    static const uint8_t z[0x4000] = {};
    if (!wr(PLUG_RVA, z, sizeof z)) return off("their memory cannot be written");
    g_plug_at = g_base + PLUG_RVA;
    logf("plugins: %d, %u KB", n, (end - PLUG_RVA) >> 10);
}
static uint64_t plug_find(const std::string &n) {
    vm_export e;
    for (uint32_t a = VM_EXPORTS; prd(a, &e, sizeof e) && e.name[0]; a += sizeof e)
        if (n == std::string(e.name, strnlen(e.name, sizeof e.name))) return (uint64_t)e.at;
    static const char *const M[] = {
        "libSceLibcInternal.sprx", "libc.prx",       "libkernel.sprx",      "libkernel_web.sprx",
        "libkernel_sys.sprx",      "libScePad.sprx", "libSceAudioOut.sprx", 0};
    return sym(M, n.c_str());
}
static bool win_go(plugs::Plug &p) { // the Windows part into the game, once; then this .asi connected to it
    if (g_winf.f.empty()) {
        if (!plugs::link(g_win, plug_find) || !asi::win(g_win, g_win.extra, g_winf)) {
            p.err = "VISL's Windows part could not be connected: " + g_win.err;
            g_winf = {};
            return false;
        }
        const uint32_t at = (uint32_t)(g_win.at - g_base);
        std::string c(g_win.img.size(), 0);
        if (!wr(at, g_win.img.data(), g_win.img.size()) || !rd(at, &c[0], c.size()) || c != g_win.img) {
            p.err = "VISL's Windows part could not be copied into the game";
            g_winf = {};
            return false;
        }
        logf("Windows part: %zu functions, %zu KB", g_winf.f.size(), g_win.img.size() >> 10);
        std::string().swap(g_win.img);
        std::string().swap(g_win.file);
    }
    std::string note;
    const bool ok = asi::link(p, g_winf, note);
    if (ok && p.moved)
        logf("%s: another version than its .game file is for: %d places found again in it", p.name.c_str(), p.moved);
    if (!note.empty()) logf("%s: %s", p.name.c_str(), note.c_str());
    return ok;
}
static bool plug_go(const std::string &name) {
    for (auto &p : g_plugs)
        if (p.name == name) {
            if (p.err.empty() && !(is_asi(p) ? win_go(p) : plugs::link(p, plug_find)))
                logf("%s: %s", name.c_str(), p.err.c_str());
            if (!p.err.empty()) return false;
            if (!g_book.known && !is_asi(p)) {
                plugs::Places q;
                if (plugs::places(p.file, q)) g_book.patch((uint8_t *)&p.img[0], p.img.size(), q.row, q.rows, 0, 0);
            }
            auto small_go = [&] {
                std::string c(p.img.size(), 0);
                const uint64_t at = p.at - g_base;
                return wr(at, p.img.data(), p.img.size()) && rd(at, &c[0], c.size()) && c == p.img;
            };
            if (!(p.game.empty() ? small_go() : big_go(p))) {
                logf("%s: could not be copied into the game", name.c_str());
                return false;
            }
            const vm_plug_in in = {p.init, p.shut, p.start_at, p.starts, 0};
            int r = -1;
            std::string().swap(p.file);
            std::string().swap(p.img);
            return mail(OP_PLUG, name, std::string((const char *)&in, sizeof in), &r, 0) && !r;
        }
    return false;
}
// ViceHook's pluginsReload: its mods (and ScriptHook VI's) end, their files are read again, they start. Each keeps its
// place in the memory: one that has grown over it, or cannot be read, stays as it was
static void plugs_again() {
    static int64_t last;
    const int64_t t = now_ms();
    if (last && t - last < 5000) {
        logf("a mod asked to load the mods again, just after it was done: left out");
        return;
    }
    last = t;
    uint64_t room = g_work_sz - WK_HEAP;
    for (uint32_t i = 0; i < g_more_n; i++) room += g_more_sz[i];
    if (u32_of(SH(heap_used)) > room / 4 * 3) {
        logf("the mods are not loaded again: too little memory is left");
        notify("🚧 Mods not loaded again: too little memory left");
        return;
    }
    auto fresh = [](const plugs::Plug &p, plugs::Plug &n) {
        n.name = p.name;
        n.path = p.path;
        if (!read_file(p.path, n.file, 32 << 20))
            n.err = "cannot read the file";
        else {
            own_files(n);
            asi::open(n);
        }
        if (n.err.empty() && !n.vh) n.err = "it is no ViceHook mod any more";
        if (n.err.empty() && ((n.size + 0x3fffu) & ~0x3fffu) > ((p.size + 0x3fffu) & ~0x3fffu))
            n.err = "it has grown, start the game again for the new one";
        n.at = p.at;
        return n.err.empty();
    };
    std::vector<plugs::Plug *> go;
    for (auto &p : g_plugs)
        if (p.vh && p.at && p.desc && p.game.empty()) {
            plugs::Plug n;
            if (fresh(p, n))
                go.push_back(&p);
            else
                logf("%s stays as it is: %s", p.name.c_str(), n.err.c_str());
        }
    int r = 0, ok = 0;
    for (size_t i = go.size(); i--;)
        if (!mail(OP_PLUG, go[i]->name, "", &r, 0)) {
            logf("the game does not answer: mods are not loaded again");
            return;
        }
    own_save(); // what they wrote at the end too
    for (plugs::Plug *p : go) {
        plugs::Plug n;
        if (!fresh(*p, n)) logf("%s stays off: %s", p->name.c_str(), n.err.c_str());
        *p = std::move(n);
        if (p->err.empty()) ok += plug_go(p->name);
    }
    logf("%d of %zu mods loaded again in %lld ms", ok, go.size(), (long long)(now_ms() - t));
}
// what a mod can change in the running game: all on, each does nothing until a mod uses it. A word in
// /data/visl/off.txt (map shop story crash hold anims pictures menus repaint saves watch phone mouse big) turns one
// off, to find the cause of a crash.
static uint32_t allowed() {
    static const char *const W[] = {"map",   "shop",    "story", "crash", "kits",  "hold",  "anims", "pictures",
                                    "menus", "repaint", "saves", "watch", "phone", "mouse", "big"};
    uint32_t r = 32767;
    std::string t;
    if (!read_file(g_dir + "/off.txt", t, 4096)) return r;
    for (size_t a = 0; a < t.size();) {
        while (a < t.size() && !isalpha((unsigned char)t[a])) a++;
        size_t b = a;
        while (b < t.size() && isalpha((unsigned char)t[b])) b++;
        for (size_t i = 0; i < sizeof W / sizeof *W; i++)
            if (b > a && t.compare(a, b - a, W[i]) == 0) r &= ~(1u << i);
        a = b;
    }
    return r;
}
static bool install() {
    const uint32_t t = site_target();
    if (t == VM_ENTRY) { // a VISL from before is in this game: end its mods, take it out
        uint32_t m = u32_of(VM_RVA), z = 0;
        int r;
        if (m == VM_MAGIC) {
            core_report();
            if (u32_of(SH(on)) == 1) {
                g_logr = u32_of(SH(log_w));
                mail(OP_STOP_ALL, "", "", &r, 3000);
                for (int i = 0; i < 120 && u32_of(SH(save_held)) == 1 && alive(g_pid); i++) usleep(100000);
            } // a save that a mod held back is made first
            pwr(g_base + SH(snd_run), &z, 4);
            int i = 0;
            for (; i < 40 && (u32_of(SH(snd_state)) == 1 || u32_of(SH(snd_state)) == 2); i++) usleep(50000);
            usleep(300000);
            if (i == 40) {
                logf("the sound of the VISL from before does not end: restart the game");
                return false;
            }
        }
        {
            uint32_t f[2];
            if (m == VM_MAGIC && prd(SH(vfs_magic), f, 8) && f[0] == VFS_MAGIC && f[1]) {
                logf("the game still uses replaced files of the VISL from before: restart the game");
                return false;
            }
        }
        if (m == VM_MAGIC &&
            spots_ours("rows in the map's list")) { // our rows are in the list of the open map: without our code the
                                                    // game's script would hear of rows it does not know
            int i = 0;
            for (; i < 400 && u32_of(SH(mrow_open)) == 1; i++) {
                if (!i) logf("the pause map is open with rows of mods in it: close it, then the new VISL starts");
                usleep(50000);
            }
            if (i == 400) {
                logf("the map stayed open: close it and send VISL again");
                return false;
            }
        }
        site_set(0);
        wr(VM_RVA + 4, &z, 4);
        {
            const uint64_t none = 0;
            if (hook_target(SITE4) == VM_TEX_STUB) wr(VM_TEX_STUB + 0x68, &none, 8), wr(VM_TEX_STUB + 0x70, &none, 8);
        }
        usleep(500000);
        logf("the VISL from before is out");
    } else if (t && !clear_starter(t)) {
        logf("the script engine is already changed by another payload (%x)", t);
        return false;
    }
    if (!own_memory()) return false;
    plug_memory();
    std::vector<uint8_t> img(img_bin, img_end);
    {
        const book::Sites q = book::sites(sites_bin);
        const int shut = book::close(g_book, img.data(), img.size(), q);
        if (shut) logf("%d script functions are off: their places were not found", shut);
        g_book.patch(img.data(), img.size(), q.spot, q.spots, VM_RVA + VM_SIZE - 64,
                     (VM_RVA + (uint32_t)img.size() + 0xfff) & ~0xfffu);
        static_assert(IMG_SZ + 0x2500 < VM_SIZE, "room for what is not there");
    }
    const uint8_t *const nat_bin = g_book.nat.data(), *const nat_end = nat_bin + g_book.nat.size();
    const uint32_t *rel = (const uint32_t *)rel_bin;
    for (int i = 0; i < IMG_RELN; i++) {
        uint64_t v;
        memcpy(&v, &img[rel[i]], 8);
        v += g_base;
        memcpy(&img[rel[i]], &v, 8);
    }
    if (nat_end - nat_bin > (ptrdiff_t)WK_MAIL) {
        logf("the command table is too big");
        return false;
    }
    static vm_shared s;
    memset(&s, 0, sizeof s);
    s.magic = VM_MAGIC;
    s.base = g_base;
    s.plug_magic = PLUG_MAGIC;
    s.vfs_magic = VFS_MAGIC;
    s.allow = allowed();
    if (s.allow != 32767) logf("switched off by off.txt: %x left", s.allow);
    s.plug_at = g_plug_at;
    s.work = g_work;
    s.work_sz = g_work_sz;
    s.heap = g_work + WK_HEAP;
    s.heap_sz = g_work_sz - WK_HEAP;
    s.nat = g_work;
    s.nat_n = (uint32_t)((nat_end - nat_bin) / sizeof(vm_nat));
    s.mail = g_work + WK_MAIL;
    s.out = g_work + WK_OUT;
    s.pcm = g_work + WK_PCM;
    s.grow_fn = g_grow[0];
    s.grow_self = g_grow[1];
    memcpy(s.more, g_more, sizeof g_more);
    memcpy(s.more_sz, g_more_sz, sizeof g_more_sz);
    s.more_n = g_more_n;
    s.big_magic = g_big_at ? BIG_MAGIC : 0;
    s.big_at = g_big_at;
    s.big_key = g_big_key;
    s.wide_magic = g_wide_at ? WIDE_MAGIC : 0;
    s.wide_at = g_wide_at;
    s.wide_sz = g_wide_sz;
    s.mail_cap = VM_MAILSZ;
    s.mdl_magic = MDL_MAGIC;
    s.mdl_n = g_mdl_n;
    s.mdl = g_work + WK_MDL;
    static const char *const N[] = {
#define X(n) #n,
        VM_IMPORTS(X)
#undef X
    };
    static const char *const L[] = {"libSceLibcInternal.sprx",
                                    "libc.prx",
                                    "libkernel.sprx",
                                    "libkernel_web.sprx",
                                    "libkernel_sys.sprx",
                                    "libScePad.sprx",
                                    "libSceAudioOut.sprx",
                                    "libSceMouse.sprx",
                                    "libSceMouse.prx",
                                    "libSceUserService.sprx",
                                    0};
    int miss = 0, snd = 1;
    for (size_t i = 0; i < sizeof N / sizeof *N; i++)
        if (!(s.imp[i] = sym(L, N[i]))) {
            if (!strncmp(N[i], "sceMouse", 8) || !strncmp(N[i], "sceUserS", 8)) {
                logf("no mouse for mods: %s not found", N[i]);
                continue;
            }
            logf("system function %s not found", N[i]);
            if (!strncmp(N[i], "sceAudioOut", 11) || !strncmp(N[i], "scePthread", 10))
                snd = 0;
            else if (strcmp(N[i], "pipe") && strcmp(N[i], "sceKernelRead") && strcmp(N[i], "sceKernelWrite") &&
                     strcmp(N[i], "sceKernelClose"))
                miss++;
        }
    s.snd_ok = snd;
    if (!snd) logf("mods stay silent");
    if (miss) return false;
    int32_t h = -1;
    if (at(0xE063630u)) rd(PAD0_H, &h, 4);
    s.pad_handle = h;
    s.pad_ok = h >= 0;
    logf("controller handle %d", h);
    memcpy(&img[VM_SHARED - VM_RVA], &s, sizeof s);
    if ((size_t)(nat_end - nat_bin) > WK_MAIL || img.size() > VM_SIZE - 0x100) {
        logf("tables too big");
        return false;
    }
    if (!wr(VM_RVA, img.data(), img.size()) || !wr(g_work - g_base, nat_bin, nat_end - nat_bin)) {
        logf("copy into the game failed");
        return false;
    }
    std::vector<uint8_t> chk(img.size());
    if (!rd(VM_RVA, chk.data(), chk.size()) || memcmp(chk.data(), img.data(), img.size())) {
        logf("copy into the game is not the same");
        return false;
    }
    g_logr = 0;
    uint32_t on = 1;
    if (!wr(SH(on), &on, 4) || !site_set(VM_ENTRY)) {
        site_set(0);
        logf("the hook could not be written");
        return false;
    }
    logf("core in the game: %zu KB, %u natives", img.size() >> 10, s.nat_n / 2);
    return true;
}
#include "shape.hpp"
#include "anims.hpp"
#include "fixes.hpp"
#include "textures.hpp"
extern "C" const char visl_own_fixes[];
extern "C" const unsigned visl_own_fixes_len; // name, 0, size, 0, text; one after the other
static void own_fixes() {
    sets::g_own_fixes.clear();
    for (size_t i = 0; i < visl_own_fixes_len;) {
        const std::string name = visl_own_fixes + i;
        i += name.size() + 1;
        const std::string size = visl_own_fixes + i;
        i += size.size() + 1;
        const size_t n = strtoul(size.c_str(), nullptr, 10);
        sets::g_own_fixes.push_back({name, std::string(visl_own_fixes + i, n)});
        i += n;
    }
}
static void load_fixes() {
    auto a = std::make_shared<fixes::All>();
    for (auto &f : sets::g_own_fixes)
        if (ends(f.first, ".fix") && !community::exists(g_dir + "/fixes/" + f.first)) {
            std::string e;
            if (!fixes::parse(f.second, *a, e)) logf("%s: %s", f.first.c_str(), e.c_str());
        }
    for (auto &f : ls(g_dir + "/fixes"))
        if (ends(f, ".fix")) {
            std::string t, e;
            if (!read_file(g_dir + "/fixes/" + f, t) || !fixes::parse(t, *a, e))
                logf("fixes/%s: %s", f.c_str(), e.empty() ? "cannot read it" : e.c_str());
        }
    std::atomic_store(&fixes::now(), std::shared_ptr<const fixes::All>(a));
}
#include "types.hpp"
#include "picture.hpp"
#include "pics.hpp"
#include "letters.hpp"
#include "gamefont.hpp"
#include "files.hpp"
#include "repaint.hpp"
struct Packed {
    const char *name;
    const unsigned char *data;
    unsigned len;
};
extern const Packed g_kit[];
extern const unsigned g_kit_n; // VISE's ui_kit (MIT, letilav0)
static bool put_picture(const std::string &name, const Picture &p) {
    if (name.size() > 95) {
        logf("name too long, skipped: %s", name.c_str());
        return false;
    }
    if (!p.err.empty()) {
        logf("%s: %s", name.c_str(), p.err.c_str());
        return false;
    }
    if (!g_book.has("own pictures")) {
        off("pictures");
        return false;
    }
    struct {
        uint32_t w, h;
        float su, sv;
    } d = {p.w, p.h, p.su, p.sv};
    static_assert(offsetof(vm_shared, pic_sv) - offsetof(vm_shared, pic_w) == 12, "order of the picture's size");
    int r = -1;
    if (!pwr(g_base + SH(pic_w), &d, sizeof d) || !mail(OP_PIC, name, p.data, &r, 0) || r) {
        logf("%s: the game did not take the picture", name.c_str());
        return false;
    }
    logf("picture %s: %u x %u, %zu KB", name.c_str(), p.w, p.h, p.data.size() >> 10);
    return true;
}
// letters a mod needs: drawn beside the main loop, which goes on with the sound, and handed to the game when ready
static struct {
    std::atomic<int> state{0};
    std::vector<uint16_t> codes;
    letters::Made made;
    std::string code;
    uint32_t want = 0;
} g_letters;
static void *letters_thread(void *) {
    const int64_t t0 = now_ms();
    g_letters.made = letters::make(g_letters.codes, [](const char *n, std::string &o) {
        return read_file(std::string("/preinst/common/font/") + n, o, 16 << 20);
    });
    std::string err, t = g_letters.made.text;
    g_letters.code.clear();
    if (g_letters.made.pic.err.empty()) compile_text(std::move(t), g_letters.code, err);
    logf("letters: %d drawn, %d not in the PS5's fonts, %lld ms %s", g_letters.made.drawn, g_letters.made.missing,
         (long long)(now_ms() - t0), err.c_str());
    g_letters.state = 2;
    return 0;
}
static void letters_step(bool fresh) {
    const uint32_t want = u32_of(SH(lt_want));
    if (fresh) {
        g_letters.want = 0;
        if (g_letters.state != 1) g_letters.state = 0;
        return;
    }
    if (g_letters.state == 0 && want && want != u32_of(SH(lt_have))) {
        uint64_t at_ = 0;
        const uint32_t n = std::min<uint32_t>(u32_of(SH(lt_n)), letters::MOST);
        g_letters.codes.assign(n, 0);
        g_letters.want = want;
        prd(SH(lt_at), &at_, 8);
        pthread_t t;
        if (!n || !at_ || kernel_proc_copyout(g_pid, (intptr_t)at_, g_letters.codes.data(), n * 2))
            g_letters.codes.clear();
        g_letters.state = 1;
        if (pthread_create(&t, 0, letters_thread, 0))
            g_letters.state = 0;
        else
            pthread_detach(t);
    } else if (g_letters.state == 2) {
        g_letters.state = 0;
        uint32_t h = 0;
        int r = -1;
        const auto &p = g_letters.made.pic;
        if (g_letters.want == want && !g_letters.code.empty() &&
            put_picture("lib/visl_letters_" + std::to_string(p.h) + ".png", p) &&
            mail(OP_PUT, "lib/visl_letters", g_letters.code, &r, 0) && !r)
            h = p.h;
        if (g_letters.want == want) {
            wr(SH(lt_h), &h, 4);
            wr(SH(lt_have), &want, 4);
        }
        g_letters.made = {};
    }
}
// the game's own letters and buttons, when a mod asks: the core has read the two movies (src/gfont.h), drawn beside the
// main loop as well
static struct {
    std::atomic<int> state{0};
    std::vector<uint8_t> in[2];
    gamefont::Made made;
    Picture pic;
    std::string code;
    uint32_t want = 0;
} g_gfont;
static void *gfont_thread(void *) {
    const int64_t t0 = now_ms();
    auto &g = g_gfont;
    std::string err;
    g.code.clear();
    g.pic = {};
    g.made = gamefont::make(g.in[0], g.in[1]);
    for (auto &x : g.in) x = {};
    if (g.made.err.empty()) {
        g.pic = make_picture(g.made.px, g.made.w, g.made.h);
        g.made.px = {};
        if (g.pic.err.empty())
            compile_text(std::move(g.made.text), g.code, err);
        else
            err = g.pic.err;
    } else
        err = g.made.err;
    logf("the game's own letters: %u x %u, %u buttons, %lld ms %s", g.made.w, g.made.h, g.made.buttons,
         (long long)(now_ms() - t0), err.c_str());
    g.state = 2;
    return 0;
}
static void gfont_step(bool fresh) {
    auto &g = g_gfont;
    if (fresh) {
        if (g.state != 1) g.state = 0;
        g.want = 0;
        return;
    }
    if (u32_of(SH(ga_asks)) && !u32_of(SH(ga_in))) {
        const uint32_t in = g_book.has("the game's own letters") ? 1 : 2;
        wr(SH(ga_in), &in, 4);
        if (in == 2) logf("the game's own letters are off in this game version");
    }
    const uint32_t want = u32_of(SH(ga_want));
    auto done = [&](uint32_t h, uint32_t bad) {
        wr(SH(ga_h), &h, 4);
        wr(SH(ga_bad), &bad, 4);
        wr(SH(ga_have), &want, 4);
    };
    if (g.state == 0 && want && want != u32_of(SH(ga_have))) {
        uint64_t at_[2] = {};
        uint32_t n[2] = {};
        prd(SH(ga_at), at_, 16);
        prd(SH(ga_n), n, 8);
        bool ok = n[0] != 0;
        pthread_t t;
        g.want = want;
        try {
            for (int i = 0; i < 2 && ok; i++) {
                if (n[i] > 32u << 20) {
                    ok = false;
                    break;
                }
                g.in[i].assign(n[i], 0);
                if (n[i] && kernel_proc_copyout(g_pid, (intptr_t)at_[i], g.in[i].data(), n[i])) ok = false;
            }
        } catch (...) {
            ok = false;
        }
        g.state = 1;
        if (!ok || pthread_create(&t, 0, gfont_thread, 0)) {
            for (auto &x : g.in) x = {};
            g.state = 0;
            logf("the game's own letters: could not be read");
            done(0, 0);
        } else
            pthread_detach(t);
    } else if (g.state == 2) {
        g.state = 0;
        int r = -1;
        const bool mine = g.want == want;
        const bool ok = mine && !g.code.empty() &&
                        put_picture("lib/visl_game_" + std::to_string(g.pic.h) + ".png", g.pic) &&
                        mail(OP_PUT, "lib/visl_game", g.code, &r, 0) && !r;
        if (mine) done(ok ? g.pic.h : 0, g.made.bad);
        g.made = {};
        g.pic = {};
        g.code = {};
    }
}
// a mod's pixels for one of the game's own textures (repaint.hpp): one order at a time, made beside the main loop. The
// file is read by the core (src/tex.h); it is opened there before the next order can come
static struct {
    std::atomic<int> state{0};
    uint32_t seq = 0, kind = 0, size = 0;
    uint64_t key = 0, off = 0;
    std::string store, file, in, out;
    int res = 0;
    repaint::Store s;
} g_swap;
static bool pixel_file(const std::string &key, std::string &out) { // "Mod|sub/picture.png"
    const size_t b = key.find('|');
    if (b == std::string::npos || !b || key.find("..") != std::string::npos) return false;
    const std::string root = g_dir + "/mods/" + key.substr(0, b) + "/", f = key.substr(b + 1);
    return read_file(root + f, out, 32 << 20) || read_file(root + "scripts/" + f, out, 32 << 20);
}
static int swap_make(std::string &why) {
    auto &g = g_swap;
    using namespace repaint;
    std::vector<std::string> roots;
    for (const char *d : {"/mnt/sandbox/pfsmnt", "/mnt/sandbox"})
        for (auto &f : ls(d))
            if (!f.compare(0, 9, title()))
                for (const char *e : {"/data/ttdb", "/app0/data/ttdb"})
                    if (is_dir(std::string(d) + "/" + f + e)) roots.push_back(std::string(d) + "/" + f + e);
    const std::string p = find(roots, g.store, ls);
    if (p.empty()) {
        why = roots.empty() ? "the folder of the game's stores is not to be seen" : "the game has no such store";
        return NO_STORE;
    }
    if (g.s.path != p) {
        g.s = {};
        if (!load(p, g.s)) {
            g.s = {};
            why = "the store cannot be read";
            return BAD_STORE;
        }
    }
    std::string data;
    if (g.kind == 1) {
        const int i = by_key(g.s, g.key);
        if (i < 0) {
            why = "that texture is not in this store";
            return NO_KEY;
        }
        const Tex t = tex(&g.s.rec[(size_t)i * 16]);
        if (!t.at) {
            why = "that texture has no pixels in this store";
            return NO_KEY;
        }
        if (g.in.empty() && (g.file.empty() || !pixel_file(g.file, g.in))) {
            why = "the picture was not found";
            return NO_PICTURE;
        }
        const int r = make(g.in, t, data, why);
        if (r != 1) return r;
        g.off = t.at;
    } else {
        if (by_place(g.s, g.off, g.in.size()) < 0) {
            why = "no texture of this store begins there and has that size (the places and sizes are those of the "
                  "PS5's stores, not of the Xbox's)";
            return NO_PLACE;
        }
        data.swap(g.in);
    }
    g.size = (uint32_t)data.size();
    g.out = g_dir + "/repaint/" + std::to_string(g.seq) + ".bin";
    mkdir((g_dir + "/repaint").c_str(), 0777);
    FILE *f = fopen(g.out.c_str(), "wb");
    bool ok = f && fwrite(data.data(), 1, data.size(), f) == data.size();
    if (f) ok = !fclose(f) && ok;
    if (ok)
        chmod(g.out.c_str(), 0666);
    else {
        remove(g.out.c_str());
        why = "the disk is full?";
        return DISK;
    }
    return 1;
}
static void *swap_thread(void *) {
    auto &g = g_swap;
    const int64_t t0 = now_ms();
    std::string why;
    try {
        g.res = swap_make(why);
    } catch (...) {
        g.res = repaint::NO_MEMORY;
        why = "not enough memory";
    }
    g.in.clear();
    g.in.shrink_to_fit();
    logf(g.res == 1 ? "own pixels for %s: %u KB, %lld ms%s" : "own pixels for %s: not possible, %u KB, %lld ms: %s",
         g.store.c_str(), g.res == 1 ? g.size >> 10 : 0, (long long)(now_ms() - t0), why.c_str());
    g.state = 2;
    return 0;
}
static void swap_step(bool fresh) {
    auto &g = g_swap;
    static bool hooked;
    if (fresh) {
        hooked = false;
        if (g.state != 1) {
            g.state = 0;
            for (auto &f : ls(g_dir + "/repaint")) remove((g_dir + "/repaint/" + f).c_str());
        }
        return;
    }
    if (!hooked && u32_of(SH(swap_want))) {
        const uint32_t in = g_book.has("own pixels") && swap_hook() ? 1 : 2;
        hooked = true;
        wr(SH(swap_in), &in, 4);
        logf(in == 1
                 ? "own pixels for the game's textures: on"
                 : "own pixels for the game's textures: off (after an update of VISL the game must be started again)");
    }
    const uint32_t seq = u32_of(SH(sw_seq));
    if (g.state == 0 && seq != u32_of(SH(sw_ack))) {
        char st[96] = {}, fi[160] = {};
        uint64_t at_ = 0;
        if (!g.out.empty()) {
            remove(g.out.c_str());
            g.out.clear();
        } // the core has it open by now, or never will
        prd(SH(sw_store), st, 95);
        prd(SH(sw_file), fi, 159);
        prd(SH(sw_key), &g.key, 8);
        prd(SH(sw_off), &g.off, 8);
        prd(SH(sw_at), &at_, 8);
        g.seq = seq;
        g.kind = u32_of(SH(sw_kind));
        g.store = st;
        g.file = fi;
        const uint32_t n = u32_of(SH(sw_size));
        g.in.clear();
        bool ok = n <= 64u << 20;
        try {
            if (ok && n) {
                g.in.assign(n, 0);
                ok = !kernel_proc_copyout(g_pid, (intptr_t)at_, &g.in[0], n);
            }
        } catch (...) {
            ok = false;
        }
        pthread_t t;
        g.state = 1;
        if (!ok || pthread_create(&t, 0, swap_thread, 0)) {
            g.in.clear();
            g.res = repaint::NO_BYTES;
            g.state = 2;
        } else
            pthread_detach(t);
    } else if (g.state == 2) {
        g.state = 0;
        if (g.seq != seq) return;
        const int64_t r = g.res;
        if (r == 1) {
            char p[160] = {};
            snprintf(p, sizeof p, "%s", g.out.c_str());
            wr(SH(sw_file), p, sizeof p);
            wr(SH(sw_off), &g.off, 8);
            wr(SH(sw_size), &g.size, 4);
            wr(SH(sw_n), &g.s.n, 4);
            wr(SH(sw_first), &g.s.key.front(), 8);
            wr(SH(sw_last), &g.s.key.back(), 8);
        }
        wr(SH(sw_res), &r, 8);
        wr(SH(sw_ack), &seq, 4);
    }
}
static int g_pic_out; // pictures no script asks for: the first is named, the rest counted
static void find_pngs(const std::string &dir, const std::string &name, const std::string &text, int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (ends(f, ".png")) {
            std::string b;
            if (!pic_wanted(text, f)) {
                if (!g_pic_out++) logf("picture %s%s is not used by a script, left out", name.c_str(), f.c_str());
            } else {
                if (read_file(p, b, 16 << 20))
                    put_picture(name + f, make_picture(b));
                else
                    logf("cannot read %s", p.c_str());
            }
        } else if (depth < 3 && !(!depth && f == "scripts") && is_dir(p))
            find_pngs(p, name + f + "/", text, depth + 1);
    }
}
// mod models (stream folder): the Xbox files as they are, only the first letter of the ending is the PS5's
static void find_models(const std::string &dir, std::vector<std::string> &v, int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (ends(f, ".zdr") || ends(f, ".ztyp"))
            v.push_back(p);
        else if (depth < 4 && is_dir(p))
            find_models(p, v, depth + 1);
    }
}
static void find_textures(const std::string &dir, std::vector<std::string> &v, int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (ends(f, ".dgtex"))
            v.push_back(p);
        else if (depth < 4 && is_dir(p))
            find_textures(p, v, depth + 1);
    }
}
static std::set<std::string> load_files(
    const std::vector<Mod>
        &mods) { // first of all: the game takes a file when it needs it, what comes later is too late for this time
    std::set<std::string> in;
    std::vector<files::Item> v;
    for (auto &m : mods)
        if (m.on) files::find(v, m.id);
    if (v.empty()) return in;
    const int64_t t0 = now_ms();
    uint64_t sum = 0;
    int n = 0;
    state("Loading the replaced game files");
    for (auto &f : v) {
        if (sum + f.size > (32u << 20)) {
            logf("files: too much for now, %s and the rest stay out", f.name.c_str());
            off("some game files");
            break;
        }
        std::string b;
        int r = -1;
        if (!read_file(f.path, b, 32 << 20) || b.empty()) {
            logf("files: cannot read %s", f.path.c_str());
            continue;
        }
        if (!g_book.has("replaced files")) {
            off("game files");
            break;
        }
        if (!mail(OP_VFS, f.name, b, &r, 0) || (r && r != 2)) {
            logf("files: the game did not take %s (%d)", f.name.c_str(), r);
            if (!alive(g_pid)) return in;
            if (r == -3 || r == -5) {
                off("game files");
                break;
            }
            continue;
        }
        sum += b.size();
        n++;
        in.insert(f.mod);
    }
    pump_log();
    logf("files: %d of %zu replaced game files are ready, %llu KB in %lld ms", n, v.size(),
         (unsigned long long)sum >> 10, (long long)(now_ms() - t0));
    return in;
}
static void
load_textures(const std::vector<Mod> &mods) { // before the models: a shape looks for its textures when it is loaded
    std::vector<std::string> v;
    for (auto &m : mods)
        if (m.on) find_textures(g_dir + "/mods/" + m.id, v);
    std::vector<textures::Item> t;
    for (auto &p : v) {
        textures::Item i;
        if (textures::head(p, i))
            t.push_back(i);
        else
            logf("texture %s stays out: not a kind VISL knows", p.c_str());
    }
    if (t.empty()) return;
    uint64_t size = 0;
    const std::string path = g_dir + "/textures.ttpf", head = textures::plan(t, size);
    if (head.empty()) {
        logf("textures: too much for one file");
        return;
    }
    const uint64_t sig = textures::sign(t, head);
    char s[64];
    snprintf(s, sizeof s, "%016llx %llu", (unsigned long long)sig, (unsigned long long)size);
    std::string was;
    struct stat st;
    if (!read_file(path + ".sig", was) || was != s || stat(path.c_str(), &st) || (uint64_t)st.st_size != size) {
        const int64_t t0 = now_ms();
        state("Preparing the mod textures");
        remove((path + ".sig").c_str());
        if (!textures::write(path, t, head, size)) {
            logf("textures: %s could not be written", path.c_str());
            return;
        }
        if (FILE *f = fopen((path + ".sig").c_str(), "wb")) {
            fputs(s, f);
            textures::to_disk(f);
            fclose(f);
        }
        logf("textures: %zu made ready, %llu KB in %lld ms", t.size(), (unsigned long long)size >> 10,
             (long long)(now_ms() - t0));
    }
    if (!tex_hook()) {
        logf("textures: the game's reader is not as expected, mod textures stay off");
        off("textures");
        return;
    }
    std::string b((const char *)&sig, 8);
    b.append((const char *)&size, 8);
    b += head;
    int r = -1;
    if (!mail(OP_TEX, path, b, &r, 0) || (r && r != 2)) {
        static const char *const T[] = {"not started",          "letter read",
                                        "opening the file",     "comparing the file",
                                        "looking up the names", "in the game's add function",
                                        "setting the entry",    "in the game's table function",
                                        "looking up again",     "done"};
        logf("textures: not in (%d), last step: %s", r, T[std::min(g_tex_step, 9u)]);
        if (r == -5) remove((path + ".sig").c_str());
        off("textures");
    }
}
static void load_models(const std::vector<Mod> &mods) {
    std::vector<std::string> v;
    for (auto &m : mods)
        if (m.on) find_models(g_dir + "/mods/" + m.id, v);
    if (v.empty() && !g_mdl_n) return;
    if (!g_book.has("own models") || !mem_hook(true)) {
        logf("models: the game's memory reader is not as expected, mod models stay off");
        off("models");
        return;
    }
    logf("models: reads from memory wait for their place now");
    std::sort(v.begin(), v.end());
    size_t sum = 0;
    int n = 0, fixed = 0;
    bool full = false;
    std::string all; // shapes first, then the files that name them
    auto put = [&](const std::string &nm, const std::string &b) {
        if (full || sum + b.size() > (32u << 20)) {
            if (!full) logf("too many models for now, %s and the rest stay out", nm.c_str());
            full = true;
            return;
        }
        int r = -1;
        if (!mail(OP_MODEL, nm, b, &r, 0) || (r && r != 2)) {
            logf("model %s: the game did not take it (%d)", nm.c_str(), r);
            return;
        }
        sum += b.size();
        n++;
    };
    for (int typ = 0; typ < 2; typ++) {
        std::vector<types::Pack> packs;
        for (auto &p : v) {
            if (ends(p, ".ztyp") != !!typ) continue;
            std::string b, nm = p.substr(p.rfind('/') + 1);
            for (auto &c : nm) c = (char)tolower((unsigned char)c);
            nm[nm.rfind('.') + 1] = 'p';
            if (nm.size() > 63 || !read_file(p, b, 32 << 20)) {
                logf("cannot use %s", p.c_str());
                continue;
            }
            if (typ) {
                all += nm;
                bool in = false;
                for (auto &q : packs)
                    if (q.add(b)) {
                        in = true;
                        break;
                    }
                if (!in) {
                    packs.emplace_back();
                    packs.back().begin(b, nm);
                }
                continue;
            }
            bool mirror = false;
            if (access((g_dir + "/no_fixes").c_str(), F_OK)) {
                const size_t cut = p.rfind('/') + 1;
                std::string low = p.substr(cut);
                for (auto &c : low) c = (char)tolower((unsigned char)c);
                if (const fixes::Twin *tw = fixes::twin(low, b)) {
                    std::string o;
                    if (read_file(p.substr(0, cut) + tw->good.c_str(), o, 32 << 20) && fixes::fnv(o) == tw->good_is) {
                        b.swap(o);
                        mirror = true;
                        logf("fix: %s is %s in a mirror (its own is broken)", tw->bad.c_str(), tw->good.c_str());
                    }
                }
            }
            const int f = shape::fix(b, 0, mirror);
            if (f == 1)
                fixed++;
            else if (f) {
                logf("model %s stays out: %s", nm.c_str(),
                     f == -2 ? "no room to repair its triangle groups" : "its shape is not one VISL can check");
                continue;
            } // a shape the PS5 cannot draw freezes the whole console
            put(nm, b);
            if (!alive(g_pid)) return;
        }
        uint32_t h = 2166136261u, part = 0;
        for (char c : all) h = (h ^ (uint8_t)c) * 16777619u; // files with the same stock list became one
        for (auto &q : packs) {
            if (q.n > 1) {
                char nm[40];
                snprintf(nm, sizeof nm, "visl_%08x_%u.ptyp", h, part++);
                logf("models: %u side files became one, %zu KB", q.n, q.all.size() >> 10);
                put(nm, q.all);
            } else
                put(q.name, q.all);
        }
    }
    if (n) logf("%d model files, %zu KB, %d shapes repaired for the PS5", n, sum >> 10, fixed);
}
// clips, graphs and bone masks of a mod: the game gets them under their own names, as if they had always been there;
// nothing of the game is replaced
static void find_anims(const std::string &dir, std::vector<std::string> &v, int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (anims::is(f))
            v.push_back(p);
        else if (depth < 4 && is_dir(p))
            find_anims(p, v, depth + 1);
    }
}
static void load_anims(const std::vector<Mod> &mods) {
    std::vector<std::string> v;
    for (auto &m : mods)
        if (m.on) {
            std::vector<std::string> one;
            find_anims(g_dir + "/mods/" + m.id, one);
            std::sort(one.begin(), one.end());
            v.insert(v.end(), one.begin(), one.end());
        }
    if (v.empty()) return;
    if (!(allowed() & 64)) {
        logf("animations: %zu files stay out, off.txt says so", v.size());
        return;
    }
    if (!g_book.has("own models") || !g_book.has("own animations") || !mem_hook(true)) {
        logf("animations: the game is not as expected, animations of mods stay off");
        off("animations");
        return;
    }
    std::map<std::string, std::string> had;
    size_t sum = 0;
    int n = 0, there = 0;
    for (auto &p : v) {
        const std::string nm = anims::game_name(p.substr(p.rfind('/') + 1));
        std::string b;
        auto old = had.find(nm);
        if (old != had.end()) {
            logf("animations: %s is there twice, %s counts", p.c_str(), old->second.c_str());
            continue;
        }
        if (nm.size() > 63) {
            logf("animations: the name is too long, left out: %s", p.c_str());
            continue;
        }
        if (!read_file(p, b, 32 << 20)) {
            logf("animations: cannot read %s", p.c_str());
            continue;
        }
        if (const char *w = anims::check(nm, b)) {
            logf("animations: %s stays out: %s", p.c_str(), w);
            continue;
        }
        if (sum + b.size() > (32u << 20)) {
            logf("animations: more than 32 MB, %s and the rest stay out", nm.c_str());
            break;
        }
        had[nm] = p;
        int r = -1;
        if (!mail(OP_MODEL, nm, b, &r, 0) || (r && r != 2)) {
            logf("animations: %s: the game did not take it (%d%s)", nm.c_str(), r,
                 r == -7   ? ": it has one with this name, replacing is not possible yet"
                 : r == -4 ? ": no room left for this kind"
                           : "");
            if (!alive(g_pid)) return;
            continue;
        }
        sum += b.size();
        n++;
        there += r == 2;
    }
    if (n) logf("animations: %d files of mods are in the game (%d from before), %zu KB", n, there, sum >> 10);
}
// which of VISE's shared libraries a script asks for: require("x"), require("@/x"), pcall(require, "x")
static void wanted(const std::string &t, std::set<std::string> &w) {
    for (size_t a = 0; (a = t.find("require", a)) != std::string::npos;) {
        a += 7;
        while (a < t.size() && strchr(" \t(,", t[a])) a++;
        if (a >= t.size() || (t[a] != '"' && t[a] != '\'')) continue;
        const size_t b = t.find(t[a], a + 1);
        if (b == std::string::npos || b - a > 60) continue;
        std::string n = t.substr(a + 1, b - a - 1);
        if (!n.compare(0, 2, "@/")) n.erase(0, 2);
        w.insert("lib/" + n);
    }
    if (t.find("vise.ui") != std::string::npos || t.find("subtitle") != std::string::npos) {
        w.insert("lib/ui_kit_draw");
        w.insert("lib/ui_kit_font");
    }
    if (t.find("raster_frame") != std::string::npos) w.insert("lib/ui_kit_font");
}
// cars of Vehicle Forge: VehicleForge/addons.tsv (or the older VehicleSDKStudio/addons.tsv) anywhere in a mod's folder,
// for vise.vehicle_addons
static void find_addons(const std::string &dir, std::string &out, int depth = 0) {
    // Independent of the PC asset index. A candidate must still pass the live registry checks.
    if (is_dir(dir + "/TDBBikeLife/VISL")) {
        std::string path = dir + "/TDBBikeLife/VISL/bikes.tsv", rows;
        if (read_file(path, rows, 4096) && rows.find_first_of("\1\2") == std::string::npos)
            out += "\2" + path + "\n" + rows + "\n";
    }
    for (const char *n : {"/VehicleForge", "/VehicleSDKStudio"})
        if (is_dir(dir + n) && !access((dir + n + "/addons.tsv").c_str(), F_OK)) {
            std::string t;
            if (read_file(dir + n + "/addons.tsv", t, 65536)) out += "\1" + dir + n + "/addons.tsv\n" + t + "\n";
            return;
        }
    if (depth < 4)
        for (auto &f : ls(dir))
            if (is_dir(dir + "/" + f)) find_addons(dir + "/" + f, out, depth + 1);
}
static void load_extras(const std::vector<Mod> &mods) {
    std::set<std::string> need{"lib/visl_more"};
    for (auto &m : mods)
        if (m.on) {
            std::string all, t;
            for (auto &f : m.files)
                if (read_file(f.path, t)) all += t;
            wanted(all, need);
            if (all.find("vehicle_addons") != std::string::npos) {
                std::string a;
                int r = -1;
                for (auto &q : mods)
                    if (q.on) find_addons(g_dir + "/mods/" + q.id, a);
                if (!a.empty()) mail(OP_PUT, "@addons.tsv", a, &r, 0);
            }
            if (!m.plugs.empty())
                for (auto &x : {"visl_draw", "ui_kit_draw", "ui_kit_font", "visl_world", "visl_deep", "visl_phone",
                                "visl_look", "visl_cars", "visl_shop", "visl_story", "visl_radio", "visl_save",
                                "visl_guns", "visl_kits", "visl_rows"})
                    need.insert(std::string("lib/") +
                                x); // what a plugin draws goes through these; it has no script that could ask for them
            for (auto &p : g_plugs)
                if (p.vh && p.err.empty()) {
                    need.insert("lib/visl_vh");
                    if (p.sh) need.insert("lib/visl_names");
                } // visl_names: the names of all game commands, ScriptHook VI mods ask by them
            if (worldly(all, false))
                for (auto &x : {"world", "deep", "phone", "look", "cars", "shop", "story", "radio", "save", "guns",
                                "kits", "rows"})
                    need.insert(std::string("lib/visl_") + x);
            const std::string d = g_dir + "/mods/" + m.id;
            g_pic_out = 0;
            if (is_dir(d)) {
                find_pngs(d, m.id + "/", all);
                if (is_dir(d + "/scripts")) find_pngs(d + "/scripts", m.id + "/", all);
            }
            if (g_pic_out > 1) logf("%s: %d pictures in all are not used by a script", m.id.c_str(), g_pic_out);
        }
    for (size_t was = 0; was != need.size();) {
        was = need.size();
        const std::set<std::string> now = need;
        for (unsigned i = 0; i < g_kit_n; i++)
            if (now.count(g_kit[i].name) && strncmp(g_kit[i].name, "lib/visl_", 9))
                wanted(std::string((const char *)g_kit[i].data, g_kit[i].len), need);
        if (need.size() > 1)
            for (unsigned i = 0; i < g_kit_n; i++)
                if (now.count(g_kit[i].name) && strncmp(g_kit[i].name, "lib/visl_", 9) &&
                    worldly(std::string((const char *)g_kit[i].data, g_kit[i].len),
                            !strncmp(g_kit[i].name, "lib/ui_kit", 10)))
                    for (auto &x : {"world", "deep", "phone", "look", "cars", "shop", "story"})
                        need.insert(std::string("lib/visl_") + x);
        if (need.count("lib/visl_world")) {
            need.insert("lib/ui_kit_draw");
            need.insert("lib/ui_kit_font");
        }
        if (need.count("lib/ui_kit_draw")) need.insert("lib/ui_kit_atlas.png");
    }
    for (unsigned i = 0; i < g_kit_n; i++)
        if (need.count(g_kit[i].name)) {
            const std::string n = g_kit[i].name;
            int r = -1;
            if (ends(n, ".png"))
                put_picture(n, make_packed(g_kit[i].data));
            else {
                std::string b((const char *)g_kit[i].data, g_kit[i].len);
                if (!n.compare(0, 9, "lib/visl_")) b = g_book.text(b);
                std::string bc, e;
                if (!compile_text(b, bc, e))
                    logf("%s: %s", n.c_str(), e.c_str());
                else if (!mail(OP_PUT, n, bc, &r, 0) || r)
                    logf("%s: the game did not take it (%d)", n.c_str(), r);
            }
        }
}
static void load_mods(std::vector<Mod> &mods) {
    int on = 0, bad = 0;
    std::vector<Script> all;
    for (auto &m : mods)
        if (m.on) {
            for (auto &f : m.files)
                if (f.lib) all.push_back(f);
        }
    add_scripts(all, g_dir + "/lib", "lib/", true);
    auto put = [&](const Script &f) {
        std::string bc, err;
        int r = -1;
        std::string src;
        if (!read_file(f.path, src))
            err = "cannot read the file";
        else if (access((g_dir + "/no_fixes").c_str(), F_OK)) {
            std::string done, miss;
            fixes::text(f.name, src, done, miss);
            if (!done.empty()) logf("fix: %s: %s", f.name.c_str(), done.c_str());
            if (!miss.empty()) logf("fix: %s: another version, left out: %s", f.name.c_str(), miss.c_str());
        }
        if (!err.empty() || !compile_text(std::move(src), bc, err)) {
            logf("%s: %s", f.path.c_str(), err.c_str());
            return false;
        }
        if (!mail(OP_PUT, f.name, bc, &r, 0) || r) {
            logf("%s: the game did not take it (%d)", f.name.c_str(), r);
            return false;
        }
        return true;
    };
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_live.clear();
    }
    g_had.clear();
    if (g_ring) {
        char t[40];
        int r = -1;
        snprintf(t, sizeof t, "%llx %d", (unsigned long long)(g_base + g_ring), g_ring_late);
        mail(OP_PUT, "@saves", t, &r, 0);
    }
    const std::set<std::string> repl = load_files(mods);
    load_extras(mods);
    load_textures(mods);
    load_models(mods);
    load_anims(mods);
    for (auto &f : all) put(f);
    for (auto &m : mods)
        if (m.on)
            for (auto &f : m.files)
                if (!f.lib) {
                    std::string t;
                    int r = -1;
                    if (read_file(save_path(f.name), t, VM_OUTSZ) && !t.empty())
                        mail(OP_PUT, "@save/" + f.name, t, &r, 0);
                }
    for (auto &m : mods)
        if (m.on) {
            bool ok = m.scripts > 0 || !m.plugs.empty() || repl.count(m.id);
            if (!ok) logf("%s: nothing in its folder that VISL can run was found", m.id.c_str());
            for (auto &f : m.plugs)
                if (!plug_go(f.name)) ok = false;
            for (auto &f : m.files)
                if (!f.lib) {
                    int r = -1;
                    if (!put(f) || !mail(OP_START, f.name, "", &r, 0) || r) ok = false;
                }
            on += ok;
            bad += !ok;
        }
    pump_log();
    char t[96];
    snprintf(t, sizeof t,
             bad ? "GTA VI is running: %d mods on, %d with a problem (see the log)" : "GTA VI is running: %d mods on",
             on, bad);
    state(t);
    if (bad)
        notify("🚧 %d of %d mods failed", bad, on + bad);
    else if (!g_off.empty())
        notify("🚧 Loaded without %s", g_off.c_str());
    else
        notify("🌴 %d mod%s loaded", on, on == 1 ? "" : "s");
}
static std::string pose_note() { // every skeleton as big as the player's: does the pose get there?
    if (!u32_of(SH(pose_want))) return "";
    const uint32_t c = u32_of(SH(draw_came)), l = u32_of(SH(draw_last)), g = u32_of(SH(fin_got));
    char b[400];
    snprintf(b, sizeof b,
             "; POSE: %u finished frames written (%u with the bone table, %u had none), %u of %u bones there; what is "
             "drawn: looked at %u times, %u times our frame, turns arrived %u of %u at best, %u of %u last",
             u32_of(SH(fin_n)), u32_of(SH(fin_table)), u32_of(SH(fin_none)), g >> 16, g & 0xFFFF, u32_of(SH(draw_n)),
             u32_of(SH(draw_same)), c >> 16, c & 0xFFFF, l >> 16, l & 0xFFFF);
    return b;
}
// the script stands still: keep the stack of its thread, it tells where the game is (read only, VISL's own reader)
static void stuck_dump(const char *mod, uint32_t nat, int n) {
    static int times;
    uint64_t lo = 0, end = 0;
    prd(SH(stack_lo), &lo, 8);
    prd(SH(stack_end), &end, 8);
    if (!lo || times >= 12) return;
    times++;
    uint64_t a = lo > 0x10000 ? lo - 0x10000 : 0;
    if (a < end) a = end;
    a &= ~0xfffull;
    const uint64_t to = (lo + 0x2000) & ~0xfffull;
    std::string all;
    uint8_t pg[4096];
    std::string s;
    int k = 0;
    for (; a < to; a += 4096) {
        const bool ok = rd(a - g_base, pg, 4096);
        if (!ok) memset(pg, 0, 4096);
        all.append((char *)&a, 8);
        all.append((char *)pg, 4096);
        if (ok)
            for (int i = 0; i < 512 && k < 14; i++) {
                uint64_t v;
                memcpy(&v, pg + i * 8, 8);
                v -= g_base;
                uint8_t c[5];
                int32_t r;
                if (v < 0x1000 || v >= g_book.edge(0x8F692DC) || !rd(v - 5, c, 5) || c[0] != 0xe8) continue;
                memcpy(&r, c + 1, 4);
                char t[32];
                snprintf(t, sizeof t, " %x>%x", (unsigned)v, (unsigned)(v + r));
                s += t;
                k++;
            }
    }
    if (FILE *f = fopen((g_dir + (n < 10 ? "/stuck1.bin" : "/stuck2.bin")).c_str(), "wb")) {
        fwrite(&g_base, 1, 8, f);
        fwrite(&lo, 1, 8, f);
        fwrite(all.data(), 1, all.size(), f);
        fclose(f);
    }
    logf("%s stands still since %d ms in game command %x, base %llx:%s", mod, n * 100, nat, (unsigned long long)g_base,
         s.c_str());
}
// another version of the game: where is everything now? The game runs on meanwhile
static bool find_places() {
    std::vector<plugs::Places> pl(g_plugs.size());
    std::vector<book::Extra> ex;
    for (size_t i = 0; i < g_plugs.size(); i++)
        if (!is_asi(g_plugs[i]) && plugs::places(g_plugs[i].file, pl[i]) && pl[i].n)
            ex.push_back({pl[i].marks, pl[i].n});
    const std::string path = g_dir + "/places.bin", mark = g_dir + "/newgame.txt";
    std::string keep;
    read_file(path, keep);
    const std::string was = keep;
    const int64_t t0 = now_ms();
    g_book.say = [](const std::string &s) {
        logf("places: %s", s.c_str());
        state("Another game version: looking for the places VISL needs");
    };
    g_book.open(prints_bin);
    const book::Read look = [](uint32_t a, void *b, size_t n) { return rd(a, b, n); };
    int is = -1;
    for (int i = 0; is < 0 && alive(g_pid) && i < 240; i++)
        if ((is = book::Book::same(look, known_bin)) < 0) usleep(250000); // the game may still be loading its code
    if (!alive(g_pid)) return false;
    if (is < 0) is = book::Book::same(look, known_bin, 16);
    if (is < 0) {
        logf("places: the game's code cannot be read, VISL stays out");
        return false;
    }
    if (!is) {
        for (int i = 0; i < 20 && alive(g_pid); i++) sleep(1);
        if (book::Book::same(look, known_bin, 16) == 1) is = 1;
    } // another version: let it load to the end first, then look again
    const bool ok = g_book.look(look, VM_RVA, known_bin, prints_bin, prints_end - prints_bin, nat_bin,
                                nat_end - nat_bin, ex, keep, is == 1);
    game::find() = [](uint64_t v, bool cmd) -> uint64_t {
        uint32_t r = 0;
        if (!cmd)
            r = g_book.at((uint32_t)v);
        else
            for (size_t i = 0; i + 12 <= g_book.nat.size() && !r; i += 12) {
                uint64_t k;
                uint32_t a;
                memcpy(&k, &g_book.nat[i], 8);
                memcpy(&a, &g_book.nat[i + 8], 4);
                if (k == v && !(a >> 31)) r = a;
            }
        return r ? g_base + r : 0;
    };
    if (ok && g_book.known) {
        std::lock_guard<std::mutex> l(g_mu);
        g_game.clear();
        return true;
    }
    std::string o;
    for (auto &x : g_book.off) o += (o.empty() ? "" : ", ") + x;
    char b[160];
    snprintf(b, sizeof b, "New game version: %zu of %zu places and %u of %u commands found.",
             g_book.places.size() - g_book.lost, g_book.places.size(), (unsigned)(g_book.nat.size() / 24),
             (unsigned)((nat_end - nat_bin) / 24));
    logf("places: %s Off: %s. %lld ms", b, o.empty() ? "nothing" : o.c_str(), (long long)(now_ms() - t0));
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_game = !ok ? "New game version: VISL needs an update for it."
                     : std::string(b) + (o.empty() ? "" : " Off for now: " + o + ".");
    }
    if (!ok) return false;
    if (keep != was)
        if (FILE *f = fopen(path.c_str(), "wb")) {
            fwrite(keep.data(), 1, keep.size(), f);
            fclose(f);
        }
    if (!access(mark.c_str(), F_OK)) {
        set_crash("GTA VI closed soon after VISL started in the new game version, so VISL stays out. Press OK to let "
                  "it try again.");
        logf("places: the last try ended early, VISL stays out");
        return false;
    }
    for (size_t i = 0; i < g_plugs.size(); i++)
        if (g_plugs[i].err.empty() && !is_asi(g_plugs[i])) {
            int miss = 0;
            const bool has = plugs::places(g_plugs[i].file, pl[i]);
            for (uint32_t k = 0; k < pl[i].rows; k++)
                miss += !g_book.at(pl[i].row[k * 2 + 1]) && !g_book.edge(pl[i].row[k * 2 + 1]);
            if (!has || miss) {
                g_plugs[i].err =
                    has ? "needs places that are not found in this game version" : "made for another game version";
                logf("%s: %s", g_plugs[i].name.c_str(), g_plugs[i].err.c_str());
            }
        }
    return true;
}
#include "ending.hpp"
#define DUMPS "/user/devlog/system/sce_coredumps.0"
static time_t g_began, g_moved, g_dump_at;
static int g_end; // g_moved: when the scripts were last seen going on
static std::string g_dump, g_told, g_at_work;
static void game_session(pid_t pid) {
    g_pid = pid;
    g_base = 0;
    g_off.clear();
    load_fixes();
    uint32_t h;
    state("GTA VI is starting");
    logf("GTA VI found (pid %d)", pid);
    std::vector<Mod> mods = scan_mods();
    int want = 0;
    for (auto &m : mods) want += m.on;
    if (!want) {
        logf("no mod is on: the game is left alone");
        state("GTA VI is running without mods");
        while (alive(pid)) sleep(2);
        return;
    }
    while (alive(pid)) {
        if (!kernel_dynlib_handle(pid, "eboot.bin", &h)) {
            intptr_t b = kernel_dynlib_mapbase_addr(pid, h);
            if (b > 0) {
                g_base = (uint64_t)b;
                break;
            }
        }
        usleep(200000);
    }
    while (alive(pid) && !get_cr3(pid)) usleep(200000);
    plugs_scan(mods);
    if (alive(pid) && !find_places()) {
        if (!alive(pid)) return;
        state("This game version is too different: VISL needs an update");
        notify("🚧 New game version: VISL needs an update");
        while (alive(pid)) sleep(2);
        return;
    }
    // wait until the game has finished starting (main menu): other payloads work on the game before that
    uint16_t n = 0, last = 0;
    int same = 0;
    bool story = false;
    {
        std::string t;
        for (auto &x : mods)
            if (x.on)
                for (auto &f : x.files)
                    if (!story && read_file(f.path, t)) story = saves::wanted(t);
        saves::first = {};
    }
    while (alive(pid) && same < 5) {
        for (int i = 0; i < 20; i++) {
            if (story) saves::look(g_base);
            usleep(50000);
        }
        n = 0;
        rd(MODS_N, &n, 2);
        same = n && n == last ? same + 1 : 0;
        last = n;
    }
    if (!alive(pid)) return;
    state("Load your save, the mods start with the game world");
    if (!g_book.known)
        if (FILE *f = fopen((g_dir + "/newgame.txt").c_str(), "wb")) {
            fputs("1", f);
            fflush(f);
            fsync(fileno(f));
            fclose(f);
        } // gone again after a minute without trouble
    if (!install()) {
        if (!alive(pid)) return;
        state("VISL could not get into the game (see the log)");
        notify("🚨 Mods could not start");
        while (alive(pid)) sleep(2);
        return;
    }
    {
        bool want = story;
        g_ring = 0;
        g_ring_late = false;
        if (want) saves::look(g_base); // what is told stands in our own memory, so after install()
        if (want && !(allowed() & 4)) {
            want = false;
            logf("story saves: off, off.txt says so");
        }
        if (want) {
            g_ring = saves::in(saves_bin, saves_end - saves_bin, g_base, free_spot, g_ring_late);
            if (g_ring && g_ring_late) {
                saves::look(g_base);
                if (saves::tell(g_ring)) {
                    g_ring_late = false;
                    logf("story saves: %.8s was read before, seen in the game's memory", saves::first.name);
                }
            }
            logf(g_ring ? "story saves: watched%s" : "story saves: off%s",
                 g_ring_late ? ", but one was read before" : "");
            if (!g_ring) off("data in story saves");
        } else
            saves::clean(saves_end - saves_bin);
    }
    letters_step(true);
    gfont_step(true);
    swap_step(true);
    copies_step(true);
    load_mods(mods);
    const int64_t in_at = now_ms();
    bool good = false, fresh = !g_book.known;
    // crash warning: a mod that stays "running" while the script ticks stand still, and then the game is gone
    char mod[48] = "", last_mod[48] = "";
    uint32_t nat = 0, tk = 0, last_tk = 0, seen_tk = ~0u;
    int stuck = 0;
    int64_t t = now_ms();
    Sound snd;
    g_out = 0;
    phone_doc("");
    int pose_in = 0, who_in = 0, cloth_in = 0, text_in = 0, shop_in = 0, glass_in = 0, rack_in = 0, rows_in = 0,
        radio_in = 0;
    uint64_t spots_done = 0;
    uint32_t tex_said = 0;
    int64_t tex_at = 0;
    const SoundIO io{[](size_t o, void *b, size_t n) { return prd(VM_RVA + (uint32_t)o, b, n); },
                     [](size_t o, const void *b, size_t n) { return pwr(g_base + VM_RVA + o, b, n); },
                     [](uint32_t f, const int16_t *b, uint32_t n) { return pwr(g_work + WK_PCM + f * 4, b, n * 4); },
                     [] { return u32_of(GAME_MS); }};
    for (int64_t slow = 0, alive_at = 0, timed = 0;; usleep(8000)) {
        const int64_t now = now_ms();
        if (now >= alive_at) {
            alive_at = now + 500;
            if (!alive(pid)) break;
            pump_log();
            if (tk == seen_tk && g_end != ending::CRASH) {
                if (ending::dump(DUMPS, g_began - 2, g_dump, g_told, &g_dump_at) == ending::CRASH)
                    g_end = ending::CRASH;
            } else if (tk != seen_tk && tk)
                g_moved = time(0);
            seen_tk = tk;
        }
        snd.step(io, now);
        hook_service();
        while (!snd.files.empty()) { // files for plugins, in the order asked
            const auto q = snd.files.front();
            snd.files.erase(snd.files.begin());
            std::string d;
            int r = -1;
            if (!Sound::mod_file(q.second, d)) {
                d.clear();
                logf("%s: file not found", q.second.c_str());
            }
            g_meanwhile = [&] { snd.step(io, now_ms()); };
            const int64_t t0 = now_ms();
            const bool ok = mail(OP_FILE, std::to_string(q.first), d, &r, 0) && !r;
            g_meanwhile = nullptr;
            if (!d.empty())
                logf("%s: %zu KB in %lld ms%s", q.second.c_str(), d.size() >> 10, (long long)(now_ms() - t0),
                     ok ? "" : ", not taken");
        }
        if (!good && now - in_at > 60000 && g_moved && time(0) - g_moved < 5) {
            good = true;
            std::string old;
            {
                std::lock_guard<std::mutex> l(g_mu);
                old = g_crash;
            }
            if (!old.empty()) {
                set_crash("");
                remove((g_dir + "/crash.txt").c_str());
                logf("this start works: the message about the crash before is taken away");
            }
        }
        if (fresh && now - in_at > 60000) {
            fresh = false;
            remove((g_dir + "/newgame.txt").c_str());
            logf("the new places hold");
        }
        if (now < slow) continue;
        slow = now + 100;
        take_save();
        own_save();
        send_choices();
        phone_events();
        if (now >= timed) {
            timed = now + 1000;
            meter::take([](size_t o, void *b, size_t n) { return prd(VM_RVA + (uint32_t)o, b, n); });
        }
        g_meanwhile = [&] { snd.step(io, now_ms()); };
        letters_step(false);
        gfont_step(false);
        swap_step(false);
        copies_step(false);
        g_meanwhile = nullptr;
        if (!pose_in && u32_of(SH(pose_want)) && !g_book.has("poses")) {
            pose_in = 2;
            logf("poses are off in this game version");
        }
        if (!pose_in && u32_of(SH(pose_want))) { // a mod holds a pose for the first time
            const uint32_t t = hook_target(SITE2);
            pose_in = 1;
            if (t || !hook_set(SITE2, VM_FK_ENTRY)) {
                pose_in = 2;
                logf("poses are off: the animation function is not as expected (%x)", t);
            } else {
                const uint32_t t3 = hook_target(SITE3);
                logf("poses are on (%s)", !t3 && hook_set(SITE3, VM_FIN_ENTRY) ? "both places" : "one place");
            }
        }
        if (!cloth_in && u32_of(SH(cloth_want))) {
            cloth_in = 1;
            logf(g_book.has("clothes that follow poses") && cloth_hook()
                     ? "clothes follow poses: on"
                     : "clothes follow poses: off, the game function is not as expected");
        }
        if (!text_in && u32_of(SH(text_want))) {
            const uint32_t in = g_book.has("own names") && text_hook() ? 1 : 2;
            text_in = 1;
            wr(SH(text_in), &in, 4);
            logf(in == 1 ? "own names: on" : "own names: off, the game function is not as expected");
        }
        if (!shop_in && u32_of(SH(shop_want))) {
            const uint32_t in = g_book.has("gun shop lists") && shop_hook() ? 1 : 2;
            shop_in = 1;
            wr(SH(shop_in), &in, 4);
            logf(in == 1 ? "gun shop lists: on" : "gun shop lists: off, the game functions are not as expected");
        }
        if (!rows_in && u32_of(SH(rows_want))) {
            const uint32_t in = g_book.has("rows in the Settings menu") && rows_hook() ? 1 : 2;
            rows_in = 1;
            wr(SH(rows_in), &in, 4);
            logf(in == 1 ? "rows in the Settings menu: on"
                         : "rows in the Settings menu: off, the game code is not as expected");
        }
        if (!radio_in && u32_of(SH(radio_want))) {
            const uint32_t in = g_book.has("radio stations") && !quiet_target() && quiet_set(true) ? 1 : 2;
            radio_in = 1;
            wr(SH(radio_in), &in, 4);
            logf(in == 1 ? "own radio stations: on" : "own radio stations: off, the game code is not as expected");
        }
        if (!rack_in && u32_of(SH(rack_want))) {
            const uint32_t in = g_book.has("store shelves") && rack_hook() ? 1 : 2;
            rack_in = 1;
            wr(SH(rack_in), &in, 4);
            logf(in == 1 ? "store shelves: on" : "store shelves: off, the game functions are not as expected");
        }
        if (!glass_in && u32_of(SH(glass_want))) {
            const uint32_t in = g_book.has("windows in a crash") && glass_hook() ? 1 : 2;
            glass_in = 1;
            wr(SH(glass_in), &in, 4);
            logf(in == 1 ? "windows in a crash: on"
                         : "windows in a crash: off, the game functions are not as expected");
        }
        for (size_t i = 0; i < sizeof SPOTS / sizeof *SPOTS; i++)
            if (const spot &s = SPOTS[i];
                !(spots_done >> i & 1) && (!i || strcmp(s.what, SPOTS[i - 1].what)) && u32_of(VM_RVA + s.want)) {
                const uint32_t in = g_book.has(s.what) && spots_in(s.what) ? 1 : 2;
                spots_done |= 1ull << i;
                wr(VM_RVA + s.in, &in, 4);
                logf(in == 1 ? "%s: on" : "%s: off, the game code is not as expected", s.what);
            }
        if (!who_in && u32_of(SH(spawn_want))) { // a mod wants to say who may appear
            uint32_t in = 0;
            who_in = 1;
            for (int i = 0; i < 3; i++)
                if (g_book.has("control of who appears") && !hook_target(WHO[i][0]) && hook_set(WHO[i][0], WHO[i][1]))
                    in |= 1u << i;
                else
                    logf("spawn control: the game function at %x is not as expected (%x)", WHO[i][0],
                         hook_target(WHO[i][0]));
            wr(SH(spawn_in), &in, 4);
            logf("spawn control is on for %s%s", in & 3 ? "people " : "", in & 4 ? "cars" : "");
        }
        if (prd(SH(now_mod), mod, sizeof mod) && prd(SH(ticks), &tk, 4)) {
            mod[47] = 0;
            if (mod[0] && tk == last_tk && !strcmp(mod, last_mod)) {
                stuck++;
                prd(SH(now_native), &nat, 4);
                if (stuck == 5 || stuck == 20) stuck_dump(mod, nat, stuck);
            } else if (tk)
                stuck = 0;
            if (tk) {
                last_tk = tk;
                strcpy(last_mod, mod);
            }
        }
        if (const uint32_t tn = u32_of(SH(tex_n)); tn != tex_said && now - tex_at > 5000) {
            tex_at = now;
            tex_said = tn;
            uint64_t by = 0;
            prd(SH(tex_bytes), &by, 8);
            logf("textures: %u reads, %llu KB, failed %u (%x), longest %u us", tn, (unsigned long long)by >> 10,
                 u32_of(SH(tex_bad)), u32_of(SH(tex_err)), u32_of(SH(tex_us)));
        }
        if (now_ms() - t > 60000) {
            t = now_ms();
            logf("status: %u ticks, last %u us, max %u us, memory %u KB of %u KB, stack free %u KB, errors %u, on %u, "
                 "poses %u used of %u (%u in the first step; own %u + %u by name, same body %u + %u by name; bones %u, "
                 "%u of %u), pictures %u, sprites %u, memory reads %u (longest wait %u us), replaced files used %u%s",
                 tk, u32_of(SH(last_us)), u32_of(SH(max_us)), u32_of(SH(heap_used)) >> 10,
                 ((WK_SIZE - WK_HEAP) >> 10) + u32_of(SH(more_n)) * 1024, u32_of(SH(stack_room)) >> 10,
                 u32_of(SH(faults)), u32_of(SH(on)), u32_of(SH(pose_hits)), u32_of(SH(pose_calls)),
                 u32_of(SH(pose_why)), u32_of(SH(pose_way)), u32_of(SH(pose_way) + 4), u32_of(SH(pose_way) + 8),
                 u32_of(SH(pose_way) + 12), u32_of(SH(pose_got)), u32_of(SH(pose_got) + 4),
                 u32_of(SH(pose_why) + 12) & 0xFFFF, u32_of(SH(pics)), u32_of(SH(sprites)), u32_of(SH(mem_n)),
                 u32_of(SH(mem_us)), u32_of(SH(vfs_used)), pose_note().c_str());
            for (auto &x : meter::lines(mods)) logf("%s", x.c_str());
        }
    }
    if (stuck >= 2) {
        g_at_work = last_mod;
        g_at_work.erase(std::min(g_at_work.find('/'), g_at_work.size()));
        logf("at the end %s was running (game command %x)", last_mod, nat);
    }
}
// crash or closed: said once, after the game is gone
static void game_over(pid_t was) {
    meter::clear();
    state("GTA VI is closed");
    std::string n;
    for (int i = 0; i < 40 && g_end != ending::CRASH; i++) {
        const int r = ending::dump(DUMPS, g_began - 2, g_dump, g_told, &g_dump_at);
        if (r != ending::NONE) g_end = r;
        const pid_t p = find_game();
        if (r == ending::BLIND || (p > 0 && p != was)) break;
        usleep(200000);
    }
    int on = 0;
    for (auto &m : scan_mods()) on += m.on;
    const ending::words w =
        ending::tell(g_end, g_dump, g_at_work, g_moved && g_end == ending::CRASH ? (int)(g_dump_at - g_moved) : -1, on);
    logf("%s", w.log.c_str());
    if (g_end == ending::CRASH) g_told = g_dump;
    if (!w.page.empty()) set_crash(w.page);
    if (!w.note.empty()) notify("%s", w.note.c_str());
}
// ---- home screen icon: by itself, once. payload/icon.cpp does it as a program of its own, the PS5's payload loader
// starts it
static void *icon_thread(void *) {
    const std::string added = g_dir + "/icon_added", tried = g_dir + "/icon_tried", res = g_dir + "/icon_result";
    std::string t;
    if (!access(added.c_str(), F_OK) || !access(tried.c_str(), F_OK))
        return 0; // one try only: a hanging installer must not come back at every start
    remove(res.c_str());
    if (FILE *f = fopen(tried.c_str(), "wb"))
        fclose(f);
    else
        return 0;
    if (!start_elf(iconelf, iconelf_end - iconelf)) {
        remove(tried.c_str());
        logf("icon: the payload loader does not answer, next time");
        return 0;
    }
    for (int i = 0; i < 180; i++) {
        sleep(1);
        if (read_file(res, t) && !t.empty()) break;
    }
    if (t == "yes")
        notify("🏖️ VISL added to home screen");
    else {
        logf("icon: %s, see icon.log", t == "no" ? "not added" : "the installer does not answer");
        notify("🏖️ Home screen icon not added");
    }
    return 0;
}
// NovoLokoLabs Core 1. A failed diagnostic write must not change normal error handling.
#include <errno.h>
#include <unistd.h>
static void boot_marker(const char *line) {
    const int saved = errno;
    const int fd = open("/data/visl-startup-021.log", O_CREAT | O_APPEND | O_WRONLY, 0644);
    if (fd >= 0) {
        size_t left = 0;
        while (line[left]) ++left;
        while (left) {
            ssize_t n = write(fd, line, left);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            line += n;
            left -= (size_t)n;
        }
        close(fd);
    }
    errno = saved;
}
static void boot_error(const char *step, int code) {
    const int saved = errno;
    char buf[144];
    snprintf(buf, sizeof(buf), "ERROR %s code=%d\n", step, code);
    boot_marker(buf);
    errno = saved;
}
__attribute__((constructor(101))) static void visl_startup_begin() {
    boot_marker("=== VISL 0.2.1 NovoLokoLabs Core 1 | early constructor ===\n");
}
static void boot_directory(const char *path, mode_t mode) {
    if (mkdir(path, mode) < 0 && errno != EEXIST) boot_error(path, errno);
}
static int g_visitors;
static void *web_visitor(void *c) {
    web_one((int)(intptr_t)c);
    __atomic_sub_fetch(&g_visitors, 1, __ATOMIC_RELAXED);
    return 0;
}
static void *web_thread(void *) { // rest mode kills listening sockets: open again when accept keeps failing
    boot_marker("web thread entered\n");
    bool started = false, reported = false;
    int s = -1, bad = 0;
    for (;;) {
        if (s < 0 && (s = web_open()) < 0) {
            if (!reported) boot_marker("ERROR web_open failed, retrying\n");
            reported = true;
            sleep(2);
            continue;
        }
        if (!started) boot_marker("web listener open\n");
        started = true;
        int c = accept(s, 0, 0);
        if (c >= 0) {
            bad = 0;
            pthread_t t;
            if (__atomic_add_fetch(&g_visitors, 1, __ATOMIC_RELAXED) > 48 ||
                pthread_create(&t, 0, web_visitor, (void *)(intptr_t)c)) {
                __atomic_sub_fetch(&g_visitors, 1, __ATOMIC_RELAXED);
                close(c);
            } else
                pthread_detach(t);
        } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            if (++bad > 30) {
                close(s);
                s = -1;
                bad = 0;
            }
            usleep(100000);
        }
    }
}
extern "C" int mbedtls_hardware_poll(void *, unsigned char *o, size_t n,
                                     size_t *got) { // chance for the secure connection
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return -1;
    *got = fread(o, 1, n, f);
    fclose(f);
    return *got == n ? 0 : -1;
}
int main() {
    boot_marker("main entered\n");
    signal(SIGPIPE, SIG_IGN);
    boot_marker("checking instance lock\n");
    int lock = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(WEB_PORT + 1);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (lock < 0 || bind(lock, (sockaddr *)&a, sizeof a)) {
        boot_error(lock < 0 ? "lock socket" : "lock bind", errno);
        if (lock >= 0) close(lock);
        notify("VISL NovoLokoLabs Core 1: cannot acquire instance lock. See startup log.");
        return 1;
    }
    boot_marker("lock acquired, preparing folders\n");
    if (access(g_dir.c_str(), F_OK) && !access("/data/vi-loader", F_OK)) rename("/data/vi-loader", g_dir.c_str());
    boot_directory(g_dir.c_str(), 0777);
    boot_directory((g_dir + "/mods").c_str(), 0777);
    boot_directory((g_dir + "/lib").c_str(), 0777);
    boot_directory((g_dir + "/fixes").c_str(), 0777);
    chmod((g_dir + "/fixes").c_str(), 0777);
    boot_directory((g_dir + "/saves").c_str(), 0777);
    chmod(g_dir.c_str(), 0777);
    chmod((g_dir + "/mods").c_str(), 0777);
    chmod((g_dir + "/lib").c_str(), 0777);
    boot_marker("folder setup returned\n");
    syscall(SYS_thr_set_name, -1, "visl.elf");
    g_log = fopen((g_dir + "/payload.log").c_str(), "w");
    if (g_log) boot_marker("payload.log opened\n");
    else boot_error("payload.log", errno);
    title_installed();
    boot_marker("title check returned\n");
    logf("VISL 0.2.1, firmware %08x, game %s %s", kernel_get_fw_version(), title(), game_version().c_str());
    boot_marker("loading configuration\n");
    own_fixes(); // before anything reads them
    community::game_open = [] { return find_game() > 0; };
    community::say = [](const char *t) { logf("%s", t); };
    load_enabled();
    load_crash();
    load_fixes();
    {
        std::lock_guard<std::mutex> l(g_mu);
        sets::load();
    }
    pthread_t t;
    boot_marker("configuration loaded, creating web thread\n");
    int web_rc = pthread_create(&t, 0, web_thread, 0);
    if (web_rc) {
        boot_error("web thread", web_rc);
        notify("VISL NovoLokoLabs Core 1: web thread failed.");
        return 1;
    }
    boot_marker("scanning mods\n");
    {
        int n = 0;
        for (auto &m : scan_mods()) n += m.on;
        boot_marker("mod scan returned, requesting notification\n");
        if (n)
            notify("VISL 0.2.1 NovoLokoLabs Core 1, %d mod%s on", n, n == 1 ? "" : "s");
        else
            notify("VISL 0.2.1 NovoLokoLabs Core 1, no mods on");
    }
    boot_marker("notification call returned\n");
    if (!pthread_create(&t, 0, icon_thread, 0)) pthread_detach(t);
    if (!pthread_create(&t, 0, phone_thread, 0)) pthread_detach(t);
    if (find_game() <= 0) g_cp.closed_at = now_ms();
    if (!pthread_create(&t, 0, copies_thread, 0)) pthread_detach(t);
    boot_marker("entering game wait loop\n");
    for (;;) {
        state("Waiting for GTA VI");
        phone_wish();
        pid_t p = find_game();
        g_phone_game = p > 0;
        if (p > 0) {
            g_cp.on = true;
            g_began = time(0);
            g_moved = g_dump_at = 0;
            g_end = ending::NONE;
            g_dump.clear();
            g_at_work.clear();
            game_session(p);
            game_over(p);
            while (find_game() == p) sleep(1);
            g_cp.closed_at = now_ms();
            g_cp.on = false;
        }
        sleep(1);
    }
}
