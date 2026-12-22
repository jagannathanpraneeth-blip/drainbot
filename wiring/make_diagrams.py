"""
Draws the Drain Bot wiring pictures. Plain Python, nothing to install.

    python make_diagrams.py           write the four SVG files
    python make_diagrams.py --png     also make the PNG files (needs Microsoft Edge)
    python make_diagrams.py --check   check the pictures, change nothing

Pin numbers are read from ../DrainBot/config.h. Change a pin there, run this
again with --png, and every picture follows. The table in README.md is typed by
hand, and --check tells you if it no longer matches.

How --check works: it follows the drawn lines themselves (not the labels) to
find which terminals are really joined, then compares that with the list of
expected connections at the end of each picture's function.
"""
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONFIG = HERE.parent / "DrainBot" / "config.h"
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"

W = 1800                    # every picture is this wide
SMALL = 30                  # smallest text: 1/60 of the width

RED, BLACK = "#d0021b", "#111111"
PURPLE, ORANGE, BROWN = "#8e24aa", "#e86a00", "#7a4a2b"     # ENA, IN1+IN3, IN2+IN4
BLUE, GREEN, GREY = "#1565c0", "#2e7d32", "#7d7d7d"         # TRIG, ECHO, motor leads
YELLOW, PALE, BOARD, ESP = "#fff3c4", "#f4f4f4", "#ffffff", "#eaf2fb"


# ---------------------------------------------------------------- config.h
def read_pins():
    text = re.sub(r"//.*", "", CONFIG.read_text(encoding="utf-8"))
    return {n: int(v) for n, v in re.findall(r"\b(PIN_\w+)\s*=\s*(\d+)", text)}


def printed(gpio):
    """The name printed on a 30-pin ESP32 DevKit V1."""
    return {36: "VP", 39: "VN"}.get(gpio, f"D{gpio}")


# ---------------------------------------------------------------- text width
# Arial character widths (thousandths of the text size), used by the overlap check.
NARROW = {"i": 222, "j": 222, "l": 222, "'": 191, "I": 278, " ": 278, ".": 278, ",": 278,
          "/": 278, ":": 278, "f": 278, "t": 278, "r": 333, "(": 333, ")": 333, "-": 333,
          '"': 355, "J": 500, "+": 584, "=": 584, "m": 833, "M": 833, "W": 944, "w": 722}


def text_width(s, size, bold):
    total = 0
    for ch in s:
        if ch in NARROW:
            total += NARROW[ch]
        elif ch in "ckszvxy":
            total += 500
        elif ch.isupper():
            total += 710
        else:
            total += 556
    return total / 1000 * size * (1.07 if bold else 1.0)


