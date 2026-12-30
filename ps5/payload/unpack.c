/* VISL: the unpacker in front of the packed payload. No system calls, no libraries: LZMA (raw, lc 3 lp 0 pb 2) -> x86
   filter back -> the ELF laid out in the memory behind this block -> its relocations -> its entry point. pack.py fills
   in HEAD. */
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
struct head {
    u32 magic, packed_at, packed_n, elf_n, image_at, image_n, work_at, ok;
};
extern struct head HEAD __attribute__((visibility("hidden")));
#include "lz.h"
static void unx86(u8 *b, u32 n) { /* calls and jumps back to relative (liblzma's x86 filter) */
    static const u8 ok[8] = {1, 1, 1, 0, 1, 0, 0, 0}, num[8] = {0, 1, 2, 2, 3, 3, 3, 3};
    if (n < 5) return;
    u32 mask = 0, prev = (u32)-5, lim = n - 5, p = 0;
#define EDGE(x) ((x) == 0 || (x) == 0xFF)
    while (p <= lim) {
        if (b[p] != 0xE8 && b[p] != 0xE9) {
            p++;
            continue;
        }
        const u32 off = p - prev;
        prev = p;
        if (off > 5)
            mask = 0;
        else
            for (u32 i = 0; i < off; i++) {
                mask &= 0x77;
                mask <<= 1;
            }
        if (EDGE(b[p + 4]) && ok[mask >> 1 & 7] && (mask >> 1) < 0x10) {
            u32 s = (u32)b[p + 4] << 24 | (u32)b[p + 3] << 16 | (u32)b[p + 2] << 8 | b[p + 1], d;
            for (;;) {
                d = s - (p + 5);
                if (!mask) break;
                const u32 i = num[mask >> 1];
                const u8 t = (u8)(d >> (24 - i * 8));
                if (!EDGE(t)) break;
                s = d ^ ((1u << (32 - i * 8)) - 1);
            }
            b[p + 4] = (u8) ~((d >> 24 & 1) - 1);
            b[p + 3] = d >> 16;
            b[p + 2] = d >> 8;
            b[p + 1] = d;
            p += 5;
            mask = 0;
        } else {
            p++;
            mask |= 1;
            if (EDGE(b[p + 3])) mask |= 0x10;
        }
    }
}
struct eh {
    u8 id[16];
    u16 type, mach;
    u32 ver;
    u64 entry, phoff, shoff;
    u32 fl;
    u16 eh, phsz, phn;
};
struct ph {
    u32 type, fl;
    u64 off, va, pa, fsz, msz, al;
};
struct rela {
    u64 off, info, add;
};
__attribute__((used)) static void *unpack(void) {
    u8 *me = (u8 *)&HEAD;
    u8 *elf = me + HEAD.work_at, *img = me + HEAD.image_at;
    if (HEAD.magic != 0x4C534956u) return 0;
    if (!unlzma(me + HEAD.packed_at, elf, HEAD.elf_n, (struct probs *)(elf + (HEAD.elf_n + 63 & ~63u)))) return 0;
    unx86(elf, HEAD.elf_n);
    const struct eh *e = (struct eh *)elf;
    const struct ph *h = (struct ph *)(elf + e->phoff);
    const struct rela *r = 0;
    u64 rn = 0;
    for (int i = 0; i < e->phn; i++)
        if (h[i].type == 1) {
            u8 *d = img + h[i].va, *s = elf + h[i].off;
            for (u64 k = 0; k < h[i].fsz; k++) ((volatile u8 *)d)[k] = s[k];
        }
    r = (struct rela *)(elf + *(u32 *)(me + 32));
    rn = *(u32 *)(me + 36);
    for (u64 i = 0; i < rn; i++)
        if ((u32)r[i].info == 8) *(u64 *)(img + r[i].off) = (u64)img + r[i].add;
    u8 *go = img + e->entry; /* before the work memory is wiped */
    for (u64 k = 0, n = HEAD.elf_n + 64 + sizeof(struct probs); k < n; k++) ((volatile u8 *)elf)[k] = 0;
    HEAD.ok = 1;
    return go;
}
__asm__(".intel_syntax noprefix\n.section .text.first,\"ax\"\n.globl first\nfirst: push rdi\n call unpack\n pop rdi\n "
        "test rax,rax\n jz 1f\n jmp rax\n1: ret\n"
        ".section .head,\"aw\"\n.balign 16\n.globl HEAD\n.hidden HEAD\nHEAD: .zero 48\n.att_syntax\n");
