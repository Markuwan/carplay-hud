# How it works

## Getting the directions

Apps with turn-by-turn directions give them to iOS, and iOS can send them to a car as data ("route guidance",
over Apple's accessory protocol iAP2). The car has to say that it can show them. The dongle, which plays the
car towards the iPhone, passes on what the real car says, and most cars say nothing about this.

The add-on (`dongle/hudlog.c`) is loaded into the dongle's main program and changes three things on the
Wi-Fi link to the iPhone:

1. **Identification (`0x1D01`):** it adds a display for route guidance, and the messages for it. If the car already
   has one, it changes nothing.
2. **After the login:** it asks for route guidance (`0x5200`).
3. **Answers (`0x5201` to `0x5204`):** it hands them to the helper instead of the car, which didn't ask for them.

If the iPhone refuses the changed identification, the add-on sends the original one and stays out of the way.
It never waits for the helper: if the helper hangs or crashes, CarPlay goes on.

| Message | Content |
|---|---|
| `0x5201` | state, current street, time and distance left, distance to the turn, numbers of the next turns |
| `0x5202` | one turn: number, type, street after it, angle, driving side |
| `0x5204` | lanes for one turn: direction and which ones to take |

There is no speed limit and no speed camera in these messages.

## From the dongle to the ESP32

The helper `hudlinkd` listens on TCP port 7200. Every message goes out as a 16-bit length (little-endian) and then
the message as the iPhone sent it, starting with `40 40`.

- Length 0 is a sign of life, every 5 s.
- `0x1D00` means "forget the route". It comes when the iPhone connects or leaves.
- A new client first gets `0x1D00`, then the current turns, lanes and route. So the ESP32 can start later than the
  dongle.
- It serves two clients. A third one replaces the oldest.

The dongle gives itself as the DNS server when it hands out addresses. The ESP32 uses that as its address, so
nothing has to be set.

Anybody who is in the dongle's Wi-Fi can read these messages, so don't hand out its password.

## What the ESP32 does with it

The rules are in `hud-firmware/components/hudcore/hudroute.c`. They come from recorded drives:

| What we saw | What the HUD does |
|---|---|
| Every update holds all known values | the last update is the whole state |
| Google Maps sends an update at least every 2.5 s while driving, ABRP only when something changes (up to 30 s apart) | silence doesn't end a route, but 15 s without a sign of life does |
| A new route calculation is "no route" for under a second, then turn numbers start at 0 again | the last turn stays for up to 5 s |
| A new turn arrives up to 73 ms before its distance | it waits up to 300 ms for the distance |
| Google Maps sends no distance until the car moves | straight arrow with 0 m |

The HUD has no command to remove the arrow. At the end of a route it gets a straight arrow with 0 m and the
text "No route".

## Notifications

They don't come through the dongle. iOS sends every notification to a paired Bluetooth accessory (ANCS). The ESP32
shows only some of them, see [hud-firmware/README.md](../hud-firmware/README.md).

## The dongle often starts twice

Some cars give the USB port power for about 11 s, take it away and give it again. That's why the start script
allows eight short starts before it switches the add-on off. Three were too few in our car.

## Where the files are on the dongle

The system is read-only. But its own start script runs a file named `sdDongle` from the folder `/usr/data/lib` if there is one,
and that folder is on the small writable part of the flash. The patch tool puts the three files there,
in an empty block, and leaves everything else as it is.