# ---------------------------------------------------------------- drawing
class Picture:
    def __init__(self, name, title, height, pins):
        self.name, self.h, self.pins = name, height, pins
        self.under, self.over = [], []          # SVG drawn below / above the wires
        self.wires = []                         # (points, colour, width)
        self.strips = []                        # joined inside the breadboard
        self.terminals = {}                     # name -> (x, y)
        self.texts, self.solid, self.edges = [], [], []
        self.problems = []
        self.text(50, 68, title, 50, bold=True)

    # -- pieces
    def box(self, x, y, w, h, fill=BOARD, stroke=BLACK, sw=4, rx=10, solid=True, dash=None):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.under.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" '
                          f'fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{d}/>')
        if solid:
            self.solid.append((x, y, x + w, y + h))
        self.edges += [((x, y), (x + w, y)), ((x, y + h), (x + w, y + h)),
                       ((x, y), (x, y + h)), ((x + w, y), (x + w, y + h))]

    def text(self, x, y, s, size=SMALL, bold=False, anchor="start", color=BLACK):
        """{PIN_NAME} inside s becomes the name printed on the board."""
        plain, markup = "", ""
        for part in re.split(r"(\{PIN_\w+\})", s):
            if part.startswith("{PIN_"):
                key = part[1:-1]
                label = printed(self.pins[key])
                plain += label
                markup += f'<tspan data-pin="{key}">{label}</tspan>'
            else:
                plain += part
                markup += part.replace("&", "&amp;").replace("<", "&lt;")
        w = text_width(plain, size, bold)
        left = {"start": x, "middle": x - w / 2, "end": x - w}[anchor]
        self.texts.append((left, y - 0.74 * size, left + w, y + 0.2 * size, plain, size))
        b = ' font-weight="700"' if bold else ""
        self.over.append(f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" '
                         f'fill="{color}"{b}>{markup}</text>')

    def terminal(self, name, x, y, kind="pin"):
        """pin = header pin, screw = screw terminal, hole = used breadboard hole, None = no symbol."""
        self.terminals[name] = (x, y)
        if kind == "pin":
            self.over.append(f'<circle cx="{x}" cy="{y}" r="11" fill="#fff" stroke="{BLACK}" stroke-width="5"/>')
        elif kind == "screw":
            self.over.append(f'<rect x="{x-14}" y="{y-14}" width="28" height="28" fill="#fff" '
                             f'stroke="{BLACK}" stroke-width="5"/>')
        elif kind == "hole":
            self.over.append(f'<circle cx="{x}" cy="{y}" r="11" fill="{BLACK}"/>')

    def wire(self, color, *pts, width=7):
        self.wires.append((list(pts), color, width))

    def strip(self, *pts):
        self.strips.append(list(pts))

    def spare_hole(self, x, y):
        self.under.append(f'<circle cx="{x}" cy="{y}" r="7" fill="#fff" stroke="#b5b5b5" stroke-width="3"/>')

    def ground_rail(self, name, x, y, label_x):
        """A hole in the breadboard's - rail. Every piece with this label is the same rail."""
        self.under.append(f'<rect x="{x-44}" y="{y-25}" width="88" height="50" rx="20" fill="{YELLOW}" '
                          f'stroke="{BLACK}" stroke-width="4"/>')
        self.terminal(name, x, y, "hole")
        self.text(label_x, y + 11, "- rail", bold=True, anchor="end")

    def resistor(self, name, a, b, label):
        """Two legs and a body. The body separates the two legs electrically."""
        (x1, y1), (x2, y2) = a, b
        self.terminal(name + ".1", x1, y1, "hole")
        self.terminal(name + ".2", x2, y2, "hole")
        mx, my = (x1 + x2) / 2, (y1 + y2) / 2
        self.under.append(f'<path d="M{x1} {y1}L{x2} {y2}" stroke="#555" stroke-width="6"/>')
        w, h = (120, 56) if y1 == y2 else (76, 120)
        self.under.append(f'<rect x="{mx-w/2:g}" y="{my-h/2:g}" width="{w}" height="{h}" rx="14" '
                          f'fill="{YELLOW}" stroke="{BLACK}" stroke-width="4"/>')
        self.text(mx, my + 12, label, 34, bold=True, anchor="middle")

    def key(self, x, y):
        """Dot = joined, bridge = not joined."""
        self.under.append(
            f'<g fill="none" stroke="{BLACK}" stroke-width="7">'
            f'<path d="M{x} {y}h90M{x+45} {y}v32"/><path d="M{x+330} {y-34}v10M{x+330} {y-8}v42"/>'
            f'<path d="M{x+285} {y}h25a20 20 0 0 1 40 0h25"/></g>'
            f'<circle cx="{x+45}" cy="{y}" r="13" fill="{BLACK}"/>')
        self.text(x + 105, y + 11, "dot = joined")
        self.text(x + 392, y + 11, "bridge = NOT joined")

    # -- geometry
    def segments(self):
        for i, (pts, _, _) in enumerate(self.wires):
            for a, b in zip(pts, pts[1:]):
                yield i, a, b

    def crossings(self):
        segs = list(self.segments())
        for i, a, b in segs:
            if a[1] != b[1]:
                continue
            for j, c, d in segs:
                if c[0] != d[0] or i == j:
                    continue
                x, y = c[0], a[1]
                if min(a[0], b[0]) < x < max(a[0], b[0]) and min(c[1], d[1]) < y < max(c[1], d[1]):
                    yield i, j, x, y

    def joins(self):
        """Points where a wire ends on another wire: these get a dot."""
        found = set()
        terminals = set(self.terminals.values())
        for i, (pts, _, _) in enumerate(self.wires):
            for p in (pts[0], pts[-1]):
                if p not in terminals and any(j != i and on(p, c, d) for j, c, d in self.segments()):
                    found.add(p)
        return found

    def groups(self):
        """Follow the lines. Returns the sets of terminals that are joined."""
        lines = [p for p, _, _ in self.wires] + self.strips
        parent = list(range(len(lines)))

        def root(k):
            while parent[k] != k:
                k = parent[k]
            return k
        for i, pts in enumerate(lines):
            for p in (pts[0], pts[-1]):
                for j, other in enumerate(lines):
                    if j != i and any(on(p, c, d) for c, d in zip(other, other[1:])):
                        parent[root(i)] = root(j)
        result = {}
        for name, p in self.terminals.items():
            hit = {root(k) for k, pts in enumerate(lines) if any(on(p, c, d) for c, d in zip(pts, pts[1:]))}
            if len(hit) > 1:
                self.problems.append(f"{name} touches two separate wires")
            for k in hit or {p}:         # no wire: only parts in the same hole are joined
                result.setdefault(k, set()).add(name)
        return {frozenset(g) for g in result.values()}

    # -- output
    def svg(self):
        hops = {}
        for i, _, x, y in self.crossings():
            hops.setdefault((i, y), []).append(x)
        body, arcs = [], []
        for i, (pts, color, width) in enumerate(self.wires):
            d = f"M{pts[0][0]} {pts[0][1]}"
            for a, b in zip(pts, pts[1:]):
                if a[1] == b[1]:
                    right = b[0] > a[0]
                    here = [x for x in hops.get((i, a[1]), []) if min(a[0], b[0]) < x < max(a[0], b[0])]
                    for x in sorted(here, reverse=not right):
                        s = 1 if right else -1
                        d += f"L{x-20*s} {a[1]}A20 20 0 0 {1 if right else 0} {x+20*s} {a[1]}"
                        arc = f"M{x-20} {a[1]}A20 20 0 0 1 {x+20} {a[1]}"
                        gap = f"M{x-13} {a[1]-15}A20 20 0 0 1 {x+13} {a[1]-15}"
                        arcs.append(f'<path d="{gap}" stroke="#fff" stroke-width="{width+12}"/>'
                                    f'<path d="{arc}" stroke="{color}" stroke-width="{width}"/>')
                d += f"L{b[0]} {b[1]}"
            body.append(f'<path d="{d}" stroke="{color}" stroke-width="{width}"/>')
        dots = "".join(f'<circle cx="{x}" cy="{y}" r="13" fill="{BLACK}"/>' for x, y in sorted(self.joins()))
        return "\n".join([
            f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {self.h}" width="{W}" height="{self.h}" '
            f'font-family="Arial, Helvetica, sans-serif">',
            f'<rect width="{W}" height="{self.h}" fill="#fff"/>', *self.under,
            '<g fill="none" stroke-linejoin="round">', *body, *arcs, '</g>', dots, *self.over, "</svg>", ""])

    def layout_problems(self):
        bad = list(self.problems)
        items = list(self.segments())
        segs = [(a, b) for _, a, b in items]
        for i, t in enumerate(self.texts):
            x1, y1, x2, y2, s, size = t
            if size < W / 60:
                bad.append(f'text too small: "{s}"')
            if x1 < 8 or x2 > W - 8 or y1 < 4 or y2 > self.h - 4:
                bad.append(f'text off the page: "{s}"')
            for a, b in segs:
                if hits(a, b, x1 - 5, y1 - 5, x2 + 5, y2 + 5):
                    bad.append(f'text on a wire: "{s}" at {a}-{b}')
            for a, b in self.edges:
                if hits(a, b, x1, y1, x2, y2):
                    bad.append(f'text on a box edge: "{s}" at {a}-{b}')
            for u in self.texts[i + 1:]:
                if x1 < u[2] and u[0] < x2 and y1 < u[3] and u[1] < y2:
                    bad.append(f'text on text: "{s}" / "{u[4]}"')
        for a, b in segs:
            if a[0] != b[0] and a[1] != b[1]:
                bad.append(f"wire is not straight across or down: {a}-{b}")
            for x1, y1, x2, y2 in self.solid:
                if hits(a, b, x1 + 1, y1 + 1, x2 - 1, y2 - 1):
                    bad.append(f"wire runs through a part: {a}-{b}")
        for n, (i, a, b) in enumerate(items):
            for j, c, d in items[n + 1:]:
                for k in (0, 1):            # k = 0: both vertical, k = 1: both horizontal
                    if i != j and a[k] == b[k] and c[k] == d[k] and abs(a[k] - c[k]) < 30:
                        m = 1 - k
                        if min(max(a[m], b[m]), max(c[m], d[m])) > max(min(a[m], b[m]), min(c[m], d[m])):
                            bad.append(f"two wires too close: {a}-{b} and {c}-{d}")
        return bad


def on(p, a, b):
    return min(a[0], b[0]) <= p[0] <= max(a[0], b[0]) and min(a[1], b[1]) <= p[1] <= max(a[1], b[1])


