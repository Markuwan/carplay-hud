# The dongle part

| File | What |
|---|---|
| `hudlog.c`, `ident.h` | The add-on, a library loaded into the dongle's main program. Asks the iPhone for directions and hands the answers on |
| `hudlinkd.c` | The helper program. Passes them on to the ESP32 over Wi-Fi, TCP port 7200 |
| `sdDongle` | Start script. Starts both, and leaves them out after eight short starts in a row |
| `patch.py` | Puts the three files into a copy of your backup |
| `build.py` | Builds the add-on and the helper with Zig |
| `prebuilt/` | The finished files that run in our car |
| `play.py` | Desk test: the PC plays a made-up drive to the ESP32 |
| `test/` | Tests on the PC and in an emulator |

## Prebuilt or your own build?

`patch.py` uses `prebuilt/` by default. **Only these files have been tested on a real dongle.** They were built
from the source here with GCC and musl.

A build with Zig is smaller and passes the same emulator tests, but has not run on a real dongle yet:

```bash
python3 -m venv venv
venv/bin/pip install ziglang==0.14.1
venv/bin/python build.py
python3 patch.py ~/stock.bin ~/patched.bin build
```

## Tests

On the PC only (gcc and Python):

```bash
sh test/run.sh
```

With the emulator, the add-on runs inside the original program from your own backup, with a fake iPhone. You need
`qemu-user`, `bubblewrap` and `squashfs-tools`:

```bash
dd if=~/stock.bin of=system.bin bs=65536 skip=50 count=152
unsquashfs -d ~/stock-root system.bin
venv/bin/python build.py test
sh test/run.sh ~/stock-root
sh test/run.sh ~/stock-root prebuilt
```

Everything runs sealed off and without network, and takes about a minute.

## Desk test without a dongle

Open a 5 GHz hotspot on the PC, give the ESP32 its name and password (`wifi NAME PASSWORD`), then:

```bash
python3 play.py
```
