#!/usr/bin/env python3
"""Desk test without a dongle: the PC stands in for it and plays a made-up drive to the HUD box.

  python3 play.py            at real speed, about 6 minutes
  python3 play.py 4          four times as fast

The HUD box must be in a 5 GHz network that the PC itself opens (hotspot). Runs the same helper
program as the dongle, so it needs gcc and Linux. Ctrl-C ends it.
"""
import os
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "test"))
from drives import drive  # noqa: E402

speed = float(sys.argv[1]) if len(sys.argv) > 1 else 1.0
with tempfile.TemporaryDirectory() as tmp:
    prog, pipe, status = f"{tmp}/hudlinkd", f"{tmp}/pipe", f"{tmp}/status"
    subprocess.run(["gcc", "-O1", "-o", prog, f"{HERE}/hudlinkd.c"], check=True)
    os.mkfifo(pipe)
    open(status, "w").close()
    helper = subprocess.Popen([prog, pipe, "7200", status])
    try:
        f = os.open(pipe, os.O_RDWR)
        print("waiting for the HUD box ...", flush=True)
        while "connected" not in open(status).read():
            if helper.poll() is not None:
                sys.exit("the helper stopped, is port 7200 in use?")
            time.sleep(0.2)
        print("connected, the drive starts", flush=True)
        now = 0.0
        for t, m in drive("Test Maps", 20, True):
            time.sleep((t - now) / speed)
            now = t
            os.write(f, struct.pack("<H", len(m)) + m)
        print("arrived, Ctrl-C ends the program", flush=True)
        helper.wait()
    except KeyboardInterrupt:
        pass
    finally:
        helper.kill()