def hits(a, b, x1, y1, x2, y2):
    return min(a[0], b[0]) < x2 and max(a[0], b[0]) > x1 and min(a[1], b[1]) < y2 and max(a[1], b[1]) > y1


# ================================================================ picture 1
def motors_and_power(pins):
    p = Picture("1-motors-and-power", "1. Motors and motor power", 2850, pins)

    # battery, fuse, switch
    p.box(30, 130, 290, 180, YELLOW)
    p.text(175, 174, "MOTOR BATTERY", bold=True, anchor="middle")
    p.text(175, 218, "12 V lead-acid", 34, bold=True, anchor="middle")
    p.text(75, 290, "-", 44, bold=True, anchor="middle")
    p.text(200, 290, "+", 44, bold=True, anchor="middle")
    p.terminal("BATTERY.-", 75, 310, "screw")
    p.terminal("BATTERY.+", 200, 310, "screw")
    p.box(120, 350, 160, 66, YELLOW)
    p.text(200, 394, "5 A FUSE", bold=True, anchor="middle")
    p.terminal("FUSE.1", 200, 350, None)
    p.terminal("FUSE.2", 200, 416, None)
    p.box(120, 510, 160, 66, YELLOW)
    p.text(200, 554, "SWITCH", bold=True, anchor="middle")
    p.terminal("SWITCH.1", 200, 510, None)
    p.terminal("SWITCH.2", 200, 576, None)
    p.wire(RED, (200, 310), (200, 350), width=10)
    p.wire(RED, (200, 416), (200, 510), width=10)
    p.wire(RED, (200, 576), (200, 1490), (545, 1490), (545, 1410), width=10)
    p.wire(BLACK, (75, 310), (75, 1840), (1115, 1840), (1115, 2040), (1180, 2040), width=10)

    signal = [("IN2", "IN4", 690, BROWN), ("IN1", "IN3", 760, ORANGE), ("ENA", "ENB", 830, PURPLE)]
    column = {"ENA": 815, "IN1": 900, "IN2": 985, "IN3": 1070, "IN4": 1155, "ENB": 1240}
    sides = [("LEFT", 0, {"ENA": ("PIN_ENA", 1530), "IN1": ("PIN_IN1", 1625), "IN2": ("PIN_IN2", 1720)}),
             ("RIGHT", 800, {"ENA": ("PIN_ENB", 1240), "IN1": ("PIN_IN3", 1335), "IN2": ("PIN_IN4", 1430)})]
    for side, dy, target in sides:
        # motors
        for x, where, outer, inner in ((335, "FRONT", 385, 455), (1140, "REAR", 1420, 1350)):
            red_out, black_out = ("OUT1", "OUT2") if where == "FRONT" else ("OUT3", "OUT4")
            p.box(x, 130 + dy, 330, 140, PALE)
            p.text(x + 165, 178 + dy, f"{side} {where} motor", bold=True, anchor="middle")
            p.text(outer, 246 + dy, "black", anchor="middle")
            p.text(inner + (8 if where == "FRONT" else -8), 246 + dy, "red", anchor="middle")
            edge = 490 if where == "FRONT" else 1310
            p.terminal(f"{side} {where} motor.red", inner, 270 + dy)
            p.terminal(f"{side} {where} motor.black", outer, 270 + dy)
            p.terminal(f"{side}.{red_out}", edge, 400 + dy, "screw")
            p.terminal(f"{side}.{black_out}", edge, 470 + dy, "screw")
            p.wire(GREY, (edge, 400 + dy), (inner, 400 + dy), (inner, 270 + dy))
            p.wire(GREY, (edge, 470 + dy), (outer, 470 + dy), (outer, 270 + dy))
            tx, anchor = (515, "start") if where == "FRONT" else (1285, "end")
            p.text(tx, 411 + dy, red_out, bold=True, anchor=anchor)
            p.text(tx, 481 + dy, black_out, bold=True, anchor=anchor)
        # board
        p.box(490, 330 + dy, 820, 280)
        p.text(900, 396 + dy, f"{side} L298N", 46, bold=True, anchor="middle")
        p.text(900, 444 + dy, "ENA and ENB jumpers: OFF", anchor="middle")
        p.text(900, 484 + dy, "5V jumper: leave ON", anchor="middle")
        for name, x in (("12V", 545), ("GND", 630), ("5V", 715)):
            p.text(x, 582 + dy, name, bold=True, anchor="middle")
            p.terminal(f"{side}.{name}", x, 610 + dy, "screw")
        p.text(715, 662 + dy, "empty", anchor="middle")
        for name, x in column.items():
            p.text(x, 582 + dy, name, bold=True, anchor="middle")
            p.terminal(f"{side}.{name}", x, 610 + dy)
        # battery feeds
        if side == "LEFT":
            p.wire(RED, (200, 690), (545, 690), (545, 610), width=10)
        p.wire(BLACK, (75, 760 + dy), (630, 760 + dy), (630, 610 + dy), width=10)
        p.text(228, 672 + dy, "battery + to 12V")
        p.text(228, 744 + dy, "battery - to GND")
        # three signal wires, each joining two pins
        for a, b, y, color in signal:
            pin, x = target[a]
            p.wire(color, (column[a], 610 + dy), (column[a], y + dy), (x, y + dy), (x, 1780))
            p.wire(color, (column[b], 610 + dy), (column[b], y + dy))
            if x == column[b]:              # the wire goes straight down from this pin
                p.text(column[b] - 25, y + dy + 42, "to {%s}" % pin, bold=True, anchor="end")
            else:
                p.text(1264, y + dy - 14, "to {%s}" % pin, bold=True)
        # 10k from the ENA + ENB join to ground
        p.ground_rail(f"{side} - rail", 560, 830 + dy, 505)
        p.resistor(f"{side} pull-down", (815, 830 + dy), (560, 830 + dy), "10k")
        p.text(645, 890 + dy, "10k from ENA + ENB to GND")

    # ESP32
    p.box(1180, 1780, 595, 420, ESP)
    for side, _, target in sides:
        for a, (pin, x) in target.items():
            p.terminal("ESP32." + pin, x, 1780)
            p.text(x, 1828, "{%s}" % pin, 34, bold=True, anchor="middle")
            b = {"ENA": "ENB", "IN1": "IN3", "IN2": "IN4"}[a]
            p.text(x, 1876, a, anchor="middle")
            p.text(x, 1910, "+" + b, anchor="middle")
        mid = target["IN1"][1]
        p.under.append(f'<path d="M{mid-130} 1926v14h260v-14" fill="none" stroke="{BLACK}" stroke-width="3"/>')
        p.text(mid, 1976, f"{side} L298N", bold=True, anchor="middle")
    p.terminal("ESP32.GND", 1180, 2040)
    p.text(1204, 2051, "GND", bold=True)
    p.text(1090, 1826, "to ESP32 GND", bold=True, anchor="end")
    p.terminal("ESP32.GND (second)", 1700, 2200)
    p.text(1700, 2180, "GND", bold=True, anchor="middle")
    p.ground_rail("ESP32 - rail", 1700, 2268, 1640)
    p.wire(BLACK, (1700, 2200), (1700, 2268))
    p.text(1480, 2046, "ESP32", 50, bold=True, anchor="middle")
    p.text(1480, 2096, "The motor battery never", anchor="middle")
    p.text(1480, 2134, "goes to VIN or 3V3.", anchor="middle")
    p.terminal("ESP32.USB", 1180, 2130, None)
    p.text(1204, 2141, "USB", bold=True)
    p.box(865, 2070, 210, 120, YELLOW)
    p.text(970, 2122, "USB", bold=True, anchor="middle")
    p.text(970, 2160, "power bank", bold=True, anchor="middle")
    p.terminal("POWER BANK", 1075, 2130, None)
    p.wire(BLUE, (1075, 2130), (1180, 2130), width=14)

    # close-up of the ENA pins
    p.box(40, 1890, 790, 310, PALE, solid=False)
    p.text(60, 1934, "Close-up: L298N pins, jumpers pulled off", bold=True)
    for i, name in enumerate(("ENA", "IN1", "IN2", "IN3", "IN4", "ENB")):
        x = 110 + i * 88
        p.under.append(f'<rect x="{x-20}" y="2042" width="40" height="40" fill="{BLACK}"/>')
        p.text(x, 2118, name, bold=True, anchor="middle")
        if name.startswith("EN"):
            p.under.append(f'<rect x="{x-20}" y="1968" width="40" height="40" fill="#fff" stroke="{BLACK}" stroke-width="4"/>'
                           f'<path d="M{x-20} 1968l40 40m0-40l-40 40" stroke="{RED}" stroke-width="6"/>')
    p.text(585, 1998, "5 V: do not use", bold=True, color=RED)
    p.text(585, 2072, "wires go here", bold=True)
    p.text(60, 2174, "Use the front pin, in line with IN1 to IN4.")

    p.key(50, 2268)
    p.text(800, 2279, "Grey = motor leads. Thick = battery wires.")
    p.box(40, 2325, 1735, 266, BOARD, RED, solid=False)
    p.text(65, 2374, "Put the fuse right at the battery + terminal, before anything else.", 34, bold=True, color=RED)
    p.text(65, 2424, "Why: a lead-acid battery can push enough current to melt a wire if something shorts.")
    p.text(65, 2470, "Carry spare 5 A fuses. Never fit a bigger one.")
    p.text(65, 2516, "Charge the battery off the robot. Tape over both terminals until you need them.")
    p.text(65, 2562, "2 x 18650 (7.4 V) uses the same wiring.")
    p.text(50, 2640, "The two 10k resistors hold the motors off while the ESP32 starts. Strongly recommended.", bold=True)
    p.text(50, 2682, "1k also works. Every \"- rail\" here is the same breadboard rail.")
    p.text(50, 2728, "Thin signal wires: make each dot with one breadboard row (its 5 holes are joined).")
    p.text(50, 2770, "Battery and motor wires never go through the breadboard.")
    p.text(50, 2816, "Pin positions here are not the real ones. Go by the names printed on the boards.", bold=True)

    nets = [{"BATTERY.+", "FUSE.1"}, {"FUSE.2", "SWITCH.1"}, {"SWITCH.2", "LEFT.12V", "RIGHT.12V"},
            {"BATTERY.-", "LEFT.GND", "RIGHT.GND", "ESP32.GND"}, {"POWER BANK", "ESP32.USB"},
            {"LEFT.5V"}, {"RIGHT.5V"}, {"ESP32.GND (second)", "ESP32 - rail"},
            {"LEFT pull-down.2", "LEFT - rail"}, {"RIGHT pull-down.2", "RIGHT - rail"},
            {"LEFT.ENA", "LEFT.ENB", "ESP32.PIN_ENA", "LEFT pull-down.1"}, {"LEFT.IN1", "LEFT.IN3", "ESP32.PIN_IN1"},
            {"LEFT.IN2", "LEFT.IN4", "ESP32.PIN_IN2"},
            {"RIGHT.ENA", "RIGHT.ENB", "ESP32.PIN_ENB", "RIGHT pull-down.1"}, {"RIGHT.IN1", "RIGHT.IN3", "ESP32.PIN_IN3"},
            {"RIGHT.IN2", "RIGHT.IN4", "ESP32.PIN_IN4"}]
    for side in ("LEFT", "RIGHT"):
        nets += [{f"{side}.OUT1", f"{side} FRONT motor.red"}, {f"{side}.OUT2", f"{side} FRONT motor.black"},
                 {f"{side}.OUT3", f"{side} REAR motor.red"}, {f"{side}.OUT4", f"{side} REAR motor.black"}]
    return p, nets


