# build.py: core.cpp + prelude + Luau VM -> build/image.bin (flat, linked at RVA 0xF000000) + relocation list + build/image.h
import os, re, struct, subprocess, glob, sys
from concurrent.futures import ThreadPoolExecutor

os.chdir(os.path.dirname(os.path.abspath(__file__)))
EMU = sys.argv[1:] == ["emu"]
SHIFT = sys.argv[1:] == ["shift"]
OUT = "build/emu" if EMU else "build/shift" if SHIFT else "build/ps5"
SRC = "src"  # emu = same code without AVX, for test/uni.py
W = os.environ["PS5_PAYLOAD_SDK"].replace("\\", "/")
L = "../third/luau"
B = [
    "-target",
    "x86_64-sie-ps5",
    "-isysroot",
    W,
    "-isystem",
    W + "/target/include/c++/v1",
    "-isystem",
    W + "/target/include",
    "-I" + L + "/VM/include",
    "-I" + L + "/Common/include",
    "-I" + L + "/VM/src",
    "-I../third/vise/sdk/include",
]
F = (
    "-O2 -DNDEBUG -DLUA_USE_LONGJMP=1 -fPIE -fvisibility=hidden -fno-stack-protector -fno-plt -ffunction-sections -fdata-sections -mno-red-zone -march=%s -w"
    % ("x86-64-v2" if EMU else "znver2")
).split()
X = "-std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics".split()


def run(*a):
    r = subprocess.run(a, capture_output=True, text=True)
    if r.returncode:
        sys.exit(" ".join(a[-4:]) + "\n" + (r.stderr + r.stdout)[:3000])
    return r.stdout


os.makedirs(OUT, exist_ok=True)
jobs = []
objs = []
if SHIFT:  # the same core with every place of the game moved by its own amount: where the two images differ is where a place stands (tools/sites.py)
    sys.path.insert(0, "../tools")
    import places, shutil

    SRC = OUT + "/src"
    shutil.rmtree(SRC, ignore_errors=True)
    shutil.copytree("src", SRC)
    os.path.exists("build/ps5/core.o")
    for o in glob.glob("build/ps5/*.o"):
        if os.path.basename(o)[:-2] not in ("core", "mini", "imp", "prelude_bc", "data") and not os.path.exists(
            OUT + "/" + os.path.basename(o)
        ):
            shutil.copy(o, OUT)
    for f in os.listdir(SRC):
        s = open(SRC + "/" + f, encoding="utf-8", newline="").read()
        open(SRC + "/" + f, "w", encoding="utf-8", newline="").write(places.moved(s, f))
for f in glob.glob(L + "/VM/src/*.cpp") + glob.glob(L + "/Common/src/*.cpp"):
    if "luajitinliner" in f:
        continue
    o = OUT + "/" + os.path.basename(f)[:-4] + ".o"
    objs.append(o)
    hot = os.path.basename(f) in (
        "lvmexecute.cpp",
        "lgc.cpp",
        "ltable.cpp",
        "lvmutils.cpp",
        "lstring.cpp",
        "ldo.cpp",
        "lgcdebug.cpp",
    )  # the rest is small instead of fast
    if not os.path.exists(o):
        jobs.append(
            (
                "clang++",
                *B,
                *(
                    F
                    if hot
                    else [
                        "-Os"
                        if x == "-O2" and os.path.basename(f) in ("lapi.cpp", "lbuiltins.cpp", "lbuflib.cpp")
                        else "-Oz"
                        if x == "-O2"
                        else x
                        for x in F
                    ]
                ),
                *X,
                "-c",
                f,
                "-o",
                o,
            )
        )
jobs += [
    ("clang++", *B, *F, *X, "-c", SRC + "/core.cpp", "-o", OUT + "/core.o"),
    (
        "clang",
        "-target",
        "x86_64-sie-ps5",
        *F,
        "-fno-builtin",
        "-ffreestanding",
        "-c",
        "src/mini.c",
        "-o",
        OUT + "/mini.o",
    ),
    ("clang", "-target", "x86_64-sie-ps5", "-c", SRC + "/imp.S", "-o", OUT + "/imp.o"),
    ("clang", "-target", "x86_64-sie-ps5", *F, "-c", "build/prelude_bc.c", "-o", OUT + "/prelude_bc.o"),
    ("clang", "-target", "x86_64-sie-ps5", *B, *F, "-c", "src/data.c", "-o", OUT + "/data.o"),
]
DATA_C = '#include "shared.h"\n__attribute__((section(".shared"),used,aligned(4096))) struct vm_shared vm_shared_mem = { 0 };\n'
if not os.path.exists("src/data.c") or open("src/data.c").read() != DATA_C:
    open("src/data.c", "w", newline="\n").write(DATA_C)  # two builds run at once in all.sh
with ThreadPoolExecutor(8) as p:
    list(p.map(lambda j: run(*j), jobs))
