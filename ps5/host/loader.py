# what ps5-payload-dev/elfldr does with a file (elfldr_read, elfldr_sanity_check, elfldr_load): refuses anything that would hurt it
import struct, sys


def check(p):
    b = open(p, "rb").read()
    e = []
    if b[:4] != b"\x7fELF":
        return ["not an ELF"]
    (ty,) = struct.unpack_from("<H", b, 16)
    ph, sh = struct.unpack_from("<QQ", b, 32)
    phs, phn, shs, shn = struct.unpack_from("<HHHH", b, 54)
    size = sh + shn * 64
    if size < 64:
        return ["length from the section list is %d: the loader overruns its memory" % size]
    if shs != 64 or phs != 56:
        e.append("odd header sizes")
    if size > len(b):
        return e + ["the loader waits for %d bytes, the file has %d" % (size, len(b))]
    end = max(
        [0]
        + [
            o + n
            for t, o, n in (
                (struct.unpack_from("<I", b, sh + 64 * i + 4)[0], *struct.unpack_from("<QQ", b, sh + 64 * i + 24))
                for i in range(shn)
            )
            if t != 8
        ]
    )
    got = max(size, end)
    if got > len(b):
        return e + ["a section ends after the file"]
    if got < 64 + sh or got < 56 + ph:
        e.append("sanity check fails")
    if ty not in (2, 3):
        e.append("type")
    for i in range(phn):
        t, f, o, v, _, z, m, a = struct.unpack_from("<IIQQQQQQ", b, ph + 56 * i)
        if o + z > got:
            e.append("segment %d is not received" % i)
        if t == 1 and (z > m or v & 0x3FFF):
            e.append("segment %d sizes" % i)
    if got != len(b):
        e.append("NOTE %d bytes at the end are never read" % (len(b) - got))
    return e


r = 0
for p in sys.argv[1:]:
    e = check(p)
    bad = [x for x in e if not x.startswith("NOTE")]
    r |= bool(bad)
    print(p, "OK" if not bad else "REFUSED", e)
sys.exit(r)