# ================================================================ picture 2
FRONT = ("Front", "PIN_TRIG_FRONT", "PIN_ECHO_FRONT")        # the prototype has only this one
LATER = [("Wall front", "PIN_TRIG_WALL_FRONT", "PIN_ECHO_WALL_FRONT"),
         ("Wall rear", "PIN_TRIG_WALL_REAR", "PIN_ECHO_WALL_REAR"),
         ("Container", "PIN_TRIG_BIN", "PIN_ECHO_BIN")]
DIM = "#555555"                                              # text for parts that come later


def one_sensor(pins):
    p = Picture("2-one-sensor", "2. The front sensor (HC-SR04)", 2560, pins)
    p.text(50, 114, "The prototype has one sensor: this one. It faces forward and stops the robot at obstacles.")

    # sensor, seen from the front
    p.box(330, 150, 680, 260, ESP)
    for x in (455, 885):
        p.under.append(f'<circle cx="{x}" cy="248" r="82" fill="#ddd" stroke="{BLACK}" stroke-width="4"/>'
                       f'<circle cx="{x}" cy="248" r="52" fill="#bbb" stroke="{BLACK}" stroke-width="3"/>')
    p.text(670, 240, "HC-SR04", 44, bold=True, anchor="middle")
    p.text(670, 284, "front view", anchor="middle")
    for name, x in (("VCC", 490), ("TRIG", 610), ("ECHO", 730), ("GND", 850)):
        p.text(x, 384, name, bold=True, anchor="middle")
        p.terminal("SENSOR." + name, x, 410)

    # breadboard
    top, r1, r2, bottom = 690, 730, 1250, 1330
    cols = (570, 650, 730, 810, 890)
    p.box(255, 630, 950, 750, "#fbfbfb", "#999", solid=False)
    for x, color in ((330, RED), (1130, BLACK)):
        p.under.append(f'<rect x="{x-24}" y="{top-28}" width="48" height="{bottom-top+56}" rx="20" fill="{YELLOW}" '
                       f'stroke="{color}" stroke-width="4"/>')
        for y in range(top, bottom + 1, 80):
            p.spare_hole(x, y)
    p.strip((330, top), (330, bottom))
    p.strip((1130, top), (1130, bottom))
    for y in (r1, r2):
        p.under.append(f'<rect x="542" y="{y-28}" width="376" height="56" rx="20" fill="{YELLOW}" '
                       f'stroke="#8a6d00" stroke-width="3"/>')
        p.strip((cols[0], y), (cols[-1], y))
        for x in cols:
            p.spare_hole(x, y)
    for y in range(834, 1200, 104):
        for x in cols:
            if x != 810:
                p.spare_hole(x, y)
    p.text(525, r1 + 11, "ROW 1", bold=True, anchor="end")
    p.text(525, r2 + 11, "ROW 2", bold=True, anchor="end")
    p.text(372, 960, "+ rail", bold=True)
    p.text(372, 998, "5 V")
    p.text(1088, 960, "- rail", bold=True, anchor="end")
    p.text(1088, 998, "GND", anchor="end")
    p.resistor("R1k", (810, r1), (810, r2), "1k")
    p.resistor("R2k", (890, r2), (1130, r2), "2k")

    # wires
    for name, x, y in (("+rail.VCC", 330, top), ("+rail.VIN", 330, bottom), ("-rail.GND", 1130, top),
                       ("-rail.ESP32", 1130, bottom), ("ROW1.ECHO", 730, r1), ("ROW2.OUT", 650, r2)):
        p.terminal(name, x, y, "hole")
    p.wire(BLUE, (610, 410), (610, 485), (120, 485), (120, 1570))
    p.wire(RED, (490, 410), (490, 580), (330, 580), (330, top))
    p.wire(GREEN, (730, 410), (730, r1))
    p.wire(BLACK, (850, 410), (850, 580), (1130, 580), (1130, top))
    p.wire(RED, (330, bottom), (330, 1570))
    p.wire(GREEN, (650, r2), (650, 1570))
    p.wire(BLACK, (1130, bottom), (1130, 1570))
    p.text(140, 465, "TRIG: no resistor")
    p.text(350, 562, "VCC", bold=True)
    p.text(750, 540, "ECHO", bold=True)
    p.text(985, 562, "GND", bold=True, anchor="middle")

    # ESP32
    p.box(50, 1570, 1155, 190, ESP)
    for name, x, tag, above in (("PIN_TRIG_FRONT", 120, None, "TRIG"), (None, 330, "VIN", "5 V"),
                                ("PIN_ECHO_FRONT", 650, None, "ECHO, now safe (3.3 V)"), (None, 1130, "GND", "GND")):
        p.terminal("ESP32." + (name or tag), x, 1570)
        p.text(x, 1622, "{%s}" % name if name else tag, 36, bold=True, anchor="middle")
        if x == 1130:
            p.text(x - 22, 1530, above, bold=True, anchor="end")
        else:
            p.text(x + 22, 1530, above, bold=True)
    p.text(627, 1688, "ESP32", 50, bold=True, anchor="middle")
    p.text(627, 1734, "Pin positions here are not the real ones. Go by the printed names.", anchor="middle")

    # right-hand notes
    p.box(1250, 150, 520, 560, PALE, solid=False)
    p.text(1275, 200, "What is joined", 36, bold=True)
    for y, head, line in ((255, "ROW 1", "ECHO wire + 1k"), (345, "ROW 2", "1k + 2k + wire to {PIN_ECHO_FRONT}"),
                          (435, "+ rail", "VCC + ESP32 VIN"), (525, "- rail", "GND + 2k + ESP32 GND")):
        p.text(1275, y, head, bold=True)
        p.text(1275, y + 38, line)
    p.text(1275, 616, "ROW 1 and ROW 2 must be", bold=True)
    p.text(1275, 654, "two different empty rows.", bold=True)

    p.box(1250, 760, 520, 620, PALE, solid=False)
    p.text(1275, 810, "No 2k resistor?", 36, bold=True)
    p.text(1275, 852, "Use two 1k, end to end:")
    for y in (910, 1100):
        p.under.append(f'<path d="M1330 {y}v190" stroke="#555" stroke-width="6"/><rect x="1292" y="{y+45}" width="76" '
                       f'height="100" rx="14" fill="{YELLOW}" stroke="{BLACK}" stroke-width="4"/>')
        p.text(1330, y + 107, "1k", 34, bold=True, anchor="middle")
    for y, s in ((910, "ROW 2"), (1100, "any empty row"), (1290, "- rail")):
        p.under.append(f'<circle cx="1330" cy="{y}" r="11" fill="{BLACK}"/>')
        p.text(1390, y + 11, s, bold=True)
    p.text(1275, 1350, "This replaces the 2k only.")

    p.box(1250, 1430, 520, 330, BOARD, RED, solid=False)
    p.text(1275, 1480, "Never skip the resistors", 36, bold=True, color=RED)
    p.text(1275, 1528, "ECHO sends 5 V. An ESP32 pin")
    p.text(1275, 1566, "is only safe up to 3.3 V.")
    p.text(1275, 1624, "Not sure of a resistor?")
    p.text(1275, 1662, "Measure it: 1k reads near")
    p.text(1275, 1700, "1000 ohm, 2k near 2000 ohm.")

    # fit now
    edges = (50, 520, 960, 1770)

    def pin_row(y, sensor, color):
        name, trig, echo = sensor
        note = {36: "  (GPIO 36)", 39: "  (GPIO 39)"}.get(pins[echo], "")
        p.text(edges[0] + 25, y + 47, name, 34, bold=True, color=color)
        p.text(edges[1] + 25, y + 47, "{%s}" % trig, 38, bold=True, color=color)
        p.text(edges[2] + 25, y + 47, "{%s}%s" % (echo, note), 38, bold=True, color=color)

    p.box(50, 1810, 1720, 70, YELLOW, solid=False, rx=0)
    for x, head in zip(edges, ("FIT NOW", "TRIG goes to", "ECHO, after the resistors, goes to")):
        p.text(x + 25, 1857, head, 34, bold=True)
    p.box(50, 1880, 1720, 70, BOARD, solid=False, rx=0)
    pin_row(1880, FRONT, BLACK)
    for x in edges[1:3]:
        p.under.append(f'<path d="M{x} 1810v140" stroke="{BLACK}" stroke-width="4"/>')

    # later: dashed, no wires
    p.box(50, 2000, 1720, 290, BOARD, DIM, solid=False, dash="18 12")
    p.text(75, 2050, "LATER, not needed for the prototype. Do not wire these now.", 34, bold=True, color=DIM)
    for r, sensor in enumerate(LATER):
        pin_row(2068 + r * 70, sensor, DIM)

    p.key(50, 2346)
    p.text(50, 2420, "The + rail is 5 V from the ESP32 VIN pin. The 12 V lead-acid motor battery never touches it.", bold=True)
    p.text(50, 2466, "The - rail is the same rail as in picture 1.")
    p.text(50, 2512, "Resistors here: one 1k and one 2k, or three 1k.")

    nets = [{"SENSOR.TRIG", "ESP32.PIN_TRIG_FRONT"}, {"SENSOR.VCC", "+rail.VCC", "+rail.VIN", "ESP32.VIN"},
            {"SENSOR.ECHO", "ROW1.ECHO", "R1k.1"}, {"R1k.2", "R2k.1", "ROW2.OUT", "ESP32.PIN_ECHO_FRONT"},
            {"SENSOR.GND", "-rail.GND", "R2k.2", "-rail.ESP32", "ESP32.GND"}]
    return p, nets


