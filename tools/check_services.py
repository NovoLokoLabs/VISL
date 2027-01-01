"""Exercise the real VISL libraries in the Luau CLI with mock game responses."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile

from check_bridge import ROOT, TEST
from property_data import compile_data


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--luau", type=Path, required=True)
    ap.add_argument("--archive", type=Path)
    ap.add_argument("--cache", type=Path)
    ap.add_argument("--built", action="store_true", help="read the packed loader libraries from kit.c")
    args = ap.parse_args()
    ps5 = ROOT / "ps5"
    data = (
        compile_data(args.archive)
        if args.archive
        else (
            'return {doors={["00000001"]={["ef0123456789abcd"]={0,1,2}}},'
            'garages={["00000002"]={10,20,30}}, lamps={["fedcba9876543210"]=true}}'
        )
    )
    rows = (args.cache / "bikes.tsv").read_text("ascii") if args.cache else "ducativ4\tDucati\n"
    if args.cache and len(rows.splitlines()) != 7:
        raise ValueError("incomplete bike list")
    parts = [f"local rows = {json.dumps(rows)}"]
    names = {
        line.split()[1] for line in (ps5 / "data/natives.bin.txt").read_text().splitlines() if line.strip()
    }

    def lib_source(name):
        if args.built:
            kit = (ps5 / "build/kit.c").read_text("ascii")
            entry = re.search(r'\{"lib/' + name + r'",(d\d+),', kit)
            if entry is None:
                raise ValueError("missing packed module " + name)
            prefix = "static const unsigned char " + entry[1] + "[]={"
            text = kit.split(prefix, 1)[1].split("};", 1)[0]
            return bytes(map(int, text.split(","))).decode("utf8")
        return (ps5 / "lib" / (name + ".luau")).read_text(encoding="utf8")

    for lib, body in [
        ("catalog", data),
        ("cars", lib_source("visl_cars")),
        ("properties", lib_source("property_services")),
        ("watch", lib_source("garage_shutters")),
        ("registry", lib_source("bike_registry")),
    ]:
        if lib == "properties":
            for native in re.findall(r'"([A-Z]+::[A-Z_]+)"', body):
                if not native.startswith("VISE::") and native not in names:
                    raise ValueError(native)
        parts.append(f"local {lib} = (function()\n{body}\nend)()")
    parts.insert(0, "local vise = {}")
    probe = (ROOT / "experiments/survey.luau").read_text(encoding="utf8")
    parts.append("local function startProbe(require)\n" + probe + "\nend")
    companion = (ROOT / "experiments/homestead_garages.luau").read_text(encoding="utf8")
    parts.append("local function startGarage(require)\n" + companion + "\nend")
    parts.append((TEST / "services.luau").read_text(encoding="utf8"))
    parts.append((TEST / "shutters.luau").read_text(encoding="utf8"))
    with tempfile.TemporaryDirectory() as d:
        source = Path(d) / "services.luau"
        source.write_text("\n".join(parts), encoding="utf8")
        subprocess.run([args.luau.resolve(), source], check=True, timeout=20)


if __name__ == "__main__":
    main()
