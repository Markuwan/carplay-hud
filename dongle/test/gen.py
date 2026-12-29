#!/usr/bin/env python3
"""Makes build/msgs.h: a made-up car's identification and route messages, for the fake iPhone and the PC test."""
import os
import struct

from drives import msg, p, s, u16

car = msg(0x1D01, p(0, s("Test Radio")), p(1, s("Test 46")), p(2, s("Test")), p(3, s("TEST")),
          p(4, s("1.0.0")), p(5, s("1.1.0")),
          p(6, u16(20480, 20482, 59906, 19969, 19971, 19973, 44544, 44546, 44547, 16724, 16726, 16727, 16729, 65531, 43526)),
          p(7, u16(20481, 19977, 19978, 19972, 44545, 65530, 65532, 16728, 16725, 59904, 59905)),
          p(8, b"\2"), p(9, u16(0)),
          p(10, p(0, b"\1") + p(1, s("com.example.car")) + p(2, b"\0") + p(4, b"")),
          p(12, s("en")), p(13, s("en")),
          p(16, p(0, u16(512)) + p(1, s("USB Host Transport")) + p(2, b"") + p(3, b"\1") + p(4, b"")),
          p(17, p(0, u16(0)) + p(1, s("TEST CAR")) + p(3, bytes(6))),
          p(20, p(0, u16(1)) + p(1, s("Vehicle Information")) + p(6, s("TEST CAR"))),
          p(22, p(0, u16(1)) + p(1, s("Location Information")) + p(17, b"") + p(18, b"") + p(20, b"")),
          p(34, s("0123456789abcdef")))
# the same car, but one that shows turns itself
i = car.index(p(34, s("0123456789abcdef")))
own = car[:i] + p(30, p(0, u16(7)) + p(1, s("Cluster"))) + car[i:]
own = own.replace(u16(65531, 43526), u16(0x5200, 0x5203)).replace(u16(59904, 59905), u16(0x5201, 0x5202))
own = own[:2] + u16(len(own)) + own[4:]

route = [
    msg(0x5201, p(0, u16(5001)), p(1, b"\1"), p(2, b"\0"), p(3, s("Hauptstraße")), p(6, struct.pack(">Q", 600)),
        p(7, struct.pack(">I", 4300)), p(10, struct.pack(">I", 258)), p(13, u16(0)), p(14, u16(3)),
        p(19, s("Google Maps")), p(20, b"\1")),
    msg(0x5202, p(0, u16(5001)), p(1, u16(0)), p(2, s("Rechts abbiegen")), p(3, b"\2"), p(4, s("Bahnhofstraße")),
        p(5, struct.pack(">I", 900)), p(8, b"\0"), p(9, b"\0"), p(11, struct.pack(">h", 90))),
    msg(0x5202, p(0, u16(5001)), p(1, u16(1)), p(3, b"\1"), p(4, s("Am Markt")), p(5, struct.pack(">I", 300)),
        p(8, b"\0"), p(11, struct.pack(">h", -90))),
    msg(0x5204, p(0, u16(5001)), p(1, u16(0)),
        p(2, p(0, u16(0)) + p(1, b"\0") + p(2, struct.pack(">h", 0))),
        p(2, p(0, u16(1)) + p(1, b"\2") + p(2, struct.pack(">h", 90)) + p(3, struct.pack(">h", 90)))),
    msg(0x5201, p(0, u16(5001)), p(2, b"\2"), p(10, struct.pack(">I", 120))),
    msg(0x5201, p(0, u16(5001)), p(2, b"\0"), p(3, s("Bahnhofstraße")), p(7, struct.pack(">I", 4042)),
        p(10, struct.pack(">I", 300)), p(13, u16(1))),
    msg(0x5201, p(0, u16(5001)), p(1, b"\2")),
    msg(0x5201, p(0, u16(5001)), p(1, b"\0")),
]


def arr(name, b):
    return f"static const unsigned char {name}[] = {{{','.join(map(str, b))}}};\n"


os.makedirs("build", exist_ok=True)
with open("build/msgs.h", "w") as f:
    f.write(arr("car_ident", car) + arr("own_ident", own))
    for n, r in enumerate(route):
        f.write(arr(f"route{n}", r))
    f.write(f"#define ROUTES {len(route)}\nstatic const unsigned char *const routes[] = {{{','.join(f'route{n}' for n in range(len(route)))}}};\n"
            f"static const unsigned route_len[] = {{{','.join(str(len(r)) for r in route)}}};\n")
