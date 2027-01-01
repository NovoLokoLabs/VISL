"""Offline VISL bridge regression tests. No SDK, game files or plugin binaries."""
from pathlib import Path
import argparse
import os
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
WIN = ROOT / "ps5/win"
TEST = ROOT / "tests/bridge"


def section(path, start, end):
    source = (WIN / path).read_text(encoding="utf-8")
    begin = source.index(start)
    return source[begin:source.index(end, begin)]


def graphics_sources():
    # Exercise production code while supplying only the host services it needs.
    return "\n".join([
        section("win.cpp", "static bool kernel_name(", "W(H, GetModuleHandleA"),
        section("win.cpp", "#define STB_IMAGE_IMPLEMENTATION", '#include "gfx.h"'),
        section("gfx.h", "// gdi32", "struct outb {"),
        "#pragma clang attribute pop",
        section("gfx.h", "// ---- gdi32:", "#undef GO"),
        section("more.h", "W(u32, XInputGetCapabilities,", "// ---- modules:"),
        section("vh.h", "struct vpad {", "W(i32, getPadKind,"),
    ])


def bitmap(height):
    # Two padded rows. Negative height exercises top-down storage.
    header = struct.pack("<2sIHHI", b"BM", 70, 0, 0, 54)
    info = struct.pack("<IiiHHIIIIII", 40, 2, height, 1, 24, 0, 16, 0, 0, 0, 0)
    return header + info + bytes(range(16))


def exported_names(path):
    """Read the ASI1 table from a local x86-64 ELF bridge built by win/build.py."""
    raw = path.read_bytes()
    if raw[:6] != b"\x7fELF\x02\x01":
        raise ValueError(f"Unexpected build format in {path}")

    def u64(offset):
        return struct.unpack_from("<Q", raw, offset)[0]

    segments = []
    for i in range(struct.unpack_from("<H", raw, 56)[0]):
        start = u64(32) + 56 * i
        if struct.unpack_from("<I", raw, start)[0] == 1:
            segments.append((u64(start + 8), u64(start + 16), u64(start + 32)))
    size = max(address + length for _, address, length in segments)
    if size > 32 << 20:
        raise ValueError(f"Unexpected bridge size in {path}")
    image = bytearray(size)
    for offset, address, length in segments:
        image[address:address + length] = raw[offset:offset + length]
    for i in range(struct.unpack_from("<H", raw, 60)[0]):
        start = u64(40) + 64 * i
        if struct.unpack_from("<I", raw, start + 4)[0] != 4:
            continue
        offset, length = u64(start + 24), u64(start + 32)
        for dest, kind, value in struct.iter_unpack("<QQQ", raw[offset:offset + length]):
            if kind == 8 and dest + 8 <= len(image):
                struct.pack_into("<Q", image, dest, value)
    header = image.index(b"ASI1")
    count = struct.unpack_from("<I", image, header + 4)[0]
    table = struct.unpack_from("<Q", image, header + 32)[0]
    names = set()
    for i in range(count):
        pos = struct.unpack_from("<Q", image, table + 16 * i)[0]
        names.add(image[pos:image.index(0, pos)].decode("ascii"))
    return names


def check_build():
    build = ROOT / "ps5/build"
    required = set("""
        CreateFileMappingW MapViewOfFile UnmapViewOfFile SetEnvironmentVariableA
        GetEnvironmentVariableW FindResourceW SizeofResource LoadResource LockResource
        GetRawInputDeviceList GetRawInputDeviceInfoW GetThreadTimes SHCreateMemStream
        GdipLoadImageFromStream CreateFontA EnumFontFamiliesExA DrawTextA SetBkMode
        SetTextColor PlaySoundA CoInitializeEx TerminateThread XInputGetCapabilities
    """.split())
    for name in ("win", "winvh"):
        actual = exported_names(build / (name + ".visl"))
        other = exported_names(build / (name + "-emu.visl"))
        if name == "winvh":
            required.update(("scriptRegister", "scriptWait", "getPadState", "getHookFeature"))
        if actual != other or not required <= actual:
            raise ValueError(f"{name} missing {required - actual}, target differences {actual ^ other}")
        print(f"PASS {name} target parity, {len(actual)} distinct names")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--built", action="store_true", help="also inspect all four compiled Windows bridges")
    if parser.parse_args().built:
        check_build()
    cc = os.environ.get("CXX", "clang++")
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        (tmp / "real_test.inc").write_text(graphics_sources(), encoding="utf-8")
        samples = []
        for height in (-2, 2):
            image = tmp / f"sample{height}.bmp"
            image.write_bytes(bitmap(height))
            samples.append(image)
        for name in ("mapping", "state", "graphics"):
            program = tmp / (name + (".exe" if os.name == "nt" else ""))
            flags = ["-std=c++17", "-O1", "-nostdinc++", "-Wno-pointer-bool-conversion",
                     "-I", tmp, "-iquote", WIN, "-iquote", WIN / "jpeg"]
            if os.name == "nt":
                flags.append("-static")
            subprocess.run([cc, *flags, TEST / (name + ".cpp"), "-o", program], check=True)
            subprocess.run([program, *(samples if name == "graphics" else [])], check=True, timeout=20)
            print(f"PASS {name}", flush=True)


if __name__ == "__main__":
    main()
