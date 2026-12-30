# pack.py in.elf out.elf: the payload packed with LZMA behind a 2 KB unpacker (payload/unpack.c); one segment, no libraries
import lzma, struct, subprocess, sys, os

os.chdir(os.path.dirname(os.path.abspath(__file__)))
src, dst = sys.argv[1], sys.argv[2]


def run(*a):
    r = subprocess.run(a, capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr[:3000])
    return r.stdout


open("build/unpack.ld", "w").write(
    "SECTIONS { . = 0; .all : { *(.text.first) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) . = ALIGN(16); *(.head) } /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) } }"
)
run(
    "clang",
    "-target",
    "x86_64-sie-ps5",
    "-Os",
    "-march=x86-64",
    "-fPIC",
    "-ffreestanding",
    "-fno-stack-protector",
    "-fno-builtin",
    "-mno-avx",
    "-fvisibility=hidden",
    "-c",
    "payload/unpack.c",
    "-o",
    "build/unpack.o",
)
run("ld.lld.exe", "-shared", "-Bsymbolic", "-T", "build/unpack.ld", "-o", "build/unpack.elf", "build/unpack.o")
assert not [l for l in run("llvm-readelf", "-r", "-W", "build/unpack.elf").splitlines() if "R_X86" in l], (
    "the unpacker must not need relocations"
)
run("llvm-objcopy", "-O", "binary", "-j", ".all", "build/unpack.elf", "build/unpack.bin")
stub = bytearray(open("build/unpack.bin", "rb").read())
sym = {
    l.split()[2]: int(l.split()[0], 16) for l in run("llvm-nm", "build/unpack.elf").splitlines() if len(l.split()) == 3
}
A = sym["first"]
H = sym["HEAD"] - A
b = bytearray(open(src, "rb").read())
(po,) = struct.unpack_from("<Q", b, 32)
(so,) = struct.unpack_from("<Q", b, 40)
(pn,) = struct.unpack_from("<H", b, 56)
ss, sn = struct.unpack_from("<HH", b, 58)
seg = [struct.unpack_from("<IIQQQQQQ", b, po + 56 * i) for i in range(pn)]
hi = max(v + m for t, f, o, v, p, z, m, a in seg if t == 1)
rl = [struct.unpack_from("<IIQQQQIIQQ", b, so + ss * i) for i in range(sn)]
rl = [x for x in rl if x[1] == 4]
assert len(rl) == 1, rl
ro, rn = rl[0][4], rl[0][5] // 24
last = max([o + z for t, f, o, v, p, z, m, a in seg if t == 1] + [ro + rn * 24])
b = b[:last]
struct.pack_into("<Q", b, 40, 0)
struct.pack_into("<HH", b, 60, 0, 0)  # no section list
f = [
    {"id": lzma.FILTER_X86},
    {"id": lzma.FILTER_LZMA1, "dict_size": 1 << 22, "lc": 3, "lp": 0, "pb": 2, "preset": 9 | lzma.PRESET_EXTREME},
]
z = lzma.compress(bytes(b), lzma.FORMAT_RAW, filters=f)
al = lambda x: (x + 0x3FFF) & ~0x3FFF
base = 0x4000
pat = len(stub)
end = pat + len(z)
img = al(end)
work = al(img + hi)
total = al(work + len(b) + 64 + 40000)
struct.pack_into("<8I2I", stub, H, 0x4C534956, pat - H, len(z), len(b), img - H, hi, work - H, 0, ro, rn)
blob = bytes(stub) + z
# the ELF loader takes the file's length from the section list (e_shoff + e_shnum*64): without one it overruns its memory and dies, so one empty section stands at the very end
blob += bytes(-len(blob) % 16)
shoff = base + len(blob)
eh = b"\x7fELF\x02\x01\x01" + bytes(9) + struct.pack("<HHIQQQIHHHHHH", 3, 62, 1, 0, 64, shoff, 0, 64, 56, 1, 64, 1, 0)
open(dst, "wb").write(
    (eh + struct.pack("<IIQQQQQQ", 1, 7, base, 0, 0, len(blob), total, 0x4000)).ljust(base, b"\0") + blob + bytes(64)
)
print(
    "packed %d KB -> %d KB (unpacker %d B), memory %d KB"
    % (os.path.getsize(src) >> 10, os.path.getsize(dst) >> 10, len(stub), total >> 10)
)
