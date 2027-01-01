# build_payload.py: build/visl.elf (needs `python build.py` first)
import os, re, sys, subprocess, glob, struct
from concurrent.futures import ThreadPoolExecutor

os.chdir(os.path.dirname(os.path.abspath(__file__)))
W = os.environ["PS5_PAYLOAD_SDK"].replace("\\", "/")
CRT1 = os.environ.get("VISL_CRT1") or W + "/target/lib/crt1.o"
L = "../third/luau"
os.environ["PS5_PAYLOAD_SDK"] = W.replace("/", "\\")
os.environ["PATH"] += ";" + W.replace("/", "\\") + "\\win"


def run(*a):
    r = subprocess.run(a, capture_output=True, text=True)
    if r.returncode:
        sys.exit(" ".join(a)[:300] + "\n" + (r.stderr + r.stdout)[:4000])
    return r.stderr


inc = [
    "-I" + L + x for x in ("/Common/include", "/Compiler/include", "/Compiler/src", "/Ast/include", "/Bytecode/include")
] + ["-I../third/vise/sdk/include"]
T = [
    "-target",
    "x86_64-sie-ps5",
    "-isysroot",
    W,
    "-isystem",
    W + "/target/include/c++/v1",
    "-isystem",
    W + "/target/include",
]
F = "-Os -DNDEBUG -fPIC -march=znver2 -ffunction-sections -fdata-sections -fexceptions -frtti -fno-stack-protector -fno-plt -femulated-tls -w".split()
os.makedirs("build/comp", exist_ok=True)
objs = []
jobs = []
TLS = ["-DMBEDTLS_CONFIG_FILE=<tls_config.h>", "-Ipayload", "-I../third/mbedtls/include"]
o = bytearray()  # small fixes and settings lists for mods of the Community tab, they come with VISL
for p in sorted(glob.glob("../fixes/public/*")):
    t = open(p, "rb").read().replace(b"\r", b"")
    o += os.path.basename(p).encode() + b"\0%d\0" % len(t) + t
open("build/own_fixes.c", "w").write(
    "extern const char visl_own_fixes[]; extern const unsigned visl_own_fixes_len; const unsigned visl_own_fixes_len=%d; const char visl_own_fixes[]={%s,0};\n"
    % (len(o), ",".join(str(x if x < 128 else x - 256) for x in o))
)
h = open("payload/page.html", "rb").read().replace(b"\r", b"")
open("build/page.c", "w").write(
    "".join(
        "extern const unsigned %s_len; extern const char %s[]; const unsigned %s_len=%d; const char %s[]={%s,0};\n"
        % (n, n, n, len(h), n, ",".join(str(x if x < 128 else x - 256) for x in h))
        for n, h in (("g_page", h), ("g_font", open("payload/inter.woff2", "rb").read()))
    )
)
for f in sum((glob.glob(L + d + "/src/*.cpp") for d in ("/Common", "/Compiler", "/Ast", "/Bytecode")), []):
    o = "build/comp/x_" + os.path.basename(f)[:-4] + ".o"
    objs.append(o)
    if not os.path.exists(o):
        jobs.append(("clang++", *T, *["-Oz" if x == "-Os" else x for x in F], "-std=c++17", *inc, "-c", f, "-o", o))
