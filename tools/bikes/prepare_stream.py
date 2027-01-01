"""Prepare BikeLife's read-only VISL directory from the pinned manual ZIP."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from catalogue import MODELS, key, need, package, read_bikes
from bike_profiles import compile_pair

FIELDS = ("vehicleclass", "vehicleinfo", "vehicleinfostr", "lights", "handlinginfo", "hullinfo")
TABLES = ("vehiclecontent.zmt", "vehiclehandling.zmt")
LODS = ("", "_mid", "_hi")


def slices(data):
    """Index the paint payload within the original CTEX. Never treat the
    source pack's offsets as offsets inside the CTEX file."""
    need(len(data) >= 12 and data[:4] == b"CZTX", "bad texture header")
    version, count = struct.unpack_from("<II", data, 4)
    need(version == 1 and 0 < count <= 64, "unsupported texture layout")
    at = 12
    spans = []
    for _ in range(count):
        need(at + 16 <= len(data), "short paint table")
        group, n, size = struct.unpack_from("<QII", data, at)
        at += 16
        start = at + 24 * n
        need(0 < n <= 32 and 0 < size <= len(data) - start, "bad paint block")
        last = 0
        for j in range(n):
            _, _, length, relative, _ = struct.unpack_from("<QIIII", data, at + j * 24)
            need(length and last <= relative and relative + length <= size, "bad paint span")
            spans.append([f"{group:016x}", j, start + relative, length])
            last = relative + length
        at = start + size
    need(at == len(data), "trailing paint data")
    return spans


def resource(data, expected):
    need(len(data) >= 16, "short resource")
    magic, version, a, b = struct.unpack_from("<4sIII", data)
    need(
        magic == b"RSC8" and version == expected and 16 + (a & 0x7FFFFFF0) + (b & 0x7FFFFFF0) == len(data),
        "unsupported resource layout",
    )


def compiler(path, src):
    files = [src / (name + ".cpp") for name in ("body", "meshes", "cages", "reuse")]
    subprocess.run(
        [
            os.environ.get("CXX", "clang++"),
            "-std=c++17",
            "-O2",
            "-I",
            src,
            *(["-static"] if os.name == "nt" else []),
            Path(__file__).with_name("fragments.cpp"),
            *files,
            "-o",
            path,
        ],
        check=True,
    )


def assemble(z, exe, tmp, folder, base=None):
    """Keep only the converted fragments and optional table pair in the
    output. Metadata and paint stay under the original PC package paths."""
    bikes = read_bikes(z)
    stage = tmp / "source"
    output = tmp / "converted"
    folder.mkdir()
    manifest = {"format": 1, "files": {}, "models": {}, "tables": []}

    def entry(name, path, data):
        need(name not in manifest["files"] and len(path) <= 72, "bad or duplicate stream name")
        manifest["files"][name] = {
            "path": path,
            "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
        }

    def cache(name, filename, data):
        path = folder / filename
        path.write_bytes(data)
        need(path.read_bytes() == data, "cache readback failed")
        entry(name, "TDBBikeLife/VISL/" + filename, data)

    rows = []
    for name, bike in bikes.items():
        path = f"TDBBikeLife/Bikes/{name}/"
        target = stage / name
        target.mkdir(parents=True)
        description = z.read(path + "bike.txt")
        (target / "bike.txt").write_bytes(description)
        labels = [s[6:] for s in description.decode("ascii").splitlines() if s.startswith("shown=")]
        need(len(labels) == 1 and 0 < len(labels[0]) <= 64 and labels[0].isprintable(), "invalid bike label")
        rows.append(name + "\t" + labels[0] + "\n")
        for suffix in LODS:
            filename = name + suffix + ".zft"
            data = z.read(path + filename)
            resource(data, 0x1F62)
            (target / filename).write_bytes(data)
        for field in FIELDS:
            filename = path + field + ".zmt"
            data = z.read(filename)
            if field == "vehicleclass":
                need(data[:4] == b"PSIN", "expected vehicle class data")
            else:
                resource(data, 0x1F03)
            entry(name + "/" + field, filename, data)
        data = z.read(path + name + ".ctex")
        entry(name + "/paint", path + name + ".ctex", data)
        entry(name + "/handling", path + "handling.bin", bike.encode())
        manifest["models"][name] = {
            "id32": f"{key(name):08x}",
            "donor32": f"{bike.donor:08x}",
            "paint": slices(data),
            "fragments": [name + s for s in LODS],
        }
    subprocess.run([exe, stage, output], check=True)
    for name in MODELS:
        for suffix in LODS:
            filename = name + suffix + ".pft"
            data = (output / name / filename).read_bytes()
            resource(data, 0x1F62)
            cache(name + suffix, filename, data)
    if base is not None:
        tables = compile_pair(z, *[(base / t).read_bytes() for t in TABLES], {})
        for filename, data in zip(TABLES, tables):
            cache(Path(filename).stem, filename, data)
            manifest["tables"].append(Path(filename).stem)
    index = json.dumps(manifest, sort_keys=True, separators=(",", ":"))
    (folder / "registry.json").write_text(index, encoding="ascii")
    (folder / "bikes.tsv").write_bytes("".join(sorted(rows)).encode("ascii"))
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("converter", type=Path, help="VIModLoader payload/convert source folder")
    parser.add_argument("output", type=Path, help="new local staging directory")
    parser.add_argument("--base", type=Path, help="optional matching plain PSIN directory")
    a = parser.parse_args()
    need(a.output.parent.is_dir() and not a.output.exists(), "expected a new output directory")
    with package(a.archive) as z, tempfile.TemporaryDirectory(dir=a.output.parent) as t:
        tmp = Path(t).resolve()
        exe = tmp / ("fragments.exe" if os.name == "nt" else "fragments")
        compiler(exe, a.converter)
        stage = tmp / "VISL"
        manifest = assemble(z, exe, tmp, stage, a.base)
        stage.rename(a.output)
    print(
        "Prepared",
        len(manifest["files"]),
        "file references and",
        sum(len(m["paint"]) for m in manifest["models"].values()),
        "paint slices",
    )
    if not manifest["tables"]:
        print("No base pair supplied. Catalogue and handling tables absent.")
    print("Local files only. No game registration performed.")


if __name__ == "__main__":
    main()
