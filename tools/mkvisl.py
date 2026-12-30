# mkvisl.py out.visl file.cpp [file2.cpp ...] [-I folder ...] : builds a VISE plugin (vise_plugin_init, only VISE's SDK) as a PS5 plugin for VISL
import os, sys, subprocess

H = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/")
W = os.environ["PS5_PAYLOAD_SDK"].replace("\\", "/")
a = sys.argv[1:]
emu = "--emu" in a
a = [x for x in a if x != "--emu"]
out = a.pop(0)
inc = []
src = []
while a:
    x = a.pop(0)
    inc.append("-I" + a.pop(0)) if x == "-I" else src.append(x)


def run(*c):
    r = subprocess.run(c, capture_output=True, text=True)
    if r.returncode:
        sys.exit((r.stderr + r.stdout)[:4000])


src += [H + "/visl_rt.c"] if any(not f.endswith(".c") for f in src) else []


def build(src, out, inc):
    o = []
    for i, f in enumerate(src):
        o.append(out + ".%d.o" % i)
        cc = not f.endswith(".c")
        run(
            "clang++" if cc else "clang",
            "-target",
            "x86_64-sie-ps5",
            "-isysroot",
            W,
            *(["-isystem", W + "/target/include/c++/v1"] if cc else []),
            "-isystem",
            W + "/target/include",
            "-I" + H + "/../third/vise/sdk/include",
            *inc,
            "-O2",
            "-DNDEBUG",
            "-DVISL_PS5=1",
            "-fPIC",
            "-fvisibility=hidden",
            "-fno-stack-protector",
            "-fno-plt",
            "-ffunction-sections",
            "-fdata-sections",
            "-march=" + ("x86-64-v2" if emu else "znver2"),
            "-w",
            *(["-std=c++20", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"] if cc else []),
            "-c",
            f,
            "-o",
            o[-1],
        )
    run(
        "ld.lld.exe",
        "-shared",
        "-Bsymbolic",
        "--gc-sections",
        "-z",
        "norelro",
        "-z",
        "max-page-size=16384",
        "--hash-style=both",
        "--pack-dyn-relocs=none",
        "-s",
        "--no-dependent-libraries",
        "--exclude-libs",
        "ALL",
        "-o",
        out,
        *o,
        *([W + "/target/lib/libc++.a"] if any(not f.endswith(".c") for f in src) else []),
    )
    for x in o:
        os.remove(x)


build(src, out, inc)
# the places of the game in it: built once more with every place moved, the differences are the spots. They go behind the file with their marks, for other versions of the game
sys.path.insert(0, H)
import places, re, glob, shutil, struct

near = []
todo = [f for f in src if not f.startswith(H)]
while todo:  # the sources and everything of their own they include
    f = todo.pop().replace(os.sep, "/")
    if f in near:
        continue
    near.append(f)
    todo += [
        g
        for n in re.findall(r'#include "([^"]+)"', open(f, encoding="utf-8", errors="replace").read())
        for g in [os.path.normpath(os.path.dirname(f) + "/" + n)]
        if os.path.isfile(g)
    ]
near.sort()
want = places.plugin(near)
rows = []
if want:
    d = out + ".moved"
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    m = {}
    for f in near:
        m[f] = d + "/" + os.path.basename(f)
        open(m[f], "w", encoding="utf-8", newline="").write(places.moved(open(f, encoding="utf-8").read(), f, want))
    build([m.get(f, f) for f in src], d + "/x.visl", inc + ["-I" + os.path.dirname(os.path.abspath(f)) for f in near])
    a = open(out, "rb").read()
    b = open(d + "/x.visl", "rb").read()
    shutil.rmtree(d)
    if len(a) != len(b):
        os.remove(out)
        sys.exit("places: the two builds are not alike: %d and %d bytes" % (len(a), len(b)))
    D = {places.delta(i): v for i, v in enumerate(want)}
    i = 0
    seg = [
        struct.unpack_from("<IIQQQQQQ", a, struct.unpack_from("<Q", a, 32)[0] + 56 * k)
        for k in range(struct.unpack_from("<H", a, 56)[0])
    ]
    while i < len(a):
        if a[i] == b[i]:
            i += 1
            continue
        for s in (i, i - 1, i - 2, i - 3):
            d = (struct.unpack_from("<I", b, s)[0] - struct.unpack_from("<I", a, s)[0]) & 0xFFFFFFFF
            if d in D:
                rows.append(([v + s - o for t_, _, o, v, _, fs, _, _ in seg if t_ == 1 and o <= s < o + fs][0], D[d]))
                i = s + 4
                break
        else:
            os.remove(out)
            sys.exit("places: a difference at %x is not understood" % i)
if not emu:
    marks = b""
    # marks (for other versions of the game) need a copy of the game's code, so they are left out here
    r = b"".join(struct.pack("<II", *x) for x in rows)
    a = open(out, "rb").read()
    a += bytes(-len(a) & 7)
    open(out, "wb").write(a + marks + r + struct.pack("<II", len(r), len(marks)) + b"VPL1")
    if want:
        print(len(rows), "spots,", len({p for _, p in rows}), "places")
print(out, os.path.getsize(out), "bytes")
