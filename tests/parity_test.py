"""Checks that the simulation makes exactly the same decisions as the robot.

    python tests/parity_test.py        needs g++ and Node.js

Makes a long list of random but repeatable inputs (phone requests, sensor
readings, battery volts, time steps, the 49-day clock wrap), gives it to the
real brain.h and to simulation/brain.js, and compares every status line, the
motor powers and the exact arm angles.
"""
import json, pathlib, random, re, shutil, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(root / "simulation"))
sys.dont_write_bytecode = True
from build import read_config                                       # noqa: E402

STEPS = 50000
ALL_PARTS = {n: "true" for n in ("HAS_FRONT_SENSOR", "HAS_WALL_SENSORS", "HAS_BIN_SENSOR", "HAS_BATTERY_SENSE")}
VARIANTS = {
    "config.h as it is now": {},
    "prototype, front sensor only": {**ALL_PARTS, "HAS_WALL_SENSORS": "false", "HAS_BIN_SENSOR": "false", "HAS_ARM": "false"},
    "full version, 4 sensors": {**ALL_PARTS, "HAS_ARM": "false"},
    "servo arm fitted": {**ALL_PARTS, "HAS_ARM": "true"},
    "servo arm, wall on left, other battery": {**ALL_PARTS, "HAS_ARM": "true", "WALL_ON_RIGHT": "false", "LEAD_ACID_12V": None},
    "no sensors fitted": {**{n: "false" for n in ALL_PARTS}, "HAS_ARM": "false"},
}

NODE = r"""
const fs = require('fs'), [, , brainFile, configFile, inputFile] = process.argv;
const B = require(brainFile)(JSON.parse(fs.readFileSync(configFile, 'utf8')));
const f = new Float32Array(1), u = new Uint32Array(f.buffer);
const bits = v => { f[0] = v; if (f[0] !== v) throw Error('not a float32: ' + v); return u[0].toString(16).padStart(8, '0'); };
let b = new B.RobotBrain(); const out = [];
for (const line of fs.readFileSync(inputFile, 'latin1').split('\n')) {
  if (!line) continue;
  const m = /^(.)(\d+) ?(.*)$/.exec(line), now = Number(m[2]), n = m[3].split(' ').map(Number);
  switch (m[1]) {
    case 'R': b = new B.RobotBrain(); break;
    case 'C': b.command(m[3], now); break;
    case 'T': b.tick(now); break;
    case 'V': b.setBattery(Math.fround(n[0] / 1000), now); break;
    case 'S': [b.front, b.wallFront, b.wallRear, b.bin][n[0]].add(n[1]); break;
    case 'N': b.nudge(n[0], n[1]); break;
    case 'W': { const s = B.followWall(n[0], n[1]); out.push(`steer ${s.left} ${s.right} ${+s.curve}`); continue; }
  }
  out.push(`${b.leftPower} ${b.rightPower} ${bits(b.armDeg)} ${bits(b.bucketDeg)} ${+b.linked(now)} ${b.statusJson()}`);
}
fs.writeFileSync(1, out.join('\n') + '\n');
"""

ODD = ["", "d=", "d=%00&a=zz&act=xyz&&&=", "v=abc", "v=-5", "v=99999999999999", "v= 120", "v=+150x", "v=", "act=stopping1234",
       "act=", "xact=stop", "d=FF", "d=f", "&&d=F", "a=UD&b=", "act=clean&act=stop", "d=F&act=stop&v=200", "d", "=", "dd=F&d=B", "v=0254"]


