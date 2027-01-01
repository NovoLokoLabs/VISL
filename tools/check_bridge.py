"""Offline VISL bridge regression tests. No SDK, game files or plugin binaries."""
from pathlib import Path
import argparse
import os
import struct
import subprocess
import tempfile
import zipfile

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
        'static struct { const char *name; void *at; } LIST[] = {{"XInputGetState", (void *)w_XInputGetState}};',
        section("win.cpp", "MS void *w_GetProcAddress(", "// a game command"),
    ])


def file_sources():
    return "\n".join([
        section("win.cpp", "struct text {", "static const vise_host_api_v1 *host("),
        section("files.h", '#include "asset_files.h"', "extern \"C\" int WEAK visl_file"),
        section("files.h", "static struct seen_t {", "static fetch_t *bring1(const char *name) {"),
        section("files.h", "static asi_file *fetch(", "struct path8 {"),
        section("files.h", "static fhand *c_open(", "W(H, _fsopen,"),
        section("files.h", "W(i32, fseek,", "W(i32, fgetpos,"),
        section("files.h", "static void f_unlink(", "W(i32, WriteFile,"),
        section("files.h", "W(i32, GetFileSizeEx,", "W(i32, SetFilePointerEx,"),
        section("files.h", "static u32 attr(", "W(u32, GetFileAttributesA,"),
        section("files.h", "static i32 copy_to(", "W(i32, MoveFileExA,"),
        section("files.h", "static bool wild(", "static fsearch *find_new("),
    ])


def progressive_blocks():
    """Two monochrome blocks. Both DC differences fit in the decoder's first read."""
    def segment(marker, data):
        return bytes([255, marker]) + struct.pack(">H", len(data) + 2) + data

    one_code = bytes([1]) + bytes(15)
    return b"".join([
        b"\xff\xd8",
        segment(0xdb, bytes([0]) + bytes([1]) * 64),
        segment(0xc2, bytes([8, 0, 8, 0, 16, 1, 1, 17, 0])),
        segment(0xc4, b"\0" + one_code + bytes([7, 16]) + one_code + b"\0"),
        segment(0xda, bytes([1, 1, 0, 0, 0, 0])),
        bytes([64, 64]),  # DC values 64, 128. The two blocks decode to 136 and 144.
        segment(0xda, bytes([1, 1, 0, 1, 63, 0])),
        bytes([63, 255, 217]),
    ])


def image_samples(tmp, archives):
    paths = []
    for archive in archives:
        with zipfile.ZipFile(archive) as z:
            for item in z.infolist():
                if item.filename.lower().endswith((".jpg", ".png")):
                    if not 8 <= item.file_size <= 16 << 20 or len(paths) >= 128:
                        raise ValueError(f"Unexpected image size or count in {archive}")
                    path = tmp / f"image{len(paths)}.bin"
                    path.write_bytes(z.read(item))
                    paths.append(path)
    return paths


def asset_checks(program, tmp, archives):
    # Never load a plugin or extract paths from an archive. Only pass data files
    # to the read-only host test, using one temporary name.
    sample = tmp / "sample.bin"
    for archive in archives:
        files = total = 0
        with zipfile.ZipFile(archive) as z:
            for item in z.infolist():
                name = item.filename.lower()
                bike = name.startswith("tdbbikelife/bikes/") and name.endswith((".zft", ".zmt", ".ctex", "/handling.bin"))
                if not bike and name not in ("homestead/pictures.pack", "homestead/designs.tsv", "homestead/furnishings.tsv"):
                    continue
                if not 64 <= item.file_size <= 64 << 20 or files >= 256:
                    raise ValueError(f"Unexpected sample size or count in {archive}")
                data = z.read(item)
                if name.endswith((".zft", ".zmt")):
                    if data[:4] == b"RSC8":
                        a, b = struct.unpack_from("<II", data, 8)
                        if not data[4] or len(data) != 16 + (a & 0x7ffffff0) + (b & 0xfffffff0):
                            raise ValueError(f"Incomplete model or metadata in {name}")
                    elif not (name.endswith(".zmt") and data[:4] == b"PSIN"):
                        raise ValueError(f"Unexpected model or metadata type in {name}")
                sample.write_bytes(data)
                subprocess.run([program, item.filename, sample], check=True, timeout=20)
                files += 1
                total += item.file_size
            if not files and any(i.lower().endswith("/kerosene.asi") for i in z.namelist()):
                continue
        if not files:
            raise ValueError(f"No matching assets in {archive}")
        print(f"PASS {archive.name}, {files} data files, {total} bytes")


