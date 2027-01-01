from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
from catalogue import (
    Block,
    GROUP,
    Handling,
    NAME_FIELDS,
    ROW,
    Resource,
    SUB_FIELDS,
    key,
    pack,
    package,
    read,
    read_bikes,
    ref,
    resolve,
)
from bike_profiles import preset, compile_pair, GEARS, CHASSIS, LEAN, ENGINE


def chunk(tag, data):
    return struct.pack(">4sI", tag, 8 + len(data)) + data


def fixture(blocks, types):
    # Minimal invented resource. Never write the fixture to an installation.
    lr = bytearray(72)
    struct.pack_into("<Q", lr, 16, ref(0))
    struct.pack_into("<HHH", lr, 56, len(types), 0, len(blocks))
    sch = bytearray()
    for kind, entries in types.items():
        sch += pack("I26xH", kind, len(entries))
    for entries in types.values():
        for i, field in enumerate(entries):
            sch += pack("IIB7x", field, 16 * i, 92)
    res = Resource.__new__(Resource)
    res.blocks = blocks
    res.tail = chunk(b"LSCH", sch) + chunk(b"LRSC", lr) + chunk(b"CHKS", bytes(12))
    return res.encode()


def stub_content():
    fields = {
        100: [k for k, _ in NAME_FIELDS] + [k for k, _ in SUB_FIELDS],
        101: [SUB_FIELDS[0][1]],
        102: [SUB_FIELDS[1][1]],
    }
    root = Block(100, bytearray())
    names = Block(16, bytearray())
    blocks = [root, names]
    for i in range(5):
        root.data += pack("IIQ", 1, 1, ref(len(blocks)))
        if i >= 3:
            blocks.append(Block(101 + i - 3, bytearray(pack("IIQ", 1, 1, ref(len(blocks) + 1)))))
        blocks.append(
            Block(i + 200, bytearray(b"demo" + bytes(11) + b"\x84" if i < 4 else pack("I", key("demo"))))
        )
    return fixture(blocks, fields)


def stub_handling():
    parts = read_bikes(archive)
    blocks = [Block(GROUP, bytearray()), Block(ROW, bytearray()), Block(7, bytearray())]
    kinds = {b.kind for h in parts.values() for b in h.blocks}
    kinds.update(k for h in parts.values() for _, _, k in h.shared)
    for kind in sorted(kinds - {7, ROW}):
        blocks.append(Block(kind, bytearray()))
    table = blocks[2].data
    rows = blocks[1].data
    donors = {h.donor: h.shared for h in parts.values()}
    for model, shared in donors.items():
        off = len(rows)
        rows += pack("8xI4xI4xQ40x", model, len(shared), ref(2, len(table)))
        for _, _, kind in shared:
            i = next(i for i, b in enumerate(blocks) if b.kind == kind)
            table += pack("Q", ref(i, len(blocks[i].data)))
            blocks[i].data += bytes(16)
    blocks[0].data += pack("QHH4x", ref(2, len(table)), len(donors), len(donors))
    for j in range(len(donors)):
        table += pack("Q", ref(1, j * 72))
    return fixture(blocks, {})


