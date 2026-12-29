"""Plays made-up drives through the helper and checks what a client gets.
  test_link.py <work folder> <helper command...>
"""
import os
import socket
import struct
import subprocess
import sys
import time

from drives import DRIVES

work, cmd = sys.argv[1], sys.argv[2:]
pipe, status, port = f"{work}/pipe", f"{work}/status.txt", 7200
FORGET = bytes.fromhex("404000061d00")
bad = 0


def check(ok, what):
    global bad
    bad += not ok
    print("ok   " if ok else "FAIL ", what, flush=True)


def start():
    p = subprocess.Popen(cmd + [pipe, str(port), status])
    for _ in range(100):
        try:
            socket.create_connection(("127.0.0.1", port), 1).close()
            return p
        except OSError:
            time.sleep(0.05)
    sys.exit("FAIL  the helper does not listen")


def client():
    s = socket.create_connection(("127.0.0.1", port), 5)
    s.settimeout(8)
    return s


def exact(s, n):
    b = b""
    while len(b) < n:
        part = s.recv(n - len(b))
        if not part:
            raise ConnectionError
        b += part
    return b


def get(s):
    return exact(s, struct.unpack("<H", exact(s, 2))[0])


def get_msg(s):
    while not (m := get(s)):
        pass
    return m


def put(f, m):
    data = struct.pack("<H", len(m)) + m
    while True:
        try:
            assert os.write(f, data) == len(data)
            return
        except BlockingIOError:
            time.sleep(0.001)


def number(m):
    p = 6
    while p < len(m):
        n, i = struct.unpack_from(">HH", m, p)
        if i == 1:
            return int.from_bytes(m[p + 4:p + n], "big")
        p += n


def expected_start(sent):
    """what a client that connects now must get, worked out from everything sent so far"""
    turns, lanes, update = {}, {}, None
    for m in sent:
        kind = m[4:6].hex()
        if kind == "1d00" or kind == "5201" and number(m) == 0:
            turns, lanes, update = {}, {}, None
        if kind == "5201":
            update = m
        elif kind in ("5202", "5204"):
            (turns if kind == "5202" else lanes)[number(m)] = m
    return {FORGET, *turns.values(), *lanes.values(), *([update] if update else [])}


os.mkfifo(pipe)
helper = start()
fifo = os.open(pipe, os.O_RDWR | os.O_NONBLOCK)
sent = []
for name, timed in DRIVES.items():
    drive = [m for _, m in timed]
    a = client()
    first = get_msg(a)
    for _ in expected_start(sent) - {FORGET}:
        get_msg(a)
    got = []
    for i, m in enumerate(drive):
        put(fifo, m)
        sent.append(m)
        got.append(get_msg(a))
    check(first == FORGET and got == drive, f"{name}: all {len(drive)} messages arrive unchanged and in order")
    # everything at once, as fast as the pipe takes it
    for m in drive:
        put(fifo, m)
        sent.append(m)
    check([get_msg(a) for _ in drive] == drive, f"{name}: again in one burst")
    a.close()
    # somebody who connects in the middle of the drive, at 40 places
    late = True
    for i, m in enumerate(drive):
        put(fifo, m)
        sent.append(m)
        if i % (len(drive) // 40) == 0:
            time.sleep(0.02)
            b = client()
            want = expected_start(sent)
            have = [get_msg(b) for _ in want]
            late = late and set(have) == want and have[0] == FORGET
            b.close()
    check(late, f"{name}: 40 late clients get the current route")

a = client()
for _ in expected_start(sent):
    get_msg(a)
t = time.time()
check(get(a) == b"" and time.time() - t < 6, "sign of life within 6 s")

b, c = client(), client()  # one more than it takes: the oldest goes
time.sleep(0.1)
put(fifo, drive[0])
gone = 0
for s in (a, b, c):
    try:
        while get_msg(s) != drive[0]:
            pass
    except (ConnectionError, OSError):
        gone += 1
check(gone == 1, "a third client replaces the oldest one")

second = subprocess.run(cmd + [pipe, str(port), status], timeout=20)
check(second.returncode == 1 and helper.poll() is None, "a second copy stops, the first goes on")
put(fifo, drive[1])
ok = 0
for s in (a, b, c):
    try:
        while get_msg(s) != drive[1]:
            pass
        ok += 1
    except (ConnectionError, OSError):
        pass
check(ok == 2, "both clients still get messages")

slow = client()  # never reads
t = time.time()
for _ in range(6000000 // sum(map(len, drive))):  # more than the network buffers hold
    for m in drive:
        put(fifo, m)
fresh = client()
check(get_msg(fresh) == FORGET and helper.poll() is None, f"a client that never reads stops nobody ({time.time() - t:.1f} s)")
text = open(status).read()
check("ready" in text and "send failed" in text and "port is taken" in text and len(text.splitlines()) <= 301, "status file")
helper.kill()
sys.exit(bad != 0)