# ================================================================ picture 3
def battery_reading(pins):
    p = Picture("3-battery-reading", "3. Battery reading (optional, do this last)", 1640, pins)
    p.box(60, 130, 600, 200)
    p.text(360, 184, "LEFT L298N", 44, bold=True, anchor="middle")
    p.text(380, 228, "this screw is 12 V lead-acid", anchor="middle")
    p.text(380, 266, "battery +, after fuse and switch", anchor="middle")
    p.text(110, 304, "12V", 34, bold=True, anchor="middle")
    p.terminal("LEFT.12V", 110, 330, "screw")
    p.box(710, 130, 1060, 200, PALE, solid=False)
    p.text(735, 180, "For the 12 V lead-acid battery, config.h must say", bold=True)
    p.text(735, 220, "LEAD_ACID_12V = true   (2 x 18650, 7.4 V: false, same wiring)")
    p.text(735, 268, "Leaving this part out? config.h must say", bold=True)
    p.text(735, 308, "HAS_BATTERY_SENSE = false")

    # breadboard: six rows of five joined holes
    xs = [250 + 250 * i for i in range(6)]
    ys = (580, 650, 720, 790, 860)
    p.box(130, 490, 1500, 430, "#fbfbfb", "#999", solid=False)
    for n, x in enumerate(xs, 1):
        p.under.append(f'<rect x="{x-28}" y="552" width="56" height="336" rx="20" fill="{YELLOW}" '
                       f'stroke="#8a6d00" stroke-width="3"/>')
        p.strip((x, ys[0]), (x, ys[-1]))
        for y in ys:
            p.spare_hole(x, y)
        p.text(x + 20, 534, f"ROW {'ABCDEF'[n-1]}", bold=True)
    for n in range(5):
        y = ys[1] if n % 2 == 0 else ys[2]
        p.resistor(f"R{n+1}", (xs[n], y), (xs[n + 1], y), "10k")

    p.terminal("ROWA.IN", xs[0], ys[0], "hole")
    p.terminal("ROWE.OUT", xs[4], ys[4], "hole")
    p.terminal("ROWF.OUT", xs[5], ys[4], "hole")
    p.wire(RED, (110, 330), (110, 410), (250, 410), (250, 580))
    p.wire(GREEN, (1250, 860), (1250, 1090))
    p.wire(BLACK, (1500, 860), (1500, 1090))
    p.text(280, 421, "battery + : one thin wire from the 12V screw to ROW A", bold=True)
    p.text(1225, 975, "ROW E is the junction:", bold=True, anchor="end")
    p.text(1225, 1013, "about 1/5 of the battery voltage", anchor="end")
    p.text(1272, 1056, "to {PIN_BATTERY}", bold=True)
    p.text(1522, 1056, "to GND", bold=True)

    p.box(1120, 1090, 510, 200, ESP)
    p.terminal("ESP32.PIN_BATTERY", 1250, 1090)
    p.terminal("ESP32.GND", 1500, 1090)
    p.text(1250, 1144, "{PIN_BATTERY}", 36, bold=True, anchor="middle")
    p.text(1500, 1144, "GND", 36, bold=True, anchor="middle")
    p.text(1375, 1206, "ESP32", 50, bold=True, anchor="middle")
    p.text(1375, 1254, "GND can be the - rail", anchor="middle")

    # table
    p.text(60, 1110, "Measure ROW E to GND first.", 36, bold=True)
    p.text(60, 1154, "Only then plug the wire into {PIN_BATTERY}.")
    rows = [("Battery reads", "ROW E should read"), ("12.7 V (full)", "about 2.5 V"), ("12.0 V", "about 2.4 V"),
            ("11.7 V (low)", "about 2.3 V"), ("8.4 V (18650, full)", "about 1.7 V"), ("7.4 V (18650)", "about 1.5 V")]
    for r, (a, b) in enumerate(rows):
        y = 1180 + r * 56
        p.box(60, y, 760, 56, YELLOW if r == 0 else BOARD, solid=False, rx=0)
        p.text(85, y + 39, a, 32, bold=r == 0)
        p.text(445, y + 39, b, 32, bold=r == 0)
    p.under.append(f'<path d="M420 1180v{56*6}" stroke="{BLACK}" stroke-width="4"/>')
    p.text(860, 1360, "ROW E above 3 V?", 36, bold=True, color=RED)
    p.text(860, 1404, "Do not connect {PIN_BATTERY}. A resistor is wrong or missing.")
    p.text(860, 1464, "All five resistors are the same: 10k.")
    p.text(860, 1504, "Use six empty rows, not the sensor or motor rows.", bold=True)
    p.text(60, 1590, "Pin positions here are not the real ones. Go by the names printed on the boards.", bold=True)

    nets = [{"LEFT.12V", "ROWA.IN", "R1.1"}, {"R1.2", "R2.1"}, {"R2.2", "R3.1"}, {"R3.2", "R4.1"},
            {"R4.2", "R5.1", "ROWE.OUT", "ESP32.PIN_BATTERY"}, {"R5.2", "ROWF.OUT", "ESP32.GND"}]
    return p, nets


