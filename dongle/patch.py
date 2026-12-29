#!/usr/bin/env python3
"""Puts the HUD add-on into a copy of your own backup of the dongle's original firmware.

  python3 patch.py stock.bin patched.bin             uses the files in prebuilt/
  python3 patch.py stock.bin patched.bin build       uses your own build

Adds three files to the empty folder /usr/data/lib in the storage area (JFFS2), in one flash
block that is still empty. No other byte changes. Only the one firmware version that the add-on
was made for is accepted.
"""
import hashlib
import os
import struct
import sys
import zlib

SIZE = 0x1000000                                # 16 MiB flash
SYSTEM = 0x320000                               # read-only system (squashfs)
START, END, BLOCK = 0xCA0000, 0x1000000, 0x8000  # storage area with settings and pairings (JFFS2)
SYSTEM_SHA256 = "87969d5dab33abca6bcc43843a0694253687055c772286433cf76333a858a53a"
HERE = os.path.dirname(os.path.abspath(__file__))


def system_sha256(img):
    if len(img) != SIZE or img[SYSTEM:SYSTEM + 4] != b"hsqs":
        return None
    size = struct.unpack_from("<Q", img, SYSTEM + 40)[0]
    return hashlib.sha256(img[SYSTEM:SYSTEM + size]).hexdigest() if SYSTEM + size <= START else None


def crc(b):
    return zlib.crc32(b, 0xFFFFFFFF) ^ 0xFFFFFFFF


def nodes(d):
    p = 0
    while p + 12 <= len(d):
        magic, kind, size, check = struct.unpack_from("<HHII", d, p)
        if magic == 0x1985 and size >= 12 and p + size <= len(d) and crc(d[p:p + 8]) == check:
            yield p, kind, d[p:p + size]
            p += size + 3 & ~3
        else:
            p += 4


def node(kind, head, tail):
    """head: fields before the two checksums, tail: name or data"""
    start = struct.pack("<HHI", 0x1985, kind, 12 + len(head) + 8 + len(tail))
    start += struct.pack("<I", crc(start)) + head
    # inode: data checksum first, dirent: node checksum first
    a, b = crc(start), crc(tail)
    out = start + (struct.pack("<II", b, a) if kind == 0xE002 else struct.pack("<II", a, b)) + tail
    return out + b"\xff" * (-len(out) % 4)


def dirent(parent, version, ino, name, now):
    return node(0xE001, struct.pack("<IIIIBBH", parent, version, ino, now, len(name), 8, 0), name)


def inode(ino, version, size, offset, data, now):
    return node(0xE002, struct.pack("<IIIHHIIIIIIIBBH", ino, version, 0o100755, 0, 0, size, now, now, now,
                                    offset, len(data), len(data), 0, 0, 0), data)


def add_files(area, files):
    """area: the storage area, files: [(name, bytes)]. Returns (offset, new bytes)."""
    names, top = {}, 1
    for _, kind, b in nodes(area):
        if kind == 0xE001:
            parent, version, ino = struct.unpack_from("<3I", b, 12)
            names.setdefault(parent, []).append((version, ino, b[40:40 + b[28]]))
            top = max(top, parent, ino)
        elif kind == 0xE002:
            top = max(top, struct.unpack_from("<I", b, 12)[0])
    lib = max((e for e in names.get(1, []) if e[2] == b"lib"), default=(0, 0))[1]
    if not lib:
        raise ValueError("the storage area has no folder 'lib'")
    if names.get(lib):
        raise ValueError("the folder 'lib' is or was in use: take the backup from before the first patch")
    marker = area[:12]  # every erased block starts with the same mark
    free = [o for o in range(0, len(area), BLOCK)
            if area[o:o + 12] == marker and area[o + 12:o + BLOCK] == b"\xff" * (BLOCK - 12)]
    if struct.unpack_from("<HH", marker) != (0x1985, 0x2003) or not free:
        raise ValueError("no empty block in the storage area")
    now, new = 1798243200, b""  # a fixed time, so the same input gives the same output
    for n, (name, data) in enumerate(files, 1):
        for v, o in enumerate(range(0, len(data), 4096), 1):
            new += inode(top + n, v, len(data), o, data[o:o + 4096], now)
        new += dirent(lib, n, top + n, name.encode(), now)
    if len(new) > BLOCK - 12:
        raise ValueError("too big for one block")
    return free[-1] + 12, new


def main(src, dst, built="prebuilt"):
    img = bytearray(open(src, "rb").read())
    if system_sha256(img) != SYSTEM_SHA256:
        sys.exit("This is not a full backup (16 MiB) of the firmware version the add-on was made for.\n"
                 "Do not flash anything. See docs/other-firmware.md.")
    paths = [f"{built}/libhudlog.so", "sdDongle", f"{built}/hudlinkd"]
    files = [(os.path.basename(p), open(os.path.join(HERE, p), "rb").read()) for p in paths]
    try:
        at, new = add_files(bytes(img[START:END]), files)
    except ValueError as e:
        sys.exit(f"Not patched: {e}")
    at += START
    img[at:at + len(new)] = new
    with open(dst, "xb") as f:
        f.write(img)
    print(f"{len(new)} bytes added at {at:#x}\nmd5 of {dst}: {hashlib.md5(img).hexdigest()}")


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    main(*sys.argv[1:])
