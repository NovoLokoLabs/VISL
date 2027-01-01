"""Compile a private VISL mod's lib/property_data.luau from a pinned Homestead ZIP."""

import argparse
import hashlib
import math
from pathlib import Path
import re
import zipfile

from check_homestead import ARCHIVE


def compile_data(archive):
    if hashlib.sha256(archive.read_bytes()).hexdigest() != ARCHIVE:
        raise ValueError("expected Homestead 0.6.0 archive")
    with zipfile.ZipFile(archive) as z:

        def rows(table):
            for row in (
                z.read("Homestead/" + table + ".tsv").decode("utf-8-sig", errors="replace").splitlines()
            ):
                if row and not row.startswith("#"):
                    yield row.split("\t")

        def key(value, size):
            if len(value) != size or not re.fullmatch("[0-9a-f]+", value) or not int(value, 16):
                raise ValueError("invalid id")
            return '["' + value + '"]'

        def point(row):
            xyz = tuple(map(float, row[3:6]))
            if len(xyz) != 3 or not all(math.isfinite(n) for n in xyz):
                raise ValueError("invalid coordinates")
            return "{" + ",".join(map(str, xyz)) + "}"

        groups, doors, garages, lamps = {}, set(), {}, set()
        for row in rows("doors"):
            home = key(row[0], 8)
            door = key(row[1], 16)
            if door in doors:
                raise ValueError("duplicate door")
            doors.add(door)
            groups.setdefault(home, {})[door] = point(row) if len(row) >= 6 else "true"
        for row in rows("safehouses"):
            garages[key(row[0], 8)] = point(row)
        for row in rows("furnishings"):
            if row[1:3] == ["item", "Lamp"]:
                lamps.add(key(row[0], 16))
    if (len(groups), len(doors), len(garages), len(lamps)) != (27, 310, 20, 28):
        raise ValueError("unexpected property data")
    lines = ["return {", "doors={"]
    for home, group in groups.items():
        lines.append(home + "={")
        lines.extend(k + "=" + v + "," for k, v in group.items())
        lines.append("},")
    lines.append("}, garages={")
    lines.extend(k + "=" + v + "," for k, v in garages.items())
    lines.append("}, lamps={")
    lines.extend(k + "=true," for k in sorted(lamps))
    lines.append("}}")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    result = compile_data(args.archive)
    with args.output.open("x", encoding="ascii") as f:
        f.write(result)
    print("310 doors, 20 garage anchors, 28 lamp models. No shutter or ownership assumptions.")
