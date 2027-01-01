"""Run the real VISL script environment and rider against synthetic joint frames."""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--luau", default="luau")
    args = parser.parse_args()
    prelude = (ROOT / "ps5/src/prelude.luau").read_text(encoding="utf8")
    rider = (ROOT / "experiments/bikelife/rider.luau").read_text(encoding="utf8")
    names = {s.split()[1] for s in (ROOT / "ps5/data/natives.bin.txt").read_text().splitlines() if s.strip()}
    calls = set(re.findall(r'N\("([A-Z0-9_:]+)"', rider))
    if len(calls) < 15 or calls - names:
        raise ValueError(f"check native names: {calls - names}")
    harness = (ROOT / "tests/bridge/rider.luau").read_text(encoding="utf8")
    env = prelude[: prelude.index("local store = {}")] + "\nreturn make_env\n"
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "check.luau"
        path.write_text(harness.replace("-- PRELUDE", env).replace("-- RIDER", rider), encoding="utf8")
        subprocess.run([args.luau, path], check=True, timeout=15)
    print(f"PASS {len(calls)} rider command names in VISL")


if __name__ == "__main__":
    main()
