# sites.py: build/ps5/sites.bin { u32 where in the image, u32 the place } for every place of the game inside the core, from two builds
import sys, os, struct, collections

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import places as P

os.chdir(P.R)
a = open("build/ps5/image.bin", "rb").read()
b = open("build/shift/image.bin", "rb").read()
C = P.core()
D = {P.delta(i): v for i, v in enumerate(C)}
if len(a) != len(b):
    sys.exit("the two images are not alike: %d and %d bytes" % (len(a), len(b)))
out = []
bad = []
i = 0
while i < len(a):
    if a[i] == b[i]:
        i += 1
        continue
    for s in (i, i - 1, i - 2, i - 3):  # the lowest byte (12 bits) never changes
        d = (struct.unpack_from("<I", b, s)[0] - struct.unpack_from("<I", a, s)[0]) & 0xFFFFFFFF
        if d in D:
            out.append((s, D[d]))
            i = s + 4
            break
    else:
        bad.append(i)
        i += 8
print(
    "%d spots with %d of %d places" % (len(out), len({p for _, p in out}), len(C)),
    "| NOT understood: %s" % [hex(x) for x in bad[:12]] if bad else "| all understood",
)
if bad:
    sys.exit(1)
# which function needs which place: direct calls and addresses taken, from the instructions
import subprocess, bisect, re, capstone as cs

BIN = ""
f = sorted(
    (int(l[0], 16), int(l[1], 16), l[3])
    for l in (
        x.split()
        for x in subprocess.run(
            [BIN + "llvm-nm", "-S", "--defined-only", "build/ps5/image.elf"], capture_output=True, text=True
        ).stdout.split("\n")
    )
    if len(l) == 4 and l[2] in "tT"
)
z = [
    (int(l[0], 16), l[2])
    for l in (
        x.split()
        for x in subprocess.run(
            [BIN + "llvm-nm", "--defined-only", "build/ps5/image.elf"], capture_output=True, text=True
        ).stdout.split("\n")
    )
    if len(l) == 3 and l[1] in "tT"
]
B0 = 0xF000000
S = [x[0] for x in f]
md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_64)
md.skipdata = True


def at(a):
    i = bisect.bisect(S, a) - 1
    return i if i >= 0 and a < S[i] + max(f[i][1], 1) else None


need = collections.defaultdict(set)
go = collections.defaultdict(set)
for s, p in out:
    i = at(B0 + s)
    if i is not None:
        need[i].add(p)
    else:
        need["data" if s >= 0x60000 else "asm"].add(p)
for i, (s, n, name) in enumerate(f):
    for x in md.disasm(a[s - B0 : s - B0 + n], s):
        m = re.search(r"0x[0-9a-f]+$", x.op_str) if x.mnemonic[0] == "j" or x.mnemonic == "call" else None
        q = int(m[0], 16) if m else None
        if q is None and "rip" in x.op_str:
            m = re.search(r"rip ([+-]) (0x[0-9a-f]+|\d+)", x.op_str)
            q = x.address + x.size + (int(m[2], 0) if m[1] == "+" else -int(m[2], 0)) if m else None
            q = q if q in S else None
        if q is not None and at(q) not in (None, i):
            go[i].add(at(q))


def reach(i, stop=()):
    seen = {i}
    w = [i]
    r = set()
    while w:
        k = w.pop()
        r |= need[k]
        for j in go[k]:
            if j not in seen and f[j][2] not in stop:
                seen.add(j)
                w.append(j)
    return r


rel = struct.unpack("<%dI" % (os.path.getsize("build/ps5/reloc.bin") // 4), open("build/ps5/reloc.bin", "rb").read())
L = {}
for r in rel:
    v = struct.unpack_from("<Q", a, r)[0]
    i = at(v)
    if (
        i is not None
        and v == S[i]
        and re.match(r"_ZL\d+(l_|h_|visl_|own_)", f[i][2])
        or i is not None
        and v == S[i]
        and f[i][2].startswith("visl_")
    ):
        L.setdefault(i, []).append(r)
use = collections.defaultdict(set)
rows = []
for i, rr in L.items():
    for p in reach(i):
        use[p].add(f[i][2])
        rows += [(p, r) for r in rr]
core_ = {
    n: sorted(reach(i))
    for i, (_, _, n) in enumerate(f)
    if n
    in (
        "vm_tick",
        "vm_entry",
        "vm_fk",
        "vm_fin",
        "vm_cloth",
        "vm_text",
        "vm_spawn",
        "vm_mem_go",
        "vm_tex_go",
        "vm_tex_swap",
        "vm_abort",
    )
}
if "-v" in sys.argv:
    for n, p in core_.items():
        print(n, " ".join("%X" % x for x in p))
    for k in ("data", "asm"):
        print(k, " ".join("%X" % x for x in sorted(need[k])))
    seen = set().union(*core_.values(), *[reach(i) for i in L])
    print(
        "in no list:",
        " ".join(
            "%X(%s)" % (p, "/".join(f[i][2] for i in need if i not in ("data", "asm") and p in need[i]))
            for p in sorted({p for _, p in out} - seen)
        ),
    )
rows = sorted(set(rows))
gone = [s for s, n in z if n.endswith("l_goneP9lua_State")]
print("%d script functions depend on places, %d rows" % (len(L), len(rows)))
tick = core_["vm_tick"] + [p for p in need["asm"]]
open("build/ps5/sites.bin", "wb").write(
    struct.pack("<IIII", len(out), len(rows), len(set(tick)), gone[0] if gone else 0)
    + b"".join(struct.pack("<II", *x) for x in out)
    + b"".join(struct.pack("<II", *x) for x in rows)
    + struct.pack("<%dI" % len(set(tick)), *sorted(set(tick)))
)