def make_inputs(rng, cfg):
    """A made-up day: mostly believable, with bursts of trouble."""
    low = cfg["CELL_LOW_V"] * cfg["BATTERY_CELLS"] * 1000
    wired = cfg["BATTERY_FITTED_V"] * 1000
    now = 0xFFFFFFFF - rng.randrange(60000)                         # the clock wraps early in the run
    level = [90.0, 15.0, 15.0, 12.0]                                # front, wall front, wall rear, container
    volts, hold, linked = low + 1000, "", True
    lines = []
    add = lambda kind, rest="": lines.append(f"{kind}{now} {rest}".rstrip(" ") if not rest else f"{kind}{now} {rest}")
    trouble = [0, 0, 0, 0]

    # A fixed opening, so the cases that luck might miss are always tested.
    def run(ms, front=90, side=15, rear=None, query=""):
        nonlocal now
        for t in range(0, ms, 20):
            now = (now + 20) & 0xFFFFFFFF
            for which, cm in enumerate((front, side, side if rear is None else rear, 12)):
                add("S", f"{which} {cm}")
            if t % 120 == 0:
                add("C", query)
            add("T")
    add("C", "act=auto")                                            # before the sensors are ready
    for side, after in ((15, -1), (15, -2), (15, 28)):              # wall ends, sensors unplugged, bend
        run(1000); add("C", "act=auto"); run(1000, side=side); run(2000, side=after, rear=side if after == 28 else None); add("C", "act=auto")
    for front in (18, -2):                                          # box ahead, front sensor unplugged
        run(1000); add("C", "act=auto"); run(1000); run(1000, front=front); add("C", "act=auto")
    run(1000); add("C", "act=clean"); run(12000); run(300, query="d=F")
    for gap in (0, 980, 1000):                                      # start again just before and just after the STOP hold ends
        for start in ("act=auto", "act=clean"):
            run(300); add("C", "act=stop"); run(gap); add("C", start); run(400)
    for mv in (11250, 11750, 12250, 6750, 7250, 7350):              # exact halves: 11.25 V must show the same digit
        add("V", "0"); add("V", str(mv))
    for mv in (wired - 1, wired, wired + 1):                        # just under and just over "a battery is wired"
        add("V", "0"); add("V", str(int(mv)))
    while len(lines) < STEPS:
        roll = rng.random()
        if roll < 0.0006:
            add("R"); hold = ""
        if roll > (0.9995 if linked else 0.98):                     # the phone goes away, but not for long
            linked = not linked
        now = (now + (rng.choice((5, 7, 10, 10, 16, 20, 20, 33)) if rng.random() < 0.997 else rng.choice((0, 0, 99, 100, 101, 350, 501, 900, 1500, 1501, 2600)))) & 0xFFFFFFFF
        if rng.random() < 0.01:                                     # a request stamped a moment before the last tick
            add("T"); now = (now - rng.randrange(1, 9)) & 0xFFFFFFFF
        for i in range(4):
            if rng.random() < ({0: 0.0007, -1: 0.004, -2: 0.02}[trouble[i]]):
                trouble[i] = 0 if trouble[i] else rng.choice((-1, -2, -2))
            if rng.random() < 0.003:
                level[i] = rng.choice(((4, 19, 20, 21, 24, 25, 60, 130), (8, 15, 30, 59, 60, 90), (8, 15, 30, 59, 60, 90), (2, 4, 5, 6, 7, 11, 15, 18))[i])
            level[i] = min(135, max(0, level[i] + rng.gauss(0, 0.5)))
            if rng.random() < 0.45:
                add("S", f"{i} {trouble[i] or (rng.choice((-1, -2, 3, 0, 134)) if rng.random() < 0.02 else int(level[i]))}")
        if rng.random() < 0.01:                                     # clear road, straight beside the wall
            level[0], level[1] = 90.0, rng.choice((10.0, 15.0, 22.0))
            level[2] = level[1]
        if rng.random() < 0.001:
            trouble[1] = trouble[2] = -1                            # the wall ends
        if rng.random() < 0.1:
            if rng.random() < 0.02:
                volts = rng.choice((low + 1000, low + 1000, low - 400, low + 100, low, low + 200, 100, wired - 1, wired))
            add("V", str(max(0, int(volts + rng.choice((0, 0, rng.gauss(0, 40)))))))
        if linked and rng.random() < 0.2:
            if rng.random() < 0.08:
                hold = rng.choice(("",) * 9 + ("d=F", "d=F", "d=B", "d=L", "d=R", "a=U", "a=D", "b=U", "b=D", "d=F&a=U", "a=D&b=U"))
            q = [hold] if hold else []
            if rng.random() < 0.03:
                q.insert(0, "act=" + rng.choice(("auto",) * 6 + ("clean",) * 2 + ("stop",)))
            if rng.random() < 0.1:
                q.append(f"v={rng.randrange(80, 261, 5)}")
            add("C", rng.choice(ODD) if rng.random() < 0.02 else "&".join(q))
        if rng.random() < 0.003:
            add("N", f"{rng.choice((-5, 5, 0, 90))} {rng.choice((-5, 5, 0, -90))}")
        if rng.random() < 0.02:
            add("W", f"{rng.choice((rng.randrange(0, 70), 999))} {rng.choice((rng.randrange(0, 70), 999))}")
        add("T")
    return lines


