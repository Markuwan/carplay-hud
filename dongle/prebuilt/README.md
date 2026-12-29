# Prebuilt files

These two files run in our car since 2026-12-28.

| File | sha256 |
|---|---|
| `hudlinkd` | `c1588d524008ccaf6a803ca340d0c049044b8ffe7a38260cce53ee255a886d4f` |
| `libhudlog.so` | `4dce01d20dcc590c0485388b7f608b6005bc7fee223d90ee613baf4f10cadde3` |

Built from `../hudlinkd.c` and `../hudlog.c` with GCC for MIPS32r2 (OpenEmbedded). `hudlinkd` contains parts of
[musl](../../LICENSES/musl.txt).
