# places.py: every fixed place of the game (RVA, 01.002.001) named in VISL's source -> kind, uses
import re, glob, os, sys, collections

R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ps5")
FILES = (
    [
        "src/core.cpp",
        "src/model.h",
        "src/tex.h",
        "src/vfs.h",
        "src/plug.h",
        "src/marks.h",
        "src/shop.h",
        "src/flow.h",
        "src/glass.h",
        "src/bend.h",
        "src/pict.h",
        "src/pause.h",
        "src/mrows.h",
        "src/scene.h",
        "src/arch.h",
        "src/gfont.h",
        "src/raster.h",
        "src/mapart.h",
        "src/sprite.h",
        "src/shared.h",
        "src/imp.S",
        "src/link.ld",
        "src/prelude.luau",
    ]
    + sorted(glob.glob("lib/*.luau", root_dir=R))
    + [f for f in sorted(glob.glob("payload/*.hpp", root_dir=R)) if "finder" not in f and "book" not in f]
    + ["payload/main.cpp", "build.py", "build_payload.py"]
)


def strip(t, f):
    if f.endswith(".luau"):
        return re.sub(r"--[^\n]*", "", t)
    if f.endswith(".py"):
        return re.sub(r"#(?!define)[^\n]*", "", t)
    return re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: "\n" * m[0].count("\n"), t, flags=re.S)


SMALL = {0x1000, 0x1050, 0x29D0, 0x11450}  # near the start of the code: only where they are added to the game's base
HEX = re.compile(r"(?<![\w.])(?P<b>(?:B|S\.base)\s*\+\s*)?0x(?P<h>[0-9A-Fa-f]{4,8})(?=(?:u|ull|ul)?\b)")


def number(m):
    v = int(m["h"], 16)
    return v if (0x60000 <= v < 0xEB00000 or (m["b"] and v in SMALL)) and kind(v) else None


def kind(v):
    return (
        "code"
        if v < 0x8F692E0
        else "glue"
        if v < 0x8F6C000
        else "const"
        if v < 0xA3F0000
        else "data"
        if v < 0xEB00000
        else None
    )


def find():
    out = collections.OrderedDict()
    for f in FILES:
        t = strip(open(os.path.join(R, f), encoding="utf-8").read(), f)
        for n, l in enumerate(t.split("\n"), 1):
            for m in HEX.finditer(l):
                v = number(m)
                if v is not None:
                    out.setdefault(v, []).append((f, n, l[max(0, m.start() - 26) : m.end() + 10].strip()))
    return out


# numbers in the game's range that are no places
NOT = {
    0x94000,
    0x98000,
    0x9ECA058,
    0x3426C,
    0x1EFC10,
    0x38B3B8,
    0x38B3ED,
    0x38B381,
    0x7BC90E,
    0x14823C,
    0x8D17348,
    0xE8E47D1,  # places inside the game's scripts, script numbers
    0x10FFFF,
    0x60000,
    0x78000,
    0x80000,
    0xFFFFF,
    0x100000,
    0x140000,
    0x180000,
    0x1FFF80,
    0x1FFFFF,
    0x200000,
    0x3E0000,
    0x3FFFFF,
    0xFFFFFF,
    0x1000000,
    0x7FE0000,  # sizes and masks
    0xDCA6E6,
    0x156494C,
    0x18A3B1B,
    0x28C8633,
    0x8D17348,
}  # names of other things
EDGE = {
    0x8F69000,
    0x8F692DC,
    0x8F692E0,
    0x8F6B3C0,
    0x8F6B700,
    0x8F6C000,
    0xA3F0000,
    0xE7C5580,
}  # borders: end of the code, of the constants, of the data (the payload works them out)
OLD = {0x26AA6C0}  # an old VISL's place, only for the version it ran on


def core():
    return [v for v in sorted(find()) if v not in NOT | OLD]


def delta(i):
    return (i * 7 + 3) << 12  # different for every place, and no sum of two others that are near


def moved(text, f, all_=None):  # a source file with every place moved
    w = {v: v + delta(i) for i, v in enumerate(all_ if all_ is not None else core())}
    return HEX.sub(lambda m: (m["b"] or "") + "0x%X" % w[number(m)] if number(m) in w else m[0], strip(text, f))


def plugin(files):  # the places in the source of a native mod
    s = set()
    for f in files:
        raw = open(f, encoding="utf-8").read()
        t = strip(raw, f)
        no = {0x400000} | {
            int(x, 16) for x in re.findall(r"no place (0x[0-9A-Fa-f]+)", raw)
        }  # 0x400000: where the game starts
        plus = (
            "places here: only B + 0x" in raw
        )  # the source says so itself; never guessed, a place that is overlooked would be a wrong address in another version
        left = (
            sorted(
                {
                    v
                    for v, b in ((number(m), m["b"]) for m in HEX.finditer(t))
                    if v is not None and not b and v not in no
                }
            )
            if plus
            else []
        )
        if left:
            print(f, ": %d numbers are not places, says the source" % len(left))
        s |= {
            v
            for v, b in ((number(m), m["b"]) for m in HEX.finditer(t))
            if v is not None and v not in no and (b or not plus)
        }
    return sorted(s)


if __name__ == "__main__":
    p = find()
    c = collections.Counter(kind(v) for v in p)
    print(len(p), dict(c))
    for v in sorted(p):
        print(
            "%08X %-5s %s"
            % (v, kind(v), " | ".join("%s:%d %s" % (f.split("/")[-1], n, s) for f, n, s in p[v][:2])[:190])
        )
