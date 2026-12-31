# The HUD: protocol and symbols

For the "C1 Navigation" head-up display that is used with the WiiYii app (Bluetooth name `WYHUD…`). The protocol comes
from [ClearHUD](https://github.com/Jondude1/ClearHUD). The symbols are checked one by one on our HUD, and some
differ from the names given there.

## Bluetooth

- Service `0xFEE9`, write characteristic `d44bc439-abfd-45a2-b575-925416129600`, write without response. No
  pairing. The HUD takes one connection.
- Packets go out in pieces of (MTU − 3) bytes, 50 ms apart. We ask for an MTU of 80.
- After each packet we wait 100 ms. ClearHUD waits 15 ms, but then our HUD often missed the camera packet that came
  right after a text.
- Everything is sent again every 2 s while a route is active.
- Packet: `^` + base64(frame) + `$`.
  Frame: `31 30 | sum_hi sum_lo | 07 | cmd | payload`. The sum is the 16-bit total of all frame bytes except the
  two sum bytes. Numbers are big-endian.

| cmd | Meaning | Payload |
|---|---|---|
| 1 | next turn | icon u16, metres low u16, `01`, metres high u16, icon of the turn after it u16 |
| 3 | speed camera | `00 00 00` clears it, `01` + metres u16 shows it |
| 4 | lanes | 12 bytes, one per lane: kind, `+0x80` = take this lane, `0x0F` = empty |
| 6 | text line | length byte + text in GB2312; 20 characters are shown |
| 9 | trip | hours, minutes, distance left in 100 m units u16 |

We know no command for the speed or a speed limit. The large "0 KM/H" comes from the HUD itself.

The text has no ä, ö, ß or Polish letters, so the firmware spells them out (ä → ae, ß → ss, ł → l). Arrow characters
and the backslash don't show either.

## Turn symbols

| Number | Symbol |
|---|---|
| 2, 21, 25 | left |
| 3, 22, 26 | right |
| 5 | slight right |
| 6 / 7 | sharp left / sharp right |
| 8, 24 | U-turn left |
| 19, 28 | U-turn right |
| 11 | keep right (branch to the upper right) |
| 12 | merge |
| 13 | parking |
| 14 | toll |
| 15 | arrive (chequered flag) |
| 16 | tunnel |
| all others from 0 to 255 | straight |

There is **no slight left and no roundabout**. We also tried 259 to 261.

## Lanes

A small row above the arrow. The lanes to take are green. If no lane is marked, the whole row stays empty.
Kinds: 0 straight; 1 and 11 left; 3, 8, 12 and 14 right; 5 U-turn; the others up to 14 straight. There are no combined arrows.

## From the iPhone's turn to the symbol

`hudnav_icon()` in `hud-firmware/components/hudcore/hudnav.c`:

| Turn type from the iPhone (iAP2 ManeuverType) | HUD |
|---|---|
| 1 left, 20 end of road left | left |
| 49 slight left | straight, with `<-` in front of the street |
| 13 keep left, 22 highway exit left, 52 change highway left | left, with `<-` in front of the street |
| 2 right, 21 end of road right | right |
| 50 slight right, 53 change highway right | slight right |
| 14 keep right, 23 highway exit right, 8 off ramp | keep right |
| 9 on ramp | merge |
| 47 sharp left / 48 sharp right | sharp left / sharp right |
| 4, 18, 26 U-turn | U-turn, right when driving on the left |
| 6, 7, 19, 28 to 46 roundabout | straight; with 28 to 46 the text "Roundabout exit 1" to "19" |
| 10, 12, 24, 25, 27 arrive, end of navigation | arrive |
| 5 continue, 11 proceed to route, all others | straight |