def index_sources():
    return "\n".join([
        "namespace asi {",
        section("../payload/asi.hpp", "inline bool own_name(", "// what the mod changed"),
        section("../payload/asi.hpp", "inline std::string lower(", "inline bool open("),
        "}",
        section("../payload/main.cpp", "static std::string own_dir(", "static void own_save("),
        '#define F_OK 0',
        '#define access(p, mode) (!fs::exists(p))',
        section("../payload/main.cpp", "static void find_addons(", "static void load_extras("),
        '#undef access',
        '#undef F_OK',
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
    parser.add_argument("--assets", type=Path, nargs="+", default=[], help="optional local BikeLife, Homestead or Kerosene ZIPs")
    parser.add_argument("--bike-cache", type=Path, help="optional output of tools/bikes/prepare_stream.py")
    args = parser.parse_args()
    if args.built:
        check_build()
    cc = os.environ.get("CXX", "clang++")
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        (tmp / "real_test.inc").write_text(graphics_sources(), encoding="utf-8")
        (tmp / "file_test.inc").write_text(file_sources(), encoding="utf-8")
        (tmp / "index_test.inc").write_text(index_sources(), encoding="utf-8")
        samples = []
        for height in (-2, 2):
            image = tmp / f"sample{height}.bmp"
            image.write_bytes(bitmap(height))
            samples.append(image)
        jpeg = tmp / "blocks.jpg"
        jpeg.write_bytes(progressive_blocks())
        samples.append(jpeg)
        samples.extend(image_samples(tmp, args.assets))
        for name in ("index", "files", "mapping", "state", "graphics"):
            program = tmp / (name + (".exe" if os.name == "nt" else ""))
            flags = ["-std=c++17", "-O1", "-nostdinc++", "-Wno-pointer-bool-conversion",
                     "-I", tmp, "-iquote", WIN, "-iquote", WIN / "jpeg"]
            if name == "index":
                flags.remove("-nostdinc++")
            if os.name == "nt":
                flags.append("-static")
            subprocess.run([cc, *flags, TEST / (name + ".cpp"), "-o", program], check=True)
            subprocess.run([program, *(samples if name == "graphics" else [])], cwd=tmp, check=True, timeout=20)
            print(f"PASS {name}", flush=True)
            if name == "files":
                asset_checks(program, tmp, args.assets)
                if args.bike_cache:
                    from hashlib import sha256
                    import json
                    cache = args.bike_cache.resolve()
                    index = json.loads((cache / "registry.json").read_text(encoding="ascii"))
                    count = size = 0
                    for stream in index["files"].values():
                        prefix = "TDBBikeLife/VISL/"
                        if not stream["path"].startswith(prefix):
                            continue
                        file = (cache / stream["path"][len(prefix):]).resolve()
                        if file.parent != cache or not 64 <= file.stat().st_size <= 64 << 20:
                            raise ValueError("invalid stream path or size")
                        if file.stat().st_size != stream["size"] or sha256(file.read_bytes()).hexdigest() != stream["sha256"]:
                            raise ValueError("stream bytes differ from index")
                        subprocess.run([program, stream["path"], file], cwd=tmp, check=True, timeout=20)
                        count += 1
                        size += stream["size"]
                    if count != 21 + len(index["tables"]):
                        raise ValueError("incomplete BikeLife stream index")
                    print(f"PASS BikeLife cache through VISL paged reads, {count} files and {size} bytes")


if __name__ == "__main__":
    main()
