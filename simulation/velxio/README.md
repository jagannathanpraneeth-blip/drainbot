# Drain Bot in 3D (Velxio)

A 3D model of the robot, driven by the real robot code running on a simulated ESP32.
It runs in the browser at https://velxio.dev. No account is needed.

![Project A](A-prototype.png)

| Project | What it is | Files |
|---|---|---|
| **A** | The prototype as wired today: one HC-SR04 in front | `A-prototype.vlx`, `A-prototype-firmware.bin` |
| **B** | The planned next version: four HC-SR04, with Follow wall | `B-full-version.vlx`, `B-full-version-firmware.bin` |

## Open it

Do this before the display. You need internet and a **maximized** browser window. In a small window Velxio hides the File menu.

1. Close other programs and extra browser tabs. This makes the simulation faster.
2. Open https://velxio.dev/editor. If "Start a new project" appears, press **Cancel**.
3. **File > Import project**, choose `A-prototype.vlx`.
4. **File > Upload firmware**, choose `A-prototype-firmware.bin`.
5. If the "Velxio AI" panel is open on the right, close it with its **>>** button. The 3D view gets wider.
6. Press **Run** (green triangle). Wait until the text on the 3D view changes from "Starting the ESP32, please wait" to "Ready". This takes about 5 to 15 seconds.

For project B do the same with the two B files. Always use the `.vlx` and `.bin` of the same letter.
Press **Stop** (red square) when you are not showing it.

## Show it

**Project A**

1. Hold the up arrow. Let go. The robot stops.
2. Press **Put a box ahead**, then hold the up arrow. The robot stops by itself. Hold it again: forward is locked.
3. Hold the down arrow. Back still works.
4. Press **Take the box away**, drive, then press **STOP**.
5. **Arm remote: scoop** plays the arm movement (see "What is different").

**Project B**

1. Press **Follow wall** once. The robot drives alone, follows the bend, and stops at the box at the end.
2. After STOP, wait one second before pressing Follow wall again. The robot refuses it before that, on purpose.

Keyboard: arrow keys, Space = STOP, W = Follow wall. Click the 3D view first.

In the Serial Monitor you can type `f`, `b`, `l`, `r`, `s` (stop) or `x`. `x` switches the phone off, and the robot should stop by itself.

## If something is wrong

- **"Running slowly on this computer"**: close other programs, press **Light**, and hold buttons longer.
- **Buttons do nothing**: press Run, and check that you uploaded the `.bin` of the same letter.
- **It stopped after a long time**: the free plan stops an ESP32 after 1 hour. Press Run again.
- **No internet, or it is too slow**: use the offline simulation, `../index.html`.

## What is different from the real robot

- **No phone page.** The free plan cannot open the robot's own Wi-Fi page. The buttons send the same commands, at the same pace, to the same code. This part is `phone_buttons.h`.
- `brain.h` is the same file as on the robot. In A, `config.h` is also the same. In B, two lines are changed: `HAS_WALL_SENSORS` and `HAS_BIN_SENSOR` are `true`.
- The circuit has push buttons and a small LED on D2. The real robot has no push buttons, and its LED is on the ESP32 board.
- **The arm is only an animation.** The real arm has its own remote and is not connected to the ESP32.
- Speed, turning and size are estimates, not measured on the robot. Mud, slipping and bad echoes are not simulated.
- The 3D robot follows the motor pins. It does not notice an empty battery or a switched off power switch.

## What was tested

23 December 2026, on this laptop (Intel i5-6300U, HD Graphics 520), in the browser inside the Claude app, with real mouse clicks. Nothing here was tested on the real robot.

| Test | Result |
|---|---|
| A: one short click on Forward | moved 9 to 11 cm forward |
| A: one short click on Back | moved 9 cm back |
| A: one short click on Left, Right | turned 47 and 41 degrees |
| A: STOP while driving | motors at 0 within about 0.15 s, then it rolled about 2 cm more |
| A: Forward held towards a box (2 runs) | stopped by itself, 13 cm from the box, no contact |
| B: Follow wall, 330 cm with a 30 degree bend (2 runs) | no contact, never closer than 11 cm to the wall, stopped 14 and 15 cm from the box |
| Battery reading | 12.6 V from a 12.6 V battery |
| Speed of the ESP32 | mostly 60 to 90% of real time. 5 to 25% just after Run, in the first minute, or when the PC is busy |

The steps above were then followed again from an empty Velxio page, in a 1366 x 768 window, with project A:
it started in under 8 seconds and ran at 47 to 92% of real time. Forward, Back, Left, Right and STOP all
responded. It stopped by itself 10 cm from the box and locked Forward. The robot can lag a little behind the
buttons when the speed is low.

The test tool cannot keep a mouse button down, so "held" means many quick clicks that join into one long press.
After the B runs, one pile of leaves was moved 7 cm. B was not run again after that. A was.

**Not tested:** Chrome or Edge on this laptop, the full screen button (it did not open inside the Claude app), a run of one hour, typing `x`, and Run without the `.bin` file. Without it, Velxio builds the code online, and without an account that is limited to 3 builds.

**Does not work:** the unmodified `DrainBot.ino` loads and runs, but very slowly (under 10%), and its phone page cannot be opened on the free plan.

## For the builder

`python simulation/velxio/build.py` makes both `.vlx` files again from `DrainBot/`, `phone_buttons.h` and `world.html`. Add `--check` to see if they are up to date.
The `.bin` files are not made by this script. After a change in `DrainBot/` or `phone_buttons.h`, run `build.py --sketch A FOLDER`, compile that folder for "ESP32 Dev Module", and use the new `.merged.bin`.
`secrets.h` is never read. The projects contain only `secrets_example.h`.

![Project B](B-full-version.png)
