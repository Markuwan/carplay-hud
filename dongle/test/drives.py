"""Made-up drives as the iAP2 messages an iPhone sends: route update 0x5201, turn 0x5202, lanes 0x5204.
Streets and routes are invented. The way the messages follow each other is taken from real drives."""
import struct


def p(i, data):
    return struct.pack(">HH", len(data) + 4, i) + data


def msg(i, *params):
    b = b"".join(params)
    return struct.pack(">HHH", 0x4040, len(b) + 6, i) + b


def s(t):
    return t.encode() + b"\0"


def u16(*v):
    return b"".join(struct.pack(">H", x) for x in v)


def u32(v):
    return struct.pack(">I", v)


# turn type, angle, street after the turn, metres before the turn
ROUTE = [(2, 90, "Station Road", 400), (1, -90, "Market Street", 700), (49, -40, "Mill Lane", 300),
         (29, 90, "Harbour Way", 500), (13, -20, "Old Bridge", 350), (50, 40, "Park Avenue", 450),
         (9, 30, "A2 North", 600), (23, 30, "Exit 12", 1500), (4, 180, "Ring Road", 300), (12, 0, "", 200)]


def turn(n, kind, angle, road):
    return msg(0x5202, p(0, u16(5001)), p(1, u16(n)), p(3, bytes([kind])), p(4, s(road)), p(8, b"\0"),
               p(9, b"\0"), p(11, struct.pack(">h", angle)))


def lanes(n, angle):
    def lane(i, status, a):
        return p(2, p(0, u16(i)) + p(1, bytes([status])) + p(2, struct.pack(">h", a)))
    return msg(0x5204, p(0, u16(5001)), p(1, u16(n)), lane(0, 0, -angle), lane(1, 0, 0), lane(2, 2, angle))


def drive(app, step, with_lanes, times=1):
    """[(seconds, message)] at 50 km/h, one update every `step` metres. More rounds: a reroute each time."""
    t, out = 0.0, []
    for _ in range(times):
        out.append((t, msg(0x5201, p(0, u16(5001)), p(1, b"\0"))))  # no route: turn numbers start again
        t += 0.5
        left, road = sum(r[3] for r in ROUTE), "Home Street"
        for n, (kind, angle, name, length) in enumerate(ROUTE):
            for k in range(0 if n == 0 else n + 3, n + 4):  # turns are announced four ahead
                if k < len(ROUTE):
                    out.append((t, turn(k, *ROUTE[k][:3])))
            if with_lanes and angle:
                out.append((t, lanes(n, angle)))
            coming = u16(n, n + 1) if n + 1 < len(ROUTE) else u16(n)
            for m in range(length, 0, -step):
                out.append((t, msg(0x5201, p(0, u16(5001)), p(1, b"\1"), p(3, s(road)),
                                   p(6, struct.pack(">Q", left * 36 // 500)), p(7, u32(left)), p(10, u32(m)),
                                   p(13, coming), p(16, u16(n)), p(18, bytes([with_lanes and angle != 0 and m <= 200])),
                                   p(19, s(app)))))
                t += min(step, m) / 13.9
                left -= min(step, m)
            road = name or road
        out.append((t, msg(0x5201, p(0, u16(5001)), p(1, b"\2"))))  # arrived
        t += 5
    return out


DRIVES = {"many updates, with lanes": drive("Test Maps", 20, True, 2),
          "few updates, no lanes": drive("Test Route", 100, False, 2)}
