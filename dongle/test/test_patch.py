"""The patch tool on a made-up storage area: the files can be read back, and nothing else changes."""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import patch  # noqa: E402

head = struct.pack("<HHI", 0x1985, 0x2003, 12)
mark = head + struct.pack("<I", patch.crc(head))


def area(*blocks):
    return b"".join((mark + b).ljust(patch.BLOCK, b"\xff") for b in blocks)


def refused(a, files):
    try:
        patch.add_files(a, files)
    except ValueError:
        return True


lib = patch.dirent(1, 1, 7, b"lib", 0) + patch.inode(9, 1, 3, 0, b"abc", 0)
files = [("one", os.urandom(9000)), ("two", b"x")]
a = area(lib, b"", b"")
at, new = patch.add_files(a, files)
assert at == 2 * patch.BLOCK + 12 and a[at:at + len(new)] == b"\xff" * len(new)
a = a[:at] + new + a[at + len(new):]
names, data = {}, {}
for _, kind, n in patch.nodes(a):
    if kind == 0xE001 and struct.unpack_from("<I", n, 12)[0] == 7:
        names[n[40:].rstrip(b"\xff")[:n[28]].decode()] = struct.unpack_from("<I", n, 20)[0]
    elif kind == 0xE002:
        assert patch.crc(n[68:]) == struct.unpack_from("<I", n, 60)[0]
        i, off = struct.unpack_from("<I", n, 12)[0], struct.unpack_from("<I", n, 44)[0]
        data[i] = data.get(i, b"")[:off] + n[68:]
assert {k: data[i] for k, i in names.items()} == dict(files) and min(names.values()) == 10
assert refused(a, files)                             # patched before
assert refused(area(lib, b"\0"), files)              # no empty block
assert refused(area(b"", b""), files)                # no folder
assert refused(area(lib, b""), [("big", bytes(40000))])
assert patch.system_sha256(bytes(100)) is None
print("patch tool test passed")