objs += [OUT + "/%s.o" % n for n in ("core", "mini", "imp", "prelude_bc", "data")]
IMP = int(open("build/imp_off.txt").read())
run(
    "ld.lld.exe" if os.name == "nt" else "ld.lld", "-m", "elf_x86_64",
    "-pie",
    "--no-dynamic-linker",
    "-Bsymbolic",
    "--gc-sections",
    "-z",
    "norelro",
    "-z",
    "notext",
    "-T",
    SRC + "/link.ld",
    "--defsym=vm_imp=vm_shared_mem+%d" % IMP,
    "--defsym=vm_max="
    + ("0x98000" if EMU else re.search(r"define VM_SIZE\s+(0x\w+?)u", open("src/shared.h").read())[1]),
    "-o",
    OUT + "/image.elf",
    *objs,
)
e = open(OUT + "/image.elf", "rb").read()
BASE = 0xF000000
(ph,) = struct.unpack_from("<Q", e, 32)
(n,) = struct.unpack_from("<H", e, 56)
hi = 0
segs = []
for i in range(n):
    t, fl, o, v, pa, fs, ms, al = struct.unpack_from("<IIQQQQQQ", e, ph + 56 * i)
    if t == 1 and ms:
        segs.append((o, v, fs, ms))
        hi = max(hi, v + ms)
img = bytearray(hi - BASE)
for o, v, fs, ms in segs:
    img[v - BASE : v - BASE + fs] = e[o : o + fs]
rel = []
for l in run("llvm-readelf", "-r", "-W", OUT + "/image.elf").splitlines():
    m = re.match(r"^([0-9a-f]{8,16})\s+[0-9a-f]+\s+(R_X86_64_\w+)\s+(\S+)", l)
    if not m:
        continue
    if m[2] != "R_X86_64_RELATIVE":
        sys.exit("unexpected relocation: " + l)
    a = int(m[1], 16)
    rel.append(a)
    struct.pack_into("<Q", img, a - BASE, int(m[3], 16))
sym = {}
for l in run("llvm-nm", OUT + "/image.elf").splitlines():
    p = l.split()
    if len(p) == 3:
        sym[p[2]] = int(p[0], 16)
img = img[: sym["vm_end"] - BASE]
assert not rel or max(rel) < sym["vm_end"]
print("startup functions:", (sym["__init_end"] - sym["__init_start"]) // 8)
assert sym["__init_end"] > sym["__init_start"]
open(OUT + "/image.bin", "wb").write(img)
open(OUT + "/reloc.bin", "wb").write(struct.pack("<%dI" % len(rel), *[a - BASE for a in rel]))
open(OUT + "/image.h", "w").write(
    "#define IMG_SZ %#x\n#define IMG_RELN %d\n#define VM_ENTRY %#x\n#define VM_TICK %#x\n#define VM_FK_ENTRY %#x\n#define VM_FIN_ENTRY %#x\n#define VM_CLOTH_ENTRY %#x\n#define VM_TEXT_ENTRY %#x\n#define VM_SHARED %#x\n#define VM_PED1_ENTRY %#x\n#define VM_PED2_ENTRY %#x\n#define VM_VEH_ENTRY %#x\n#define VM_LIST_ENTRY %#x\n#define VM_BLOCK_ENTRY %#x\n#define VM_GHIT_ENTRY %#x\n#define VM_GMAY_ENTRY %#x\n#define VM_GPIECE_ENTRY %#x\n#define VM_QUIET_ENTRY %#x\n#define VM_ROWS_ENTRY %#x\n#define VM_RACK1_ENTRY %#x\n#define VM_RACK2_ENTRY %#x\n#define VM_RACK3_ENTRY %#x\n#define VM_RACK4_ENTRY %#x\n#define VM_MEM_GO %#x\n#define VM_EXPORTS %#x\n"
    % (
        len(img),
        len(rel),
        sym["vm_entry"],
        sym["vm_tick"],
        sym["vm_fk_entry"],
        sym["vm_fin_entry"],
        sym["vm_cloth_entry"],
        sym["vm_text_entry"],
        sym["vm_shared_mem"],
        sym["vm_ped1_entry"],
        sym["vm_ped2_entry"],
        sym["vm_veh_entry"],
        sym["vm_list_entry"],
        sym["vm_block_entry"],
        sym["vm_ghit_entry"],
        sym["vm_gmay_entry"],
        sym["vm_gpiece_entry"],
        sym["vm_quiet_entry"],
        sym["vm_rows_entry"],
        *[sym["vm_rack%d_entry" % i] for i in (1, 2, 3, 4)],
        sym["vm_mem_go"],
        sym["vm_exports"],
    )
)
SPOTS = [
    "pimg",
    "psize",
    "pthere",
    "bend",
    "thrown",
    "plist",
    "route",
    "mevt",
    "mevt2",
    "mevt3",
    "sell1",
    "sell2",
    "sell3",
    "sell4",
    "sell5",
    "sell6",
    "pay1",
    "pay2",
    "buy",
    "buy2",
    "buy3",
    "mfill",
    "mtick",
    "mshow",
    "field",
    "hsave",
    "hauto",
    "hpause",
]  # entries of the places in payload/spots.hpp
open(OUT + "/image.h", "a").write(
    "".join("#define VM_%s_ENTRY %#x\n" % (n.upper(), sym["vm_%s_entry" % n]) for n in SPOTS)
)
print(
    "image %d KB, %d relocations, entry %#x, tick %#x, shared %#x, init %#x..%#x"
    % (
        len(img) >> 10,
        len(rel),
        sym["vm_entry"],
        sym["vm_tick"],
        sym["vm_shared_mem"],
        sym["__init_start"],
        sym["__init_end"],
    )
)
