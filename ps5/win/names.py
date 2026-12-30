# build/visl_names.luau, only sent for ScriptHook VI mods: every game command's name as ScriptHook VI hashes it (with and without the part before ::) -> its id, { u32, u64 } sorted. From natives.bin (ids) and natives.bin.txt (names).
import struct


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


d = open("build/natives.bin", "rb").read()
ids = {r: k for k, r in struct.iter_unpack("<QI", d) if not r >> 31}
o = {}
T = [l.split() for l in open("build/natives.bin.txt")]
for f in (lambda n: n, lambda n: n.split("::")[-1]):
    for a, n in T:
        if int(a, 16) in ids:
            o.setdefault(joaat(f(n)), ids[int(a, 16)])
t = b"".join(struct.pack("<IQ", k, o[k]) for k in sorted(o))
q = b"".join(b"\\%03d" % c if c < 32 or c in (34, 92, 127) else bytes([c]) for c in t)
open("build/visl_names.luau", "wb").write(b'return "' + q + b'"\n')
print("build/visl_names.luau", len(o), "names")
