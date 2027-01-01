"""Build new PSIN data files from a compatible exported pair. Never edit the inputs."""

import argparse, math, struct, tempfile, json
from pathlib import Path
from catalogue import Handling, Resource, read, read_bikes, need, MODELS, key, package

# Optional legacy tuning, in the units of the serialized fields. Stock uses the 1.5 package verbatim.
LEAN = 0x53C1E998
CHASSIS = 0xB4E0F8B0
WHEELS = 0xEDF48412
GEARS = 0x6FDD2F18
ENGINE = 0x88D3A1A3
FIELDS = {
    LEAN: {
        8: (20, 20),
        12: (27, 27),
        20: (math.radians(53), math.radians(60)),
        32: (1.35, 1.7),
        56: (math.radians(10), math.radians(10)),
        60: (-math.radians(8), -math.radians(8)),
        64: (-75, -75),
        72: (950, 950),
        76: (52, 52),
    },
    CHASSIS: {
        8: (165, 190),
        36: (0.02, 0.02),
        40: (0.14, 0.14),
        48: (1.35, 1.06),
        52: (0.95, 1),
        60: (1.35, 1.06),
    },
    WHEELS: {180: (1.2, 1.4), 184: (0.6, 0.6), 204: (1.6, 1.95)},
    GEARS: {24: (2.7, 5.3), 156: (42, 82)},
    ENGINE: {32: (66, 95)},
}
REACH = {"rmz250b": 172.2, "yz450sm": 172.2, "ducativ4": 339.75, "superleg": 339.75, "nrgbi": 136.5}


def preset(name, profile, source):
    cfg = Handling(source.encode())
    if profile == "stock":
        return cfg
    need(profile in ("wheelie", "hooligan"), "unknown profile")
    need(name in REACH, "quad has no two-wheel lean calibration")
    option = int(profile == "hooligan")
    blocks = {b.kind: b.data for b in cfg.blocks}
    sizes = {LEAN: 168, CHASSIS: 208, WHEELS: 528, GEARS: 248, ENGINE: 352}
    for kind, fields in FIELDS.items():
        need(kind in blocks and len(blocks[kind]) == sizes[kind], "unrecognized component")
        block = blocks[kind]
        for offset, pair in fields.items():
            current = read(block, offset, "f")
            need(math.isfinite(current), "nonfinite preset field")
            value = pair[option]
            if kind == GEARS and offset == 24 and option:
                need(0.1 <= current <= 50, "unexpected gearing")
                value = current * max(0.3, min(1.6, REACH[name] / (82 * current)))
            if value < 0 and current > 0:
                value = -value
            struct.pack_into("<f", block, offset, value)
    return Handling(cfg.encode())


def compile_pair(archive, content, handling, settings):
    need(set(settings) <= set(MODELS), "unknown bike")
    bikes = {m: preset(m, settings.get(m, "stock"), h) for m, h in read_bikes(archive).items()}
    c = Resource(content)
    h = Resource(handling)
    c.content(bikes)
    h.handling(bikes)
    new_c, new_h = c.encode(), h.encode()
    # Reparse independent byte arrays and follow all five new catalogue lists
    # and each custom handling row. The two resources must agree on names.
    c = Resource(new_c)
    h = Resource(new_h)
    for (_, _, index, pos, count), suffix in c.lists():
        width = 4 if suffix is None else 16
        for j, m in enumerate(bikes):
            entry = pos + width * (count - len(bikes) + j)
            data = c.blocks[index].data
            if suffix is None:
                need(read(data, entry) == key(m), "wrong hash in output")
            else:
                need(c.string_at(data[entry : entry + 16]) == (m + suffix).encode(), "wrong model in output")
    rows = h.table()[1]
    for m, part in bikes.items():
        by_type = h.parts(rows[key(m)])
        donor = h.parts(rows[part.donor])
        for _, _, kind in part.shared:
            need(by_type[kind] == donor[kind], "shared part was copied")
        need(set(FIELDS) <= set(by_type), "missing handling component")
    return new_c, new_h


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("archive", type=Path, help="TDBBikeLife 1.5 manual ZIP")
    ap.add_argument("input", type=Path, help="exported, uncompressed PSIN directory")
    ap.add_argument("output", type=Path, help="new local directory")
    ap.add_argument(
        "--profiles", type=Path, help="optional JSON mapping bike IDs to stock, wheelie or hooligan"
    )
    a = ap.parse_args()
    settings = json.loads(a.profiles.read_text()) if a.profiles else {}
    need(isinstance(settings, dict), "profile map required")
    names = ["vehiclecontent.zmt", "vehiclehandling.zmt"]
    need(not a.output.exists() and a.output.parent.is_dir(), "output must be a new sibling directory")
    with package(a.archive) as archive:
        result = compile_pair(archive, *[(a.input / n).read_bytes() for n in names], settings)
    with tempfile.TemporaryDirectory(dir=a.output.parent) as td:
        stage = Path(td) / "pair"
        stage.mkdir()
        for name, data in zip(names, result):
            (stage / name).write_bytes(data)
            need((stage / name).read_bytes() == data, "readback failed")
        stage.rename(a.output)
    print("Prepared two local PSIN files. No deployment.")


if __name__ == "__main__":
    main()
