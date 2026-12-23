# Drain Bot

A semi-autonomous drain cleaning robot. A phone drives the car, a sensor stops it at
obstacles, and a robotic arm scoops waste into a container.

This is a **prototype with one sensor**. The next version adds three more, so it can
follow the drain wall by itself and tell you when the container is full. That code is
already here and runs in the simulation.

## Two simulations

**Open it now, on a phone or laptop: https://jagannathanpraneeth-blip.github.io/drainbot/**

1. **Drain drive, works offline.** This is the one in the link. To use it without internet, download this project (green **Code** button, then
   **Download ZIP**), unzip it, and open [`simulation/index.html`](simulation/index.html).
   It runs in any browser with nothing to install.
2. **Realistic 3D model, needs internet.** The same robot code on a simulated ESP32, with the
   wiring. Follow the steps in [`simulation/velxio/`](simulation/velxio/README.md).

![The 3D model](simulation/velxio/A-prototype.png)

## What works so far

| Part | State |
|---|---|
| Robot code | Passes its tests on a PC. Builds and starts on a real ESP32 DevKit V1 |
| Wi-Fi and phone page | A real phone joined the robot's Wi-Fi and opened the page (23 Dec 2026). Not yet used to drive the motors |
| Motors, sensor, battery | **Not tested on the real robot yet** |
| Following the wall, container alert | Next version. Works in simulation only |
| Robotic arm | A ready-made arm with its own remote. The ESP32 does not control it |
| Waterproofing and floats | Part of the design. **Not water tested** |

Update this table as you test each part. Only say something works once you have seen it work.

## What is in here

| Folder | What it is for |
|---|---|
| [`simulation/`](simulation/) | The robot in a browser, with the real phone page |
| [`wiring/`](wiring/README.md) | Wiring pictures, step by step |
| [`Drain-Bot-Build-Guide.pdf`](Drain-Bot-Build-Guide.pdf) | Parts, wiring, build order, demo plan, questions and answers |
| [`DrainBot/`](DrainBot/) | The ESP32 code. Open `DrainBot.ino` |
| [`tests/`](tests/) | Checks that run on a PC |

## Parts

ESP32 DevKit V1, 2 L298N motor drivers, a chassis with 4 geared motors, 1 HC-SR04 sensor
(up to 4 later), a 12 V lead-acid motor battery with a 5 A fuse and a switch, a USB power bank
for the ESP32, 1k, 2k and 10k resistors, and a robotic arm with its own remote.

Using 2 x 18650 (7.4 V) instead? Set `LEAD_ACID_12V` to `false` in the same file as below.

To add the other sensors later, wire them and set `HAS_WALL_SENSORS` and
`HAS_BIN_SENSOR` to `true` in [`DrainBot/config.h`](DrainBot/config.h).

## Put the code on the ESP32

1. In Arduino IDE, install **esp32 by Espressif** from the Boards Manager. No other library is needed.
2. In the `DrainBot` folder, copy `secrets_example.h`, name the copy `secrets.h`, and choose a Wi-Fi password.
   If you skip this, the password is `change-me-123`, which anyone can read here.
3. Open `DrainBot/DrainBot.ino`. Choose the board **DOIT ESP32 DEVKIT V1** and its port, then Upload.
   If it stays on "Connecting...", hold the **BOOT** button.

## Drive it

1. Turn off mobile data and join the Wi-Fi called **DrainBot**.
2. Open `http://192.168.4.1`.
3. Open the page on one phone only, and keep its screen on.
4. Hold an arrow to drive. **STOP** always wins. With the wall sensors fitted, **Follow wall** appears too.

The car stops if you let go, if the phone disconnects, or if something is 20 cm ahead.

## Before you connect the motor battery

- Follow [the wiring steps](wiring/README.md) in order, and test one stage at a time.
- Put the fuse right next to the battery.
- Fit the two 10k resistors from D25 and D33 to GND, so the wheels cannot kick while the ESP32 starts.
- Plug in the ESP32 first, wait for its Wi-Fi, then switch on the motor battery.
- Never connect the motor battery to the ESP32. It gets its power from USB only.
- Lift the wheels off the table for the first motor test.
- Never connect the arm to the motor battery or the ESP32.

## How it decides

```
phone  ->  ESP32 Wi-Fi page  ->  brain.h  ->  2 x L298N  ->  4 motors
                                    ^
          front sensor, battery (later: wall x 2, container)
```

All the decisions are in [`DrainBot/brain.h`](DrainBot/brain.h), which has no ESP32
code in it. That is why the same rules can be tested on a PC.

- **Obstacle ahead:** at 20 cm, Forward locks. It unlocks at 25 cm, so it does not flicker on and off.
- **Straight or bend (next version):** two sensors face the wall. Equal readings mean the car is
  parallel to it. If the front one suddenly reads much more, the wall has turned
  away, so the car slows down and turns with it.
- **Bad readings:** it uses the middle one of the last three, so one wrong echo is ignored.

## Run the checks

Needs Python, g++ and Node.js.

```
python tests/run_tests.py
python tests/parity_test.py
```

The first tests the robot's decisions. The second checks that the simulation makes
the same decisions as the real code.

## Known limits

- It cannot tell the end of a wall from a bend. Put a box at the end so it stops.
- Soft things such as cloth and foam absorb the sound, so the sensors miss them.
- The motor speeds are a careful guess for 12 V, because the motors' label could not be read.
- HC-SR04 sensors are not waterproof.
