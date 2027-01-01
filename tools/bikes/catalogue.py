"""Offline PSIN and TDBH editor. Processes plain, unpacked mod data only."""

from dataclasses import dataclass
import struct

import hashlib
import zipfile

ARCHIVE = "788b81fed735dc671d1bedc05efab3c99b54b70e5077934940daa5a8a50b2046"


def package(path):
    """Read the pinned manual ZIP in place. Never extract or run its ASI."""
    with open(path, "rb") as stream:
        digest = hashlib.sha256()
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
        need(digest.hexdigest() == ARCHIVE, "expected TDBBikeLife 1.5 manual ZIP")
    return zipfile.ZipFile(path)


MODELS = ("ducativ4", "ltr450v", "nrgbi", "rmz250b", "superleg", "yz450sm", "yzf450a")
MASK = 0xFFFFFFFF
ROW, GROUP = 0x90779A14, 0xC182020B
NAME_FIELDS = ((0x8FAF0800, ""), (0x7DF6A53C, "/vehicleclass"), (0xBDA5F9F5, "/vehicleinfo"))
SUB_FIELDS = ((0x413E2BC6, 0x478ACA9A), (0x38C23167, 0x2FD9EC14))


def need(ok, msg):
    if not ok:
        raise ValueError(msg)


def fold(data, seed=0):
    h = seed
    for x in data:
        h = ((h + x) * 1025) & MASK
        h ^= h >> 6
    h = h * 9 & MASK
    return ((h ^ (h >> 11)) * 32769) & MASK


def key(name):
    return fold(name.lower().encode("ascii"))


def read(data, pos, fmt="I"):
    s = struct.Struct("<" + fmt)
    need(0 <= pos <= len(data) - s.size, "truncated " + fmt)
    result = s.unpack_from(data, pos)
    return result[0] if len(result) == 1 else result


def pack(fmt, *values):
    return struct.pack("<" + fmt, *values)


def ref(index, offset=0):
    need(0 <= index < 0xFFFFF and 0 <= offset < 1 << 36, "reference too large")
    return (offset << 20) | (index + 1)


def resolve(value, blocks, size):
    index = (value & 0xFFFFF) - 1
    start = (value >> 20) & 0xFFFFFFFFF
    need(0 <= index < len(blocks) and 0 <= size <= len(blocks[index].data) - start, "invalid data reference")
    return index, start


def pad(data, fill=b"\0"):
    data.extend(fill * ((-len(data)) % 16))


def signed_sum(b):
    return fold(memoryview(b).cast("b"), 0x3FAC7125)


@dataclass
class Block:
    kind: int
    data: bytearray
    spare: bytes = b"\xaa" * 8


