#!/usr/bin/env python3
"""Builds the add-on and its helper for the dongle (MIPS32r2, Linux) into build/.

Needs Zig 0.14.1 as the cross compiler:  python3 -m venv venv && venv/bin/pip install ziglang==0.14.1
Then:                                    venv/bin/python build.py
A Zig from elsewhere works too:          ZIG=/path/to/zig python3 build.py
"""
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ZIG = [os.environ["ZIG"]] if "ZIG" in os.environ else [sys.executable, "-m", "ziglang"]
CC = ZIG + ["cc", "-target", "mipsel-linux-musleabihf", "-mcpu=mips32r2", "-s", "-Wall", "-Wextra",
            "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables"]
# The original program brings its own C library, so the add-on is not linked to one. The dongle's
# loader needs the old hash table.
SHARED = ["-O2", "-fPIC", "-shared", "-nostdlib", "-ffreestanding", "-Wl,--hash-style=sysv", "-Wl,-z,undefs"]
STATIC = ["-Oz", "-static", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections"]


def cut(path):
    """Removes everything that is not loaded: 17 KB of debug tables that -s leaves in."""
    b = bytearray(open(path, "rb").read())
    phoff, = struct.unpack_from("<I", b, 28)
    phsize, phnum = struct.unpack_from("<HH", b, 42)
    end = phoff + phsize * phnum
    for i in range(phnum):
        kind, offset, _, _, size = struct.unpack_from("<5I", b, phoff + i * phsize)
        if kind == 1:
            end = max(end, offset + size)
    struct.pack_into("<I", b, 32, 0)          # no section table
    struct.pack_into("<HHH", b, 46, 0, 0, 0)
    open(path, "wb").write(b[:end])


def build(name, *args, out="build"):
    path = os.path.join(HERE, out, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    subprocess.run(CC + list(args) + ["-o", path], check=True, cwd=HERE)
    cut(path)
    print(f"{os.path.getsize(path):6} {path}")


if __name__ == "__main__":
    build("hudlinkd", *STATIC, "hudlinkd.c")
    build("libhudlog.so", *SHARED, "-Wl,-soname,libhudlog.so", "hudlog.c")
    if "test" in sys.argv[1:]:
        subprocess.run([sys.executable, "gen.py"], check=True, cwd=os.path.join(HERE, "test"))
        build("fake.so", *SHARED, "-Wno-unused-parameter", "test/fake.c", out="test/build")