run("clang", "-target", "x86_64-unknown-elf", "-c", "payload/stub.S", "-o", "build/ps5/stub.o")
run("llvm-objcopy", "-O", "binary", "-j", ".text", "build/ps5/stub.o", "build/ps5/stub.bin")
run(
    "clang",
    "-target",
    "x86_64-unknown-elf",
    "-Os",
    "-fPIC",
    "-ffreestanding",
    "-fno-stack-protector",
    "-mno-red-zone",
    "-fno-jump-tables",
    "-fcf-protection=none",
    "-c",
    "payload/bigmap.c",
    "-o",
    "build/ps5/bigmap.o",
)
run("llvm-objcopy", "-O", "binary", "-j", ".text", "build/ps5/bigmap.o", "build/ps5/bigmap.bin")
assert (
    "R_X86" not in run("llvm-readelf", "-r", "build/ps5/bigmap.o").replace(".rela.eh_frame", "").split(".rela.text")[-1]
    if ".rela.text" in run("llvm-readelf", "-r", "build/ps5/bigmap.o")
    else True
)
run("clang", "-target", "x86_64-unknown-elf", "-c", "payload/saves.S", "-o", "build/ps5/saves.o")
run("llvm-objcopy", "-O", "binary", "-j", ".text", "build/ps5/saves.o", "build/ps5/saves.bin")
K = "../third/vise/scripts/lib/"
ks = (
    [
        "lib/visl_more.luau",
        "lib/visl_world.luau",
        "lib/visl_deep.luau",
        "lib/visl_phone.luau",
        "lib/visl_look.luau",
        "lib/visl_cars.luau",
        "lib/property_services.luau",
        "lib/garage_shutters.luau",
        "lib/bike_registry.luau",
        "lib/visl_shop.luau",
        "lib/visl_story.luau",
        "lib/visl_radio.luau",
        "lib/visl_rows.luau",
        "lib/visl_save.luau",
        "lib/visl_guns.luau",
        "lib/visl_kits.luau",
        "lib/visl_draw.luau",
        "lib/visl_vh.luau",
        "build/visl_names.luau",
    ]
    + [f for f in sorted(glob.glob(K + "*.luau")) if "vise_test" not in f]
    + [K + "ui_kit_atlas.png"]
)
k = "struct Packed { const char *name; const unsigned char *data; unsigned len; };\n"
sys.path.insert(0, ".")
from slim import slim as less
from kitfix import fix


def slim(f):  # source without comments; the font picture as packed points
    if f.endswith("visl_names.luau"):
        return open(f, "rb").read()  # bytes, not words
    if not f.endswith(".png"):
        return less(fix(f, open(f, "rb").read()))
    import lzma
    from PIL import Image

    im = Image.open(f).convert("RGBA")
    return struct.pack("<II", *im.size) + lzma.compress(
        im.tobytes(),
        lzma.FORMAT_RAW,
        filters=[
            {
                "id": lzma.FILTER_LZMA1,
                "dict_size": 1 << 23,
                "lc": 3,
                "lp": 0,
                "pb": 2,
                "preset": 9 | lzma.PRESET_EXTREME,
            }
        ],
    )


for i, f in enumerate(ks):
    d = slim(f)
    (open("build/atlas.bin", "wb").write(d) if f.endswith(".png") else 0)
    k += "static const unsigned char d%d[]={%s};\n" % (i, ",".join(map(str, d)))
import kitfix

assert set(kitfix.FIX) <= kitfix.DONE, ("kit changes left out", set(kitfix.FIX) - kitfix.DONE)
k += (
    "extern const struct Packed g_kit[]; extern const unsigned g_kit_n; const struct Packed g_kit[]={%s}; const unsigned g_kit_n=%d;\n"
    % (
        ",".join(
            '{"lib/%s",d%d,sizeof d%d}'
            % ((os.path.basename(f) if f.endswith(".png") else os.path.basename(f)[:-5]), i, i)
            for i, f in enumerate(ks)
        ),
        len(ks),
    )
)
open("build/kit.c", "w").write(k)
# the icon helper first: visl.elf carries it.
run("clang++", *T, *F, "-std=gnu++20", "-D__BSD_VISIBLE=1", "-c", "payload/icon.cpp", "-o", "build/comp/icon.o")
run(
    "clang++",
    "-target",
    "x86_64-sie-ps5",
    "-isysroot",
    W,
    "-L",
    W + "/target/lib",
    "-Wno-unused-command-line-argument",
    "-nostartfiles",
    "-nodefaultlibs",
    "-Wl,--gc-sections",
    "-o",
    "build/visl-icon.elf",
    "build/comp/icon.o",
    "--sysroot",
    W,
    CRT1,
    "-lc",
    "-lkernel_sys",
    "-lSceLibcInternal",
    "-lSceSystemService",
    "-lSceUserService",
)
run("llvm-strip", "build/visl-icon.elf")
if subprocess.run([sys.executable, "-I", "host/loader.py", "build/visl-icon.elf"]).returncode:
    sys.exit("icon helper")
