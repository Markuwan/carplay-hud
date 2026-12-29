# Build guide

Take your time, and do the steps in this order. Steps 1 and 2 are harmless. Step 4 is the one that can break
the dongle.

You need Linux, Python 3.12 or later, `pipx`, `7z`, `curl`, `nc` and [ESP-IDF 5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32c5/get-started/)
(we used 5.5.6). ESP-IDF must be installed for the `esp32c5`.

## 1. The HUD box

Plug the ESP32-C5 into the PC, at the port marked UART ([photo](images/esp32-c5.jpg), left port).

```bash
. ~/esp/esp-idf/export.sh
cd hud-firmware
idf.py set-target esp32c5
idf.py menuconfig          # optional: menu "HUD box", for German texts and other options
idf.py -p /dev/ttyUSB0 build flash monitor
```

Switch the HUD on. Close the WiiYii app on your phone, because the HUD takes only one connection. Type this
into the monitor:

```text
demo on
```

Arrows, distances and street names must change on the HUD. `route` ends the demo. Ctrl-] leaves the monitor.

**iPhone:** Settings → Bluetooth → "CarPlay HUD", then allow the notifications. If the name isn't there,
connect once with an app such as nRF Connect. Calls now show on the HUD.

## 2. Is it the right dongle?

Plug the dongle into the PC. Its Wi-Fi starts with `VehiConn_`. Join it with the PC (you are offline
meanwhile) and ask for the version:

```bash
curl http://192.168.50.100/cgi-bin/getversion.cgi
```

The answer must contain `202610131040CA`. **Any other version: stop here** and read
[other-firmware.md](other-firmware.md). Don't share the full answer, it can contain a serial number. Never accept an
online update of the dongle later on: it would remove the add-on or change the version.

You don't have to open the dongle. This is only to show what is inside ours, an Ingenic X1600EN:

<img src="images/dongle-chip.jpg" alt="Opened dongle with the Ingenic X1600EN chip" width="350">

## 3. Backup and patch

Download CatPlay's flash tool while you are online. It starts a small recovery system on the dongle over
USB, without writing to its flash.

```bash
curl -LO https://github.com/catplay-labs/catplay/releases/download/v0.39.0/x1600-aic8800d80.7z
echo "f7c172c4fb2ba7df6b68e6c49f5a6f5f7db9861319b1186efb356565aa810b1f  x1600-aic8800d80.7z" | sha256sum -c
7z x x1600-aic8800d80.7z -oflashtool
cd "$(dirname "$(find "$PWD/flashtool" -name wizard.py)")"
pipx run wizard.py --help          # loads what the tool needs, while you are online
pipx run uploader.py --help
```

Stay in this folder. Join the dongle's Wi-Fi again, with the dongle on the PC's USB port:

```bash
pipx run wizard.py --preset carlinkit --no-flash
```

> **Never leave out `--no-flash`.** Without it, the tool installs CatPlay.

The dongle now answers at 192.168.51.2, over USB. Make the backup:

```bash
pipx run uploader.py --host 192.168.51.2 --exec-cmd "carlinkit_otalib backup /tmp/stock.bin; md5sum /tmp/stock.bin"
pipx run uploader.py --host 192.168.51.2 --download ~/stock.bin /tmp/stock.bin
md5sum ~/stock.bin; ls -l ~/stock.bin
```

Both sums must be the same, and the file must have 16777216 bytes. **Copy `stock.bin` to a second place.** It is your
only way back, and it can hold your pairing data, so don't publish it.

Patch a copy of it (`path/to/carplay-hud` is this repo):

```bash
python3 path/to/carplay-hud/dongle/patch.py ~/stock.bin ~/patched.bin
```

The tool prints the md5 sum of `patched.bin`. It changes one empty block and nothing else. It stops if the
version is wrong.

## 4. Flash the dongle

From here until the last check, **don't unplug the dongle, and don't let the PC sleep.**

```bash
pipx run uploader.py --host 192.168.51.2 --exec-cmd "rm -f /tmp/stock.bin"
pipx run uploader.py --host 192.168.51.2 /tmp/fw.bin ~/patched.bin
pipx run uploader.py --host 192.168.51.2 --exec-cmd "md5sum /tmp/fw.bin"
```

Go on only if this is the sum of `patched.bin`. Then write it, and read it back:

```bash
pipx run uploader.py --host 192.168.51.2 --exec-cmd "umount /persist; carlinkit_otalib flash_nosign /tmp/fw.bin"
pipx run uploader.py --host 192.168.51.2 --exec-cmd "rm /tmp/fw.bin; carlinkit_otalib backup /tmp/check.bin; md5sum /tmp/check.bin"
```

- **Same sum again:** good. Restart it:
  `pipx run uploader.py --host 192.168.51.2 --exec-cmd "reboot"`
- **Another sum:** don't unplug and don't restart. Repeat step 4 from the upload.

Never use `wizard.py --fw` for this file: it changes the image.

**Check:** wait two minutes, join the dongle's Wi-Fi, then:

```bash
nc -d -w 3 192.168.50.100 7200 | xxd
```

It must show `0600 4040 0006 1d00`. The helper runs.

## 5. Connect the two

In the monitor of the ESP32 (`idf.py -p /dev/ttyUSB0 monitor`):

```text
wifi VehiConn_XXXX PASSWORD
```

Use your dongle's Wi-Fi name and password. The board remembers them. It must log `connected to the dongle`.

## 6. In the car

Plug in the dongle, the ESP32 and the HUD. Start CarPlay and then a route in Google Maps or ABRP. The first
arrow shows a few seconds later. Google Maps sends the distance only once the car moves; until then the
arrow points straight ahead with 0 m.

If you can, power the ESP32 and the HUD from the same socket, so they start and stop together.

## If something doesn't work

| What you see | What it means |
|---|---|
| "No dongle" on the HUD | The ESP32 has no connection to the dongle: check its Wi-Fi name and password. After power-up it can take up to a minute. |
| "No route" on the HUD | The connection is fine, but no route is running |
| "No route" although a route is running | Unplug the dongle, plug it in again and leave it on for more than a minute. After eight starts in a row of less than a minute, the add-on switches itself off until the dongle has run for a minute. |
| CarPlay itself misbehaves | Go back to the original firmware, see below |

The dongle's log download contains `hud.log` and `hudlinkd.txt` with a few lines per start:

```bash
curl -o dongle-log.zip 'http://192.168.50.100/cgi-bin/minizip.cgi?logID=run1&'
```

The other files in it hold private data, such as device names and addresses. Never post the whole file.

## Way back

Run `pipx run wizard.py --preset carlinkit --no-flash` as in step 3, then step 4 with `stock.bin` in place of
`patched.bin`.

If the dongle doesn't start any more, its chip still has a USB boot mode. `lsusb` then shows
`a108:eaef`. Use `pipx run wizard.py --already-fel --no-flash`, then step 4 with `stock.bin`. We have not needed this yet.
