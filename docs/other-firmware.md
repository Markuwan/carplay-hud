# Another dongle or firmware version

The add-on hooks three functions of the dongle's main program (`/usr/bin/sdDongle`) at fixed addresses. They
are right for version `202610131040CA` only:

| Function | Address |
|---|---|
| receives a message from the iPhone over Wi-Fi | `0x00444568` |
| sends a message to the iPhone (`iAP2LinkQueueSendData`) | `0x00456b5c` |
| the iPhone has left (`iap2_wifi_stop`) | `0x0044512c` |

There are two safety nets. `patch.py` compares the checksum of the read-only system and refuses another one. And
at every start the add-on compares the first four instructions of each function; if they differ, it does nothing.

**Don't remove these checks to try your luck.** To support another version:

1. Make a backup, cut out the system and unpack it (see [dongle/README.md](../dongle/README.md)).
2. Find the three functions in the new `sdDongle` with a disassembler. Put the addresses and the first four
   instructions into `hudlog.c`. The first four instructions must not contain a jump and may only use
   the address in register `t9`.
3. The emulator test in `dongle/test/fake.c` uses more addresses of the same program. Adapt them, and flash only
   when `test/run.sh` passes with your unpacked system.
4. Add the new checksum to `patch.py`.

Please never upload a backup or an unpacked system, here or elsewhere. It isn't ours to share, and it can contain
your data. The version number and the checksum that you see are enough for an issue.
