# build/win.visl and build/win-emu.visl; winvh*: the same with ViceHook.dll's functions, only sent when a mod asks for them. The PS5 target of clang refuses Windows' way of calling; the FreeBSD one makes the same kind of code. No system headers are used.
import subprocess, sys, os
from concurrent.futures import ThreadPoolExecutor

os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def one(x):
    out, cpu, *more = x
    o = out + ".o"
    for c in (
        [
            "clang++",
            "-target",
            "x86_64-unknown-freebsd11",
            "-nostdinc",
            "-isystem",
            subprocess.run(["clang", "-print-resource-dir"], capture_output=True, text=True).stdout.strip()
            + "/include",
            "-ffreestanding",
            "-I../third/vise/sdk/include",
            "-Iwin",
            "-Iwin/jpeg",
            "-O2",
            "-fPIC",
            "-fvisibility=hidden",
            "-fno-stack-protector",
            "-fno-plt",
            "-ffunction-sections",
            "-fdata-sections",
            "-fno-exceptions",
            "-fno-rtti",
            "-fno-threadsafe-statics",
            "-fno-builtin",
            "-fno-asynchronous-unwind-tables",
            "-march=" + cpu,
            "-std=c++20",
            "-Wall",
            "-Wno-unused-function",
            *more,
            "-c",
            "win/win.cpp",
            "-o",
            o,
        ],
        [
            "ld.lld.exe" if os.name == "nt" else "ld.lld", "-m", "elf_x86_64",
            "-shared",
            "-Bsymbolic",
            "--gc-sections",
            "-z",
            "norelro",
            "-z",
            "max-page-size=16384",
            "--hash-style=both",
            "--pack-dyn-relocs=none",
            *([] if out.endswith(".elf") else ["-s"]),
            "-o",
            out,
            o,
        ],
    ):
        r = subprocess.run(c, capture_output=True, text=True)
        if r.returncode:
            return (r.stderr + r.stdout)[:5000]
        if r.stderr:
            print(r.stderr[:1500])
    os.remove(o)
    return "%s %d bytes" % (out, os.path.getsize(out))


exec(open("win/names.py").read())
with ThreadPoolExecutor(4) as p:
    R = list(
        p.map(
            one,
            [
                ("build/win.visl", "znver2"),
                ("build/win-emu.visl", "x86-64-v2"),
                ("build/winvh.visl", "znver2", "-DVICEHOOK"),
                ("build/winvh-emu.visl", "x86-64-v2", "-DVICEHOOK"),
            ]
            + ([("build/winvh-names.elf", "x86-64-v2", "-DVICEHOOK")] if os.environ.get("NAMES") else []),
        )
    )
print("\n".join(R))
sys.exit(any("bytes" not in r[-6:] for r in R))
