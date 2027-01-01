"""Build an offline registration plan. No game access or stock substitutions."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from catalogue import key, need, package, read_bikes, MODELS
from prepare_stream import FIELDS, LODS, TABLES

PS5 = Path(__file__).resolve().parents[2] / "ps5"
PREFIX = "TDBBikeLife/VISL/"


def model_keys(names):
    # Exercise exactly the implementation exported to Luau. Names are stdin only.
    core = (PS5 / "src/core.cpp").read_text(encoding="utf8")
    body = core[core.index("static u64 rotl("):core.index("static void push_hex(")]
    source = """
#include <cstdint>
#include <cstdio>
#include <cstring>
using u8 = uint8_t;
using u64 = uint64_t;
""" + body + r"""
int main() {
    char name[128];
    while (scanf("%127s",name)==1)
        printf("%016llx\n",(unsigned long long)mm3(name,strlen(name)));
}
"""
    with tempfile.TemporaryDirectory() as d:
        path = Path(d)
        cpp, exe = path / "keys.cpp", path / ("keys.exe" if os.name == "nt" else "keys")
        cpp.write_text(source, encoding="utf8")
        cmd = [os.environ.get("CXX", "clang++"), str(cpp), "-o", str(exe)]
        if os.name == "nt":
            cmd.append("-static")
        subprocess.run(cmd, check=True, timeout=45)
        out = subprocess.run([exe], input="\n".join(names), text=True, capture_output=True, check=True, timeout=10)
    hashes = out.stdout.splitlines()
    need(len(set(hashes)) == len(hashes) == len(names), "duplicate or missing model keys")
    need(all(re.fullmatch("[0-9a-f]{16}", value) for value in hashes), "invalid model key")
    return dict(zip(names, hashes))


def plan(z, cache):
    bikes = read_bikes(z)
    index = json.loads((cache / "registry.json").read_text(encoding="ascii"))
    need(index["format"] == 1 and set(index["models"]) == set(MODELS), "wrong cache")
    tables = [Path(t).stem for t in TABLES]
    need(index["tables"] in ([], tables), "incomplete table pair")
    probe = (PS5 / "lib/bike_registry.luau").read_text(encoding="utf8")
    checks = re.findall(r'\{"(\w+)", "([0-9a-f]{16})"(?:, "(\w+)")?\}', probe)
    need(len(checks) == len(set(n for n, _, _ in checks)) == 11, "missing registry checks")
    donors = {n: d for n, _, d in checks if d}
    need(set(donors) == set(MODELS) and set(donors.values()) == {n for n, _, d in checks if not d}, "donors")
    # vehiclecontent is first. Names for metadata must include the bike directory.
    paths = {t: PREFIX + t + ".zmt" for t in tables}
    for name in MODELS:
        item = index["models"][name]
        need(key(donors[name]) == bikes[name].donor == int(item["donor32"], 16), "wrong donor " + name)
        need(key(name) == int(item["id32"], 16), "wrong model " + name)
        need(item["fragments"] == [name + suffix for suffix in LODS], "wrong LODs " + name)
        for frag in item["fragments"]:
            paths[frag] = PREFIX + frag + ".pft"
        for field in FIELDS:
            paths[name + "/" + field] = "TDBBikeLife/Bikes/" + name + "/" + field + ".zmt"
    names = sorted(set(paths) | set(donors.values()))
    hashes = model_keys(names)
    need(len({key(n) for n in names}) == len(names), "32-bit collision")
    for n, expected, _ in checks:
        need(hashes[n] == expected, "VISL model key mismatch " + n)
    entries = []
    for n, path in paths.items():
        entry = {"name": n, "id32": f"{key(n):08x}", "id64": hashes[n], "path": path}
        if n in tables and not index["tables"]:
            need(n not in index["files"], "unexpected table " + n)
            entry["status"] = "missing"
        else:
            spec = index["files"][n]
            need(spec["path"] == path, "wrong stream binding " + n)
            data = (cache / path[len(PREFIX):]).read_bytes() if path.startswith(PREFIX) else z.read(path)
            need(len(data) == spec["size"] and hashlib.sha256(data).hexdigest() == spec["sha256"], "changed " + n)
            entry.update(status="verified", sha256=spec["sha256"])
        entries.append(entry)
    return {"entries": entries, "donors": donors, "missing": [r["name"] for r in entries if r["status"] == "missing"],
            "published": False}


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("zip", type=Path)
    ap.add_argument("cache", type=Path)
    ap.add_argument("--output", type=Path)
    args = ap.parse_args()
    with package(args.zip) as archive:
        result = plan(archive, args.cache)
    if args.output:
        with args.output.open("x", encoding="ascii") as f:
            json.dump(result, f, indent=2)
    print("Verified 7 model/donor pairs and", len(result["entries"]) - len(result["missing"]),
          "stream files. Missing:", result["missing"], "Published: no")