class Resource:
    def __init__(self, raw):
        need(28 <= len(raw) <= 128 * 1024 * 1024 and raw[:4] == b"PSIN", "expected unpacked PSIN")
        chunks = {}
        p = 0
        while p < len(raw):
            need(p + 8 <= len(raw), "short section")
            tag, n = struct.unpack_from(">4sI", raw, p)
            need(8 <= n <= len(raw) - p, "invalid section length")
            if tag in (b"PSIN", b"LRSC", b"LSCH", b"CHKS"):
                need(tag not in chunks, "duplicate section")
                chunks[tag] = (p, n)
            p += n
        need(chunks.get(b"CHKS") == (len(raw) - 20, 20) and b"LRSC" in chunks, "missing footer")
        recorded, checksum = struct.unpack_from(">II", raw, len(raw) - 12)
        need(
            recorded == len(raw) and signed_sum(raw[:-12] + bytes(8) + raw[-4:]) == checksum,
            "checksum mismatch",
        )
        head = chunks[b"PSIN"][1]
        self.tail = raw[head:]
        pos, n = chunks[b"LRSC"]
        lr = raw[pos + 8 : pos + n]
        self.top = read(lr, 16, "Q")
        nb = read(lr, 60, "H")
        p = 8 + 16 * nb
        need(0 < nb <= 4096 and p <= head, "block count")
        self.blocks = []
        for i in range(nb):
            kind, length, spare = read(raw, 8 + 16 * i, "II8s")
            p = (p + 15) & ~15
            need(length <= head - p, "block outside PSIN")
            self.blocks.append(Block(kind, bytearray(raw[p : p + length]), spare))
            p += length
        self.root = resolve(self.top, self.blocks, 1)
        self.fields = {}
        if b"LSCH" in chunks:
            pos, n = chunks[b"LSCH"]
            sch = raw[pos + 8 : pos + n]
            ns = read(lr, 56, "H")
            p = ns * 32
            need(p <= len(sch), "bad schema length")
            for i in range(ns):
                kind = read(sch, i * 32)
                for _ in range(read(sch, i * 32 + 30, "H")):
                    need(p + 16 <= len(sch), "truncated schema record")
                    ident, offset, typ = read(sch, p, "IIB")
                    self.fields[kind, ident] = (offset, typ)
                    p += 16

    def encode(self):
        buf = bytearray(b"PSIN" + bytes(4))
        for b in self.blocks:
            buf += pack("II8s", b.kind, len(b.data), b.spare)
        for b in self.blocks:
            pad(buf, b"p")
            buf += b.data
        pad(buf, b"p")
        struct.pack_into(">I", buf, 4, len(buf))
        buf += self.tail
        buf[-12:-4] = bytes(8)
        struct.pack_into(">II", buf, len(buf) - 12, len(buf), signed_sum(buf))
        return bytes(buf)

    def unique(self, kind):
        hits = [i for i, b in enumerate(self.blocks) if b.kind == kind]
        need(len(hits) == 1, "missing or ambiguous block " + hex(kind))
        return hits[0]

    def array(self, root, field, width):
        index, base = root
        b = self.blocks[index]
        off, typ = self.fields.get((b.kind, field), (-1, 0))
        need(typ == 92 and off <= len(b.data) - base - 16, "missing list " + hex(field))
        count, room, link = read(b.data, base + off, "IIQ")
        need(0 < count <= room and count < 1000000, "list capacity")
        child, pos = resolve(link, self.blocks, count * width)
        return index, base + off, child, pos, count

    def string(self, text):
        s = text.encode("ascii")
        if len(s) <= 14:
            return s.ljust(15, b"\0") + bytes([128 + len(s)])
        i = self.unique(16)
        block = self.blocks[i].data
        token = ref(i, len(block))
        block += s + b"\0"
        return pack("QHHI", token, len(s), len(s) + 1, 1)

    def string_at(self, entry):
        if entry[15] & 128:
            n = entry[15] & 127
            need(n <= 14, "invalid inline name")
            return bytes(entry[:n])
        value, n, cap, _ = read(entry, 0, "QHHI")
        need(n <= cap, "bad name length")
        i, o = resolve(value, self.blocks, n)
        return bytes(self.blocks[i].data[o : o + n])

    def lists(self):
        for field, suffix in NAME_FIELDS:
            yield self.array(self.root, field, 16), suffix
        for outer, inner in SUB_FIELDS:
            _, _, child, pos, n = self.array(self.root, outer, 1)
            need(n == 1, "wrong sublist count")
            suffix = "" if outer == SUB_FIELDS[0][0] else None
            yield self.array((child, pos), inner, 16 if suffix == "" else 4), suffix

    def content(self, names):
        names = tuple(names)
        need(
            len(names) == len({key(m) for m in names}) and set(names) <= set(MODELS),
            "duplicate or unknown bike",
        )
        lists = list(self.lists())
        need(len(set((i, o) for (i, o, *_), _suffix in lists)) == 5, "aliased list descriptors")
        for (index, at, child, pos, count), suffix in lists:
            hashed = suffix is None
            width = 4 if hashed else 16
            target = self.blocks[child].data
            rows = target[pos : pos + count * width]
            existing = {
                read(rows, j) if hashed else self.string_at(rows[j : j + 16]).lower()
                for j in range(0, len(rows), width)
            }
            for m in names:
                value = key(m) if hashed else (m + suffix).encode("ascii")
                need(value not in existing, "duplicate model in catalogue")
                rows += pack("I", value) if hashed else self.string(m + suffix)
            pad(target)
            total = count + len(names)
            struct.pack_into("<IIQ", self.blocks[index].data, at, total, total, ref(child, len(target)))
            target += rows

    def table(self):
        b, at = self.root
        root = self.blocks[b]
        need(root.kind == GROUP and len(root.data) == 16 and not at, "wrong handling table")
        link, n, room = read(root.data, 0, "QHH")
        need(0 < n <= room, "empty handling table")
        i, pos = resolve(link, self.blocks, n * 8)
        rows = {}
        for j in range(n):
            r = read(self.blocks[i].data, pos + j * 8, "Q")
            q, o = resolve(r, self.blocks, 72)
            need(self.blocks[q].kind == ROW, "wrong vehicle record type")
            model = read(self.blocks[q].data, o + 8)
            need(model not in rows, "duplicate handling ID")
            rows[model] = r
        return i, rows

    def parts(self, row):
        b, at = resolve(row, self.blocks, 72)
        n = read(self.blocks[b].data, at + 16)
        need(0 < n <= 64, "bad component count")
        i, start = resolve(read(self.blocks[b].data, at + 24, "Q"), self.blocks, n * 8)
        values = {}
        for j in range(n):
            ptr = read(self.blocks[i].data, start + 8 * j, "Q")
            k, _ = resolve(ptr, self.blocks, 1)
            values.setdefault(self.blocks[k].kind, ptr)
        return values

    def handling(self, records):
        arr, rows = self.table()
        need(len(rows) + len(records) <= 65535, "too many records")
        for m, part in records.items():
            need(m in MODELS and key(m) not in rows, "unknown or duplicate model")
            donor = rows.get(part.donor)
            need(donor, "missing donor for " + m)
            shared = self.parts(donor) if part.shared else {}
            layout = []
            for block, stride in zip(part.blocks, part.strides):
                i = self.unique(block.kind)
                target = self.blocks[i].data
                if stride:
                    need(len(target) % stride == 0, "different record stride")
                else:
                    pad(target)
                layout.append((i, len(target)))
                target += block.data

            def relocated(i, o):
                slot, base = layout[i]
                return ref(slot, base + o)

            def setref(b, o, value):
                slot, start = layout[b]
                struct.pack_into("<Q", self.blocks[slot].data, start + o, value)

            for b, o in part.refs:
                t, offset = resolve(read(part.blocks[b].data, o, "Q"), part.blocks, 1)
                setref(b, o, relocated(t, offset))
            for b, o, kind in part.shared:
                need(kind in shared, "missing donor component")
                setref(b, o, shared[kind])
            new = relocated(*part.root)
            q, o = resolve(new, self.blocks, 72)
            need(read(self.blocks[q].data, o + 8) == key(m), "vehicle name mismatch")
            rows[key(m)] = new
            self.parts(new)
        table = self.blocks[arr].data
        pad(table)
        struct.pack_into(
            "<QHH", self.blocks[self.root[0]].data, 0, ref(arr, len(table)), len(rows), len(rows)
        )
        for v in rows.values():
            table += pack("Q", v)


