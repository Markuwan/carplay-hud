# CarPlay HUD

Turn-by-turn directions from **Google Maps** and **A Better Routeplanner** on a cheap head-up display,
while the iPhone stays on wireless CarPlay.

```
iPhone ──(wireless CarPlay, 5 GHz)──► CarPlay dongle ──(USB)──► car screen, as before
   │ Bluetooth: notifications              │ 5 GHz Wi-Fi: directions
   ▼                                       ▼
ESP32-C5 ◄─────────────────────────────────┘
   └──────── Bluetooth ────► head-up display
```

The HUD shows the turn arrow, the distance, the next street, lanes, and the remaining time and distance.
Calls and messages appear on its text line for a moment. Nothing in the car is changed, and nothing is wired
to it: the dongle sits in the CarPlay USB port, the ESP32 and the HUD only need power.

**How it works:** a car with a digital cluster can ask the iPhone for the directions as data. Most cars
don't, and neither does a wireless dongle. A small add-on in the dongle's original firmware asks for them and
passes them on to an ESP32, which translates them for the HUD. More in
[docs/how-it-works.md](docs/how-it-works.md).

## Read this first

- **It is tested on one dongle, one HUD and one car** (Opel Corsa F e, 2022). It worked there on real drives
  with both apps.
- **You flash your dongle, and that can break it.** The add-on fits exactly one firmware version, and the
  patch tool refuses any other. Make a backup first and keep it.
- This repo does **not** contain the dongle's firmware. You patch a backup of your own dongle.
- Mount the HUD so that it doesn't block your view, and don't set things up while driving.
- **Speed camera warnings are off.** The HUD box can show those of the Blitzer.de app, but using them while
  driving is forbidden in some countries, for example in Germany. Check the law before you turn them on.

## What you need

| Part | Details |
|---|---|
| CarPlay dongle | Carlinkit "Calin Mini Ultra" (chip Ingenic X1600EN, 16 MB flash), firmware `202610131040CA` |
| Head-up display | "C1 Navigation" type, used with the WiiYii app; its Bluetooth name starts with `WYHUD` |
| ESP32-C5 board | chip revision 1.0 or later. It must be a C5: the dongle's Wi-Fi is 5 GHz only, and the usual ESP32 boards have only 2.4 GHz |
| Power | 5 V USB for the ESP32 in the car |
| iPhone | tested with iOS 27.2 |
| Linux PC | for flashing; other systems are not tested |

## Build it

The full guide with every command: **[docs/build.md](docs/build.md)**. In short:

1. Flash the ESP32-C5 and see the demo route on the HUD.
2. Back up the dongle, patch the backup, flash it.
3. Give the ESP32 the dongle's Wi-Fi name and password, and pair the iPhone.

## What is in here

| Folder | What |
|---|---|
| [`hud-firmware/`](hud-firmware/README.md) | Firmware for the ESP32-C5 (ESP-IDF 5.5) |
| [`dongle/`](dongle/README.md) | The add-on, its helper program, the patch tool, tests, and the finished files from our car |
| [`docs/how-it-works.md`](docs/how-it-works.md) | The path of the directions, message format, findings from real drives |
| [`docs/hud-protocol.md`](docs/hud-protocol.md) | Bluetooth protocol and symbols of the HUD |
| [`docs/other-firmware.md`](docs/other-firmware.md) | What to do if your dongle has another firmware version |

## Known limits

- The HUD has no "slight left" and no roundabout symbol. The text line says it instead.
- No speed limit: the iPhone doesn't send it.
- Apple Maps sends directions the same way, but we have not tried it.

## Thanks

- [CatPlay](https://github.com/catplay-labs/catplay), open firmware for these dongles. We use its flash
  tool. None of its code is in this repo.
- [ClearHUD](https://github.com/Jondude1/ClearHUD), whose author worked out the HUD's Bluetooth protocol.
  We wrote our own version from the description.

## Licence

[MIT](LICENSE). One file, `hud-firmware/main/ancs_client.c`, comes from an ESP-IDF example and is under the
[Apache License 2.0](LICENSES/Apache-2.0.txt). The finished helper program in `dongle/prebuilt/` contains parts of
[musl](LICENSES/musl.txt).

This is a private hobby project. It has nothing to do with Apple, Carlinkit, Google, Iternio, Blitzer.de,
WiiYii or Opel. All names belong to their owners.