# ================================================================ overview
def overview(pins):
    p = Picture("overview", "Drain Bot prototype: what connects to what", 2170, pins)
    p.text(50, 114, "This is only a map. One line can stand for several wires. Wire from pictures 1, 2 and 3.")

    # battery chain down the middle
    p.box(710, 150, 380, 160, YELLOW)
    p.text(900, 196, "MOTOR BATTERY", bold=True, anchor="middle")
    p.text(900, 236, "12 V lead-acid", 34, bold=True, anchor="middle")
    p.text(830, 290, "+", 44, bold=True, anchor="middle")
    p.text(1000, 290, "-", 44, bold=True, anchor="middle")
    p.terminal("BATTERY.+", 830, 310, "screw")
    p.terminal("BATTERY.-", 1000, 310, "screw")
    for y, s in ((350, "5 A FUSE"), (475, "SWITCH")):
        p.box(740, y, 180, 66, YELLOW)
        p.text(830, y + 44, s, bold=True, anchor="middle")
        p.terminal(s + ".1", 830, y, None)
        p.terminal(s + ".2", 830, y + 66, None)
    p.wire(RED, (830, 310), (830, 350), width=10)
    p.wire(RED, (830, 416), (830, 475), width=10)
    p.wire(RED, (830, 541), (830, 620), width=10)
    p.wire(RED, (600, 620), (1200, 620), width=10)
    p.wire(BLACK, (1000, 310), (1000, 960), width=10)
    p.wire(BLACK, (600, 710), (1000, 710), width=10)
    p.wire(BLACK, (1000, 710), (1200, 710), width=10)

    # the two sides
    for side, x, pin3, inner in (("LEFT", 50, ("PIN_ENA", "PIN_IN1", "PIN_IN2"), 600),
                                 ("RIGHT", 1200, ("PIN_ENB", "PIN_IN3", "PIN_IN4"), 1200)):
        p.box(x, 550, 550, 220)
        p.text(x + 275 + (-40 if side == "LEFT" else 40), 676, f"{side} L298N", 44, bold=True, anchor="middle")
        for where, mx, outs in (("FRONT", x, "OUT1, OUT2"), ("REAR", x + 285, "OUT3, OUT4")):
            p.box(mx, 250, 265, 120, PALE)
            p.text(mx + 132, 302, f"{side} {where}", bold=True, anchor="middle")
            p.text(mx + 132, 342, "motor", anchor="middle")
            p.terminal(f"{side} {where} motor", mx + 60, 370, None)
            p.terminal(f"{side}.{outs}", mx + 60, 550, None)
            p.wire(GREY, (mx + 60, 370), (mx + 60, 550))
            p.text(mx + 80, 440, "2 wires:")
            p.text(mx + 80, 478, outs)
        p.terminal(f"{side}.12V", inner, 620, "screw")
        p.terminal(f"{side}.GND", inner, 710, "screw")
        tx, anchor = (575, "end") if side == "LEFT" else (1225, "start")
        p.text(tx, 631, "12V", bold=True, anchor=anchor)
        p.text(tx, 721, "GND", bold=True, anchor=anchor)
        # signals
        sx, ex = (200, 640) if side == "LEFT" else (1600, 1160)
        p.terminal(f"{side}.signals", sx, 770, None)
        p.terminal(f"ESP32.{side}", ex, 1050, None)
        p.wire(PURPLE, (sx, 770), (sx, 1050), (ex, 1050))
        p.text((sx + ex) / 2, 1032, "3 wires: {%s}, {%s}, {%s}" % pin3, bold=True, anchor="middle")

    # ESP32 and what hangs above it
    p.box(640, 960, 520, 230, ESP)
    p.text(900, 1088, "ESP32", 60, bold=True, anchor="middle")
    p.terminal("ESP32.GND", 1000, 960)
    p.text(1000, 1008, "GND", bold=True, anchor="middle")
    p.terminal("ESP32.PIN_BATTERY", 830, 960)
    p.text(830, 1008, "{PIN_BATTERY}", bold=True, anchor="middle")
    p.box(760, 780, 140, 84, YELLOW)
    p.text(830, 814, "5 x 10k", bold=True, anchor="middle")
    p.text(830, 850, "optional", anchor="middle")
    p.terminal("DIVIDER.in", 830, 780, None)
    p.terminal("DIVIDER.out", 830, 864, None)
    p.wire(RED, (830, 620), (830, 780))
    p.wire(GREEN, (830, 864), (830, 960))
    p.box(330, 830, 230, 110, YELLOW)
    p.text(445, 878, "USB", bold=True, anchor="middle")
    p.text(445, 916, "power bank", bold=True, anchor="middle")
    p.terminal("POWER BANK", 560, 885, None)
    p.terminal("ESP32.USB", 700, 960, None)
    p.text(700, 1008, "USB", bold=True, anchor="middle")
    p.wire(BLUE, (560, 885), (700, 885), (700, 960), width=14)
    p.box(1240, 830, 270, 110, PALE)
    p.text(1375, 878, "PHONE", bold=True, anchor="middle")
    p.text(1375, 916, "Wi-Fi, no wire", anchor="middle")

    # the one sensor
    p.box(480, 1310, 840, 150, ESP)
    p.text(900, 1366, "FRONT SENSOR (HC-SR04)", 38, bold=True, anchor="middle")
    p.text(900, 1412, "TRIG {%s}, ECHO {%s}, VCC to VIN (5 V), GND" % FRONT[1:], anchor="middle")
    p.text(900, 1446, "ECHO goes through a 1k and a 2k resistor", anchor="middle")
    p.terminal("Front sensor", 900, 1310, None)
    p.terminal("ESP32.Front", 900, 1190, None)
    p.wire(BLUE, (900, 1190), (900, 1310))
    p.text(925, 1262, "4 wires")

    p.box(50, 1500, 1700, 120, YELLOW)
    p.text(900, 1552, "YELLOW ARM: its own batteries and its own remote", 38, bold=True, anchor="middle")
    p.text(900, 1598, "It connects to nothing else on the robot.", anchor="middle")
    p.key(50, 1680)
    p.text(860, 1691, "All grounds (black) are joined together.", bold=True)
    p.text(50, 1752, "Fuse right at the battery + terminal: a lead-acid battery can melt a wire if something shorts.", bold=True)
    p.text(50, 1796, "2 x 18650 (7.4 V) uses the same wiring.")
    p.text(50, 1840, "Not drawn here: a 10k from {PIN_ENA} to GND and a 10k from {PIN_ENB} to GND. See picture 1.")

    # later: dashed, no wires
    p.box(50, 1890, 1700, 230, BOARD, DIM, solid=False, dash="18 12")
    p.text(900, 1940, "LATER, not needed for the prototype. Do not wire these now.", 34, bold=True, anchor="middle", color=DIM)
    for i, (name, trig, echo) in enumerate(LATER):
        x = 90 + i * 550
        p.box(x, 1966, 520, 126, BOARD, DIM, solid=False, dash="18 12")
        p.text(x + 260, 2018, f"{name} sensor", 34, bold=True, anchor="middle", color=DIM)
        p.text(x + 260, 2066, "TRIG {%s}, ECHO {%s}" % (trig, echo), anchor="middle", color=DIM)

    nets = [{"BATTERY.+", "5 A FUSE.1"}, {"5 A FUSE.2", "SWITCH.1"},
            {"SWITCH.2", "LEFT.12V", "RIGHT.12V", "DIVIDER.in"}, {"DIVIDER.out", "ESP32.PIN_BATTERY"},
            {"BATTERY.-", "LEFT.GND", "RIGHT.GND", "ESP32.GND"}, {"POWER BANK", "ESP32.USB"}]
    for side in ("LEFT", "RIGHT"):
        nets += [{f"{side}.signals", f"ESP32.{side}"}, {f"{side} FRONT motor", f"{side}.OUT1, OUT2"},
                 {f"{side} REAR motor", f"{side}.OUT3, OUT4"}]
    nets += [{"Front sensor", "ESP32.Front"}]
    return p, nets