GF = ["payload/gamefont.cpp", "third/vise/swf_raster.cpp", "third/vise/kit_atlas.cpp"]
jobs += [("clang", "-target", "x86_64-sie-ps5", "-fPIC", "-c", "build/kit.c", "-o", "build/comp/kit.o")]
jobs += [
    (
        "clang++",
        *T,
        *F,
        "-std=gnu++20",
        "-D__BSD_VISIBLE=1",
        *inc,
        *TLS,
        "-c",
        "payload/main.cpp",
        "-o",
        "build/comp/main.o",
    ),
    *[
        (
            "clang++",
            *T,
            *F,
            "-std=gnu++20",
            "-D__BSD_VISIBLE=1",
            "-Ithird/vise",
            "-c",
            f,
            "-o",
            "build/comp/gf_%s.o" % os.path.basename(f)[:-4],
        )
        for f in GF
    ],
    ("clang", "-target", "x86_64-sie-ps5", "-fPIC", "-c", "build/page.c", "-o", "build/comp/page.o"),
    ("clang", "-target", "x86_64-sie-ps5", "-c", "payload/phone.S", "-o", "build/comp/phone.o"),
]
# downloads for the Community tab: Mbed TLS and the root certificates
run(sys.executable, "roots.py")
os.makedirs("build/tls5", exist_ok=True)
C5 = (
    "clang",
    "-target",
    "x86_64-sie-ps5",
    "-isysroot",
    W,
    "-isystem",
    W + "/target/include",
    "-Os",
    "-DNDEBUG",
    "-fPIC",
    "-fno-plt",
    "-march=znver2",
    "-ffunction-sections",
    "-fdata-sections",
    "-fno-stack-protector",
    "-w",
    "-D__BSD_VISIBLE=1",
)
tls = []
stamp = os.path.getmtime("payload/tls_config.h")
for f in sorted(glob.glob("../third/mbedtls/library/*.c")):
    n = "build/tls5/" + os.path.basename(f)[:-2] + ".o"
    tls.append(n)
    if not os.path.exists(n) or os.path.getmtime(n) < stamp:
        jobs.append((*C5, *TLS, "-I../third/mbedtls/library", "-c", f, "-o", n))
jobs.append((*C5, "-c", "build/own_fixes.c", "-o", "build/tls5_fixes.o"))
tls.append("build/tls5_fixes.o")
jobs.append((*C5, "-c", "build/roots.c", "-o", "build/tls5_roots.o"))
tls.append("build/tls5_roots.o")
with ThreadPoolExecutor(8) as p:
    list(p.map(lambda j: run(*j), jobs))
# -nostartfiles + crt1.o last
e = run(
    "clang++",
    "-target",
    "x86_64-sie-ps5",
    "-isysroot",
    W,
    "-L",
    W + "/target/lib",
    "-fexceptions",
    "-femulated-tls",
    "-Wno-unused-command-line-argument",
    "-nostartfiles",
    "-nostdlib++",
    "-Wl,--gc-sections",
    "-o",
    "build/visl.elf",
    "build/comp/main.o",
    "build/comp/page.o",
    "build/comp/kit.o",
    "build/comp/phone.o",
    *["build/comp/gf_%s.o" % os.path.basename(f)[:-4] for f in GF],
    *objs,
    *tls,
    "--sysroot",
    W,
    CRT1,
    "-lc++",
    "-lc++abi",
    "-lunwind",
    "-lc",
    "-lkernel_web",
    "-lSceLibcInternal",
    "-lSceNet",
    "-lpthread",
)
run("llvm-strip", "build/visl.elf") if "--strip" in sys.argv else None
print(
    e.strip() or "link ok",
    os.path.getsize("build/visl.elf") >> 10,
    "KB, stub",
    os.path.getsize("build/ps5/stub.bin"),
    "B",
)
