"""Check Homestead against VISL's file scanner and size planner without running the DLL."""

import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zipfile

from check_bridge import ROOT, WIN, TEST, section

PROFILE = ROOT / "experiments/homestead/0.6.0.profile"
ARCHIVE = "1e6300633e9d32ba4680f0733db30ac2cbf83dec5f62811e91a8b807a4a47f77"


def sources():
    return "\n".join(
        [
            section("../../tests/bridge/index.cpp", "namespace fs =", "namespace plugs {"),
            section("../../tests/bridge/index.cpp", "static string g_dir", "static void logf"),
            "static void logf(const char *, ...) {}",
            section("../payload/mods.hpp", "constexpr int DLL_MAX", "// native plugins:"),
            section("../payload/main.cpp", "static std::string own_dir(", "static void own_save("),
        ]
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Unmodified Homestead 0.6.0 manual ZIP")
    archive = parser.parse_args().archive
    if hashlib.sha256(archive.read_bytes()).hexdigest() != ARCHIVE:
        raise ValueError("Expected the Homestead 0.6.0 manual release")
    with tempfile.TemporaryDirectory() as folder, zipfile.ZipFile(archive) as z:
        tmp = Path(folder)
        mod = tmp / "fixtures/mods/Homestead"
        for entry in z.infolist():
            if entry.is_dir():
                continue
            path = (mod / entry.filename).resolve()
            if not path.is_relative_to(mod.resolve()):
                raise ValueError("Invalid archive path")
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(z.read(entry))
        commands = (mod / "Homestead/natives.tsv").read_text(encoding="ascii").splitlines()
        raw = (ROOT / "ps5/data/natives.bin").read_bytes()
        available = {k for k, v in struct.iter_unpack("<QI", raw) if 0 < v < 1 << 31}
        used = {int(row.split("\t")[0], 16) for row in commands if row and not row.startswith("#")}
        if len(used) != 401 or used - available:
            raise ValueError(f"Command mismatch, {len(used - available)} missing")
        print(f"PASS {len(used)} distinct native IDs in bundled table", flush=True)
        (tmp / "home_test.inc").write_text(sources(), encoding="utf8")
        sdk = ROOT / "third/vise/sdk/include/vise.h"
        context = section(sdk, "#define VISE_NATIVE_MAX_ARGS", "/* Matched target game image")
        dispatch = section("win.cpp", "struct pcall_ {", "// ---- a picture packed")
        (tmp / "native_context.inc").write_text(context, encoding="utf8")
        (tmp / "native_dispatch.inc").write_text(dispatch, encoding="utf8")
        exe = tmp / ("check.exe" if os.name == "nt" else "check")
        flags = ["-std=c++17", "-O1", "-I", tmp, "-iquote", WIN, "-iquote", ROOT / "ps5/payload"]
        if os.name == "nt":
            flags.append("-static")
        subprocess.run(
            [os.environ.get("CXX", "clang++"), *flags, TEST / "homestead.cpp", "-o", exe], check=True
        )
        subprocess.run([exe, PROFILE, ROOT / "ps5/build/winvh.visl"], cwd=tmp, check=True, timeout=30)


if __name__ == "__main__":
    main()