class Handling:
    def __init__(self, raw):
        magic, ver, nb, row, start, nref, self.donor, ns = read(raw, 0, "4s7I")
        need(
            magic == b"TDBH" and ver == 2 and 0 < nb <= 256 and row < nb and nref <= 65536 and ns <= 256,
            "bad TDBH v2",
        )
        self.root = row, start
        p = 32 + 12 * nb
        self.refs = [read(raw, p + j * 8, "II") for j in range(nref)]
        p += 8 * nref
        self.shared = [read(raw, p + j * 12, "III") for j in range(ns)]
        p += 12 * ns
        self.blocks = []
        self.strides = []
        for i in range(nb):
            k, stride, n = read(raw, 32 + 12 * i, "III")
            need(n <= len(raw) - p and (not stride or not n % stride), "block size mismatch")
            self.blocks.append(Block(k, bytearray(raw[p : p + n])))
            self.strides.append(stride)
            p += n
        need(
            p == len(raw) and self.blocks[row].kind == ROW and start + 72 <= len(self.blocks[row].data),
            "invalid root",
        )
        self.name = read(self.blocks[row].data, start + 8)
        seen = set()
        for b, o, *other in self.refs + self.shared:
            need(b < nb and o + 8 <= len(self.blocks[b].data) and (b, o) not in seen, "bad record location")
            seen.add((b, o))
            if not other:
                resolve(read(self.blocks[b].data, o, "Q"), self.blocks, 1)
        self.prefix = raw[: len(raw) - sum(len(b.data) for b in self.blocks)]

    def encode(self):
        return self.prefix + b"".join(block.data for block in self.blocks)


def read_bikes(archive):
    bikes = {}
    for name in MODELS:
        folder = zipfile.Path(archive, "TDBBikeLife/Bikes/" + name + "/")
        for suffix in (".zft", "_hi.zft", "_mid.zft", ".ctex"):
            need(archive.getinfo(folder.at + name + suffix).file_size > 0, "empty model file " + name)
        for stem in ("vehicleclass", "vehicleinfo", "vehicleinfostr", "handlinginfo", "lights", "hullinfo"):
            need(archive.getinfo(folder.at + stem + ".zmt").file_size > 0, "empty metadata " + name)
        info = dict(
            line.split("=", 1)
            for line in (folder / "bike.txt").read_text(encoding="utf8").splitlines()
            if "=" in line
        )
        part = Handling((folder / "handling.bin").read_bytes())
        need(
            part.name == key(name) and part.donor == key(info["donor"]), "bike or donor hash mismatch " + name
        )
        bikes[name] = part
    return bikes