def main():
    for tool in ("g++", "node"):
        if not shutil.which(tool):
            sys.exit(f"{tool} was not found. Install it or add it to PATH.")
    original = (root / "DrainBot/config.h").read_text(encoding="utf-8")
    messages = set(re.findall(r'say\([^;]*?"([^"]+)"', (root / "DrainBot/brain.h").read_text(encoding="utf-8")))
    messages |= {"Phone disconnected."}
    seen, modes, compared, ok = set(), {}, 0, True
    with tempfile.TemporaryDirectory(prefix="parity") as tmp:
        jobs = []
        for number, (name, changes) in enumerate(VARIANTS.items()):
            d = pathlib.Path(tmp) / str(number)
            (d / "DrainBot").mkdir(parents=True); (d / "tests").mkdir()
            text = original
            for key, value in changes.items():
                if value is None:                                   # None = the opposite of what config.h says
                    value = "false" if read_config(original)[key] else "true"
                text, count = re.subn(rf"(constexpr bool\s+{key}\s*=\s*)\w+;", rf"\g<1>{value};", text)
                if count != 1:
                    sys.exit(f"config.h: could not set {key}")
            (d / "DrainBot/config.h").write_text(text, encoding="utf-8")
            (d / "DrainBot/secrets_example.h").write_text('#define AP_PASSWORD "not-used-here"\n')
            shutil.copy(root / "DrainBot/brain.h", d / "DrainBot")
            shutil.copy(root / "tests/parity.cpp", d / "tests")
            cfg = read_config(text)
            (d / "config.json").write_text(json.dumps(cfg))
            lines = make_inputs(random.Random(20261223 + number), cfg)
            (d / "in.txt").write_text("\n".join(lines) + "\n", newline="\n")
            build = subprocess.Popen(["g++", "-std=gnu++17", "-Wall", "-Wextra", "-O1", "-static", "-o", str(d / "p.exe"), str(d / "tests/parity.cpp")])
            jobs.append((name, d, lines, build))
        (pathlib.Path(tmp) / "run.js").write_text(NODE)
        for job in jobs:
            job[-1].wait()
        for name, d, lines, build in jobs:
            if build.returncode != 0:
                print(f"BUILD FAILED  {name}"); ok = False; continue
            cpp = subprocess.run([str(d / "p.exe"), str(d / "in.txt")], stdout=subprocess.PIPE, text=True, check=True).stdout.splitlines()
            js = subprocess.run(["node", str(pathlib.Path(tmp) / "run.js"), str(root / "simulation/brain.js"), str(d / "config.json"), str(d / "in.txt")],
                                stdout=subprocess.PIPE, text=True, check=True).stdout.splitlines()
            bad = [i for i in range(max(len(cpp), len(js), len(lines))) if i >= len(cpp) or i >= len(js) or cpp[i] != js[i]]
            compared += len(cpp)
            for line in cpp:
                m = re.search(r'"mode":"(\w+)".*"msg":"([^"]*)"', line)
                if m:
                    modes[m[1]] = modes.get(m[1], 0) + 1; seen.add(m[2])
            print(f"{'ok  ' if not bad else 'FAIL'}  {name}: {len(cpp)} lines, {len(bad)} different")
            if bad:
                ok = False; i = bad[0]
                print("  inputs before the first difference:", *lines[max(0, i - 6):i + 1], sep="\n    ")
                print("  C++:", cpp[i] if i < len(cpp) else "(missing)"); print("  JS: ", js[i] if i < len(js) else "(missing)")
    missed = sorted(messages - seen)
    print(f"{compared} lines compared. Messages reached: {len(messages) - len(missed)} of {len(messages)}. Lines in each mode: {modes}")
    if missed:                                                      # an untested message is not a pass
        ok = False; print("Never reached, so not tested:", *missed, sep="\n  ")
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
