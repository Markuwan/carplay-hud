# Firmware for the HUD box

For an ESP32-C5 with ESP-IDF 5.5. Building and setting up: [docs/build.md](../docs/build.md).

What it does, all on one radio:

- **Dongle → ESP32 (5 GHz Wi-Fi):** receives the directions
- **iPhone → ESP32 (Bluetooth, ANCS):** receives notifications
- **ESP32 → HUD (Bluetooth):** sends what changed at once, and everything again every 2 s

A classic ESP32 can run it too, but only for notifications: it has no 5 GHz Wi-Fi.

## Options

`idf.py menuconfig`, menu "HUD box":

| Option | Default |
|---|---|
| Bluetooth name shown on the iPhone | `CarPlay HUD` |
| German texts on the HUD | off |
| Speed camera warnings from Blitzer.de | off. Forbidden while driving in some countries, check the law first |

## What shows on the text line

For 6 s in place of the street, while the arrow stays:

- calls, until they end: `CALL <caller>`
- messages: `MSG <sender>`
- Home Assistant: the title of the notification
- with the option on: Blitzer.de warnings, with the camera symbol and the distance

Everything else is only written to the USB log, **with its full text**. Keep that in mind before you share a log.

iOS sends all old notifications again after a reconnect. The firmware ignores the first 3 s after connecting, and drops
three or more that arrive at once.

## Test console

On the port marked UART, `idf.py -p /dev/ttyUSB0 monitor`. `help` lists everything:

```text
demo on                  demo route
demo off                 only what you type; it is repeated every 2 s
route                    back to the real route (always on after a start)
wifi NAME PASSWORD       the dongle's Wi-Fi; no spaces in the name
turn 2 300               symbol 2 (left), 300 m; optional third number: the turn after it
text Hello               text line
cam 300                  camera symbol, 300 m; cam 0 removes it
record                   print the recorded Blitzer.de warnings
lanes L* S S R           lanes: S L R U SR or 0-15, * = take this one; lanes 15 clears them
trip 600 8000            10 min and 8 km left
```

## Recorder

With camera warnings on, the board keeps every Blitzer.de message and what it sent to the HUD for it, and when the HUD
was gone. It survives unplugging and holds 60 KB; then the oldest lines go. `record` prints it. The number in front is
the seconds since the last `start`. Calls and other notifications are not recorded.

## Layout

| Path | What |
|---|---|
| `components/hudcore/` | the logic in plain C, without ESP-IDF: HUD packets, directions, notifications, texts |
| `main/` | Bluetooth, Wi-Fi, console and display loop |
| `test/` | tests for the logic on the PC: `make -C hud-firmware/test` |