# ================================================================ checks
README_ROWS = [("LEFT L298N", "ENA + ENB", "PIN_ENA"), ("LEFT L298N", "IN1 + IN3", "PIN_IN1"),
               ("LEFT L298N", "IN2 + IN4", "PIN_IN2"), ("RIGHT L298N", "ENA + ENB", "PIN_ENB"),
               ("RIGHT L298N", "IN1 + IN3", "PIN_IN3"), ("RIGHT L298N", "IN2 + IN4", "PIN_IN4"),
               ("Battery reading (optional)", "ROW E (junction)", "PIN_BATTERY"),
               ("LEFT 10k pull-down", "one leg (other leg to GND)", "PIN_ENA"),
               ("RIGHT 10k pull-down", "one leg (other leg to GND)", "PIN_ENB")]
README_ROWS += [("Front sensor", "TRIG", FRONT[1]), ("Front sensor", "ECHO, after the resistors", FRONT[2])]
README_LATER = [(f"{n} sensor", "TRIG", t) for n, t, _ in LATER]
README_LATER += [(f"{n} sensor", "ECHO, after the resistors", e) for n, _, e in LATER]


def check(pictures, pins):
    bad = []
    owner = {}
    for name, gpio in pins.items():
        if gpio in owner:
            bad.append(f"config.h uses GPIO {gpio} twice: {owner[gpio]} and {name}")
        owner[gpio] = name
        if gpio == 12:
            bad.append(f"{name} is on D12, which must stay unused")
        if gpio >= 34 and "ECHO" not in name and name != "PIN_BATTERY":
            bad.append(f"{name} is an output but GPIO {gpio} can only be an input")

    drawn = set()
    for p, nets in pictures:
        want, got = {frozenset(n) for n in nets}, p.groups()
        bad += [f"{p.name}: drawn but not expected: {sorted(g)}" for g in got - want]
        bad += [f"{p.name}: expected but not drawn: {sorted(g)}" for g in want - got]
        bad += [f"{p.name}: {m}" for m in p.layout_problems()]
        for i, j, x, y in p.crossings():
            if p.wires[i][1] == p.wires[j][1]:
                bad.append(f"{p.name}: two wires of the same colour cross at {x},{y}")
        f = HERE / f"{p.name}.svg"
        saved = f.read_text(encoding="utf-8") if f.exists() else ""
        if saved != p.svg():
            bad.append(f"{f.name} is missing or out of date: run make_diagrams.py --png")
        if not f.with_suffix(".png").exists():
            bad.append(f"{p.name}.png is missing: run make_diagrams.py --png")
        labels = re.findall(r'data-pin="(PIN_\w+)">([^<]+)<', saved)
        for name, label in labels:
            drawn.add(name)
            if name not in pins or printed(pins[name]) != label:
                bad.append(f"{f.name}: {name} is drawn as {label}, config.h says {pins.get(name)}")
        crossed = len(list(p.crossings()))
        print(f"{p.name}: {len(got)} joined groups, {crossed} bridges, {len(p.joins())} dots, {len(labels)} pin labels")

    not_drawn = set(pins) - drawn - {"PIN_SERVO_ARM", "PIN_SERVO_BUCKET", "PIN_LED"}
    bad += [f"{n} is in config.h but in no picture" for n in sorted(not_drawn)]

    readme = HERE / "README.md"
    text = readme.read_text(encoding="utf-8") if readme.exists() else ""
    now, _, later = text.partition("### Later")
    for part, rows, where in ((now, README_ROWS, "Prototype"), (later, README_LATER, "Later")):
        for a, b, name in rows:
            row = f"| {a} | {b} | **{printed(pins[name])}** |"
            if row not in part or text.count(row) != 1:
                bad.append(f"README.md, {where} table, needs this row once: {row}")

    fitted = dict(re.findall(r"\b(HAS_\w+)\s*=\s*(true|false)", CONFIG.read_text(encoding="utf-8")))
    for flag, want in (("HAS_FRONT_SENSOR", "true"), ("HAS_WALL_SENSORS", "false"), ("HAS_BIN_SENSOR", "false")):
        if fitted.get(flag) != want:
            bad.append(f"the pictures are drawn for {flag} = {want}, config.h says {fitted.get(flag)}")

    print(f"{len(drawn)} PIN_ constants drawn, compared with config.h")
    for m in bad:
        print("PROBLEM:", m)
    print("CHECK FAILED" if bad else "CHECK PASSED")
    return 1 if bad else 0