class Check(unittest.TestCase):
    def test_paint_bounds(self):
        from prepare_stream import slices

        head = b"CZTX" + struct.pack("<IIQII", 1, 1, 0x1234, 2, 8)
        def row(off):
            return struct.pack("<QIIII", 0, 0, 4, off, 0)

        sample = head + row(0) + row(4) + bytes(8)
        self.assertEqual(slices(sample)[1], ["0000000000001234", 1, len(sample)-4, 4])
        for bad in (sample[:-1], sample + bytes(1), head + row(0) + row(3) + bytes(8),
                    head + row(0) + row(5) + bytes(8)):
            with self.assertRaises(ValueError):
                slices(bad)


    def test_local_pair(self):
        names = ("vehiclecontent.zmt", "vehiclehandling.zmt")
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            base = root / "base"
            base.mkdir()
            output = root / "compiled"
            data = stub_content(), stub_handling()
            for name, raw in zip(names, data):
                (base / name).write_bytes(raw)
            cmd = [
                sys.executable,
                "-B",
                Path(__file__).with_name("bike_profiles.py"),
                archive.filename,
                base,
                output,
            ]
            subprocess.run(cmd, check=True, capture_output=True)
            self.assertEqual(tuple((base / name).read_bytes() for name in names), data)
            result = compile_pair(archive, *data, {})
            self.assertEqual(tuple((output / name).read_bytes() for name in names), result)
            self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
            self.assertEqual(tuple((output / name).read_bytes() for name in names), result)

    def test_supplied(self):
        for name, h in read_bikes(archive).items():
            d = zipfile.Path(archive, "TDBBikeLife/Bikes/" + name + "/")
            file = (d / "vehicleclass.zmt").read_bytes()
            self.assertEqual(Resource(file).encode(), file)
            self.assertEqual(h.encode(), (d / "handling.bin").read_bytes())
            with self.assertRaises(ValueError):
                Handling(h.encode()[:-1])

    def test_pair(self):
        src = stub_content(), stub_handling()
        c, h = compile_pair(archive, *src, {})
        self.assertEqual([x[-1] for x, _ in Resource(c).lists()], [8] * 5)
        table = Resource(h)
        old = Resource(src[1])
        rows = table.table()[1]
        self.assertEqual(len(rows), 11)
        for name, ref0 in old.table()[1].items():
            self.assertEqual(rows[name], ref0)
            self.assertEqual(table.parts(ref0), old.parts(ref0))
        for i, b in enumerate(old.blocks[1:], 1):
            self.assertEqual(table.blocks[i].data[: len(b.data)], b.data)
        with self.assertRaises(ValueError):
            compile_pair(archive, c, h, {})
        with self.assertRaises(ValueError):
            compile_pair(archive, src[0], h, {})
        with self.assertRaises(ValueError):
            compile_pair(archive, h, c, {})
        with self.assertRaises(ValueError):
            Resource(c[:-1])
        with self.assertRaises(ValueError):
            Resource(h[:8] + bytes(4) + h[12:])

    def test_presets(self):
        bikes = read_bikes(archive)
        for mode in ("wheelie", "hooligan"):
            settings = {n: mode for n in bikes if n not in ("ltr450v", "yzf450a")}
            _, data = compile_pair(archive, stub_content(), stub_handling(), settings)
            res = Resource(data)
            rows = res.table()[1]
            for n in settings:
                live = res.parts(rows[key(n)])
                for kind, off, want in [
                    (GEARS, 156, 42 if mode == "wheelie" else 82),
                    (CHASSIS, 8, 165 if mode == "wheelie" else 190),
                    (LEAN, 12, 27),
                    (ENGINE, 32, 66 if mode == "wheelie" else 95),
                ]:
                    i, o = resolve(live[kind], res.blocks, off + 4)
                    self.assertEqual(read(res.blocks[i].data, o + off, "f"), want)
        with self.assertRaises(ValueError):
            preset("ltr450v", "wheelie", bikes["ltr450v"])

    def test_wrong_donor(self):
        base = Resource(stub_handling())
        struct.pack_into("<I", base.blocks[1].data, 8, key("not_a_donor"))
        with self.assertRaisesRegex(ValueError, "missing donor"):
            compile_pair(archive, stub_content(), base.encode(), {})

    def test_alias(self):
        base = Resource(stub_content())
        schema = bytearray(base.tail)
        # Second list descriptor points to the first one.
        struct.pack_into("<I", schema, 8 + 3 * 32 + 16 + 4, 0)
        base.tail = bytes(schema)
        with self.assertRaisesRegex(ValueError, "aliased"):
            compile_pair(archive, base.encode(), stub_handling(), {})

    def test_mixed(self):
        before = stub_handling()
        c, h = compile_pair(archive, stub_content(), before, {"rmz250b": "wheelie", "yz450sm": "hooligan"})
        self.assertEqual(
            (c, h),
            compile_pair(archive, stub_content(), before, {"yz450sm": "hooligan", "rmz250b": "wheelie"}),
        )
        res = Resource(h)
        rows = res.table()[1]
        # Both use Sanchez. Their own chassis must stay independent.
        a, b = [res.parts(rows[key(n)])[CHASSIS] for n in ("rmz250b", "yz450sm")]
        self.assertNotEqual(a, b)
        for addr, want in ((a, 165), (b, 190)):
            i, o = resolve(addr, res.blocks, 12)
            self.assertEqual(read(res.blocks[i].data, o + 8, "f"), want)

    def test_bad_ref(self):
        d = bytearray(read_bikes(archive)["ducativ4"].encode())
        struct.pack_into("<I", d, 32 + 12 * read(d, 8), 999)
        with self.assertRaises(ValueError):
            Handling(d)
        with self.assertRaises(ValueError):
            compile_pair(archive, stub_content(), stub_handling(), {"typo": "stock"})


if __name__ == "__main__":

    with package(sys.argv.pop(1)) as archive:
        unittest.main(verbosity=2)