def make_png(pictures):
    work = Path(tempfile.gettempdir()) / "drainbot-wiring"      # Edge fails on very long paths
    work.mkdir(exist_ok=True)
    for p, _ in pictures:
        src, out = work / f"{p.name}.svg", work / f"{p.name}.png"
        src.write_text(p.svg(), encoding="utf-8")
        out.unlink(missing_ok=True)
        subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars",
                        f"--user-data-dir={work / 'profile'}", f"--window-size={W},{p.h}",
                        f"--screenshot={out}", src.as_uri()],
                       check=True, timeout=50, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):            # Edge can return before the file is finished
            if out.exists() and out.read_bytes()[-8:-4] == b"IEND":
                break
            time.sleep(0.2)
        else:
            sys.exit(f"Edge did not write {out}")
        shutil.copyfile(out, HERE / f"{p.name}.png")
        print("wrote", f"{p.name}.png")


def main():
    pins = read_pins()
    pictures = [f(pins) for f in (motors_and_power, one_sensor, battery_reading, overview)]
    if "--check" in sys.argv:
        return check(pictures, pins)
    for p, _ in pictures:
        (HERE / f"{p.name}.svg").write_text(p.svg(), encoding="utf-8")
        print("wrote", f"{p.name}.svg")
    if "--png" in sys.argv:
        make_png(pictures)
    return 0


if __name__ == "__main__":
    sys.exit(main())
