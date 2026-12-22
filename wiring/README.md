# Drain Bot wiring

Do the pictures in order: 1, then 2, then 3. Test after each one.

**The ESP32 pin positions in these drawings are schematic. They are not the real positions. Go by the names printed on your board.** The same goes for the L298N and the sensors.

**The prototype has one sensor: the front one.** The two wall sensors and the container sensor come later. Do not wire them now.

**Motor battery: 12 V lead-acid.** 2 x 18650 (7.4 V) uses the same wiring.

## Resistors to have ready

| Where | Resistors |
|---|---|
| Front sensor | one 1k and one 2k, or three 1k |
| D25 to GND and D33 to GND | two 10k |
| Battery reading, only if you fit it | five 10k |

## Safety first

- **Put the 5 A fuse right at the battery + terminal.** A lead-acid battery can push enough current to melt a wire if something shorts. The fuse only protects the wire that comes after it.
- **Carry spare 5 A fuses. Never fit a bigger one.** If a fuse blows, find the short first.
- Charge the battery off the robot.
- Tape over both battery terminals until you need them.
- Connect the battery last. Switch it off before you move any wire or upload code.
- The chassis is metal. Put cardboard under every board. Tape every bare wire end.
- The motor battery never goes to VIN or 3V3 on the ESP32.
- Leave D12 empty.
- The yellow arm has its own batteries and its own remote. Connect it to nothing.

## Power order: every time

**Starting**

1. Plug in the ESP32 first (USB power bank).
2. Wait until the **DrainBot** Wi-Fi appears on the phone.
3. Then switch on the motor battery.

**Finishing**

1. Switch the motor battery off first.
2. Then unplug the ESP32.

## The whole robot on one page

![Map of the whole robot](overview.png)

This is only a map. Do not wire from it. Dashed boxes are for later.

## Step 1: motors and motor power

![Motors and motor power](1-motors-and-power.png)

Battery not connected. USB unplugged. Wheels off the table.

1. On both L298Ns, pull off the ENA jumper and the ENB jumper. Leave the 5V jumper on.
2. Each pulled jumper leaves two pins. Put tape on the back pin. It carries 5 V.
3. Mark one board LEFT and the other RIGHT.
4. LEFT board: left front motor to OUT1 and OUT2. Left rear motor to OUT3 and OUT4.
5. RIGHT board: right front motor to OUT1 and OUT2. Right rear motor to OUT3 and OUT4.
6. Red motor lead to OUT1 or OUT3. Black motor lead to OUT2 or OUT4.
7. Fix the 5 A fuse holder on the battery + wire, right at the battery. Then the switch. Carry spare 5 A fuses and never fit a bigger one. Do not connect the battery yet.
8. From the switch, run one thick wire to "12V" on each L298N.
9. From battery -, run one thick wire to "GND" on each L298N.
10. Run one wire from L298N GND to a GND pin on the ESP32.
11. Run one wire from the other ESP32 GND pin to the breadboard - rail.
12. Leave the "5V" screw empty on both boards.
13. LEFT board: ENA and ENB into one breadboard row. Then one wire from that row to D25.
14. **Put a 10k resistor from that same row to the - rail.**
15. LEFT board: IN1 and IN3 into a new row, then to D26. IN2 and IN4 into a new row, then to D27.
16. RIGHT board: ENA and ENB into a new row, then to D33.
17. **Put a 10k resistor from that same row to the - rail.**
18. RIGHT board: IN1 and IN3 into a new row, then to D14. IN2 and IN4 into a new row, then to D13.
19. Do checks 1 to 8 below before you drive.

**Why the two 10k resistors?** While the ESP32 starts or restarts, nothing controls D25 and D33. The L298N can read that as "on", and the wheels can kick. The resistors hold both lines off. They are strongly recommended. 1k also works.

If one wheel turns backwards, switch off and swap its two motor wires.

## Step 2: the front sensor

![The front sensor](2-one-sensor.png)

Battery off. USB unplugged. There is only one sensor to wire.

1. ESP32 VIN to the breadboard + rail. The - rail is already on ESP32 GND from step 1.
2. Sensor VCC to the + rail. Sensor GND to the - rail.
3. Sensor TRIG straight to D21. No resistor.
4. Sensor ECHO to an empty row. This is ROW 1.
5. A 1k resistor from ROW 1 to another empty row. This is ROW 2.
6. A 2k resistor from ROW 2 to the - rail. No 2k? Use two 1k end to end.
7. One wire from ROW 2 to D35.
8. Look again: ECHO never goes straight to the ESP32.
9. Do checks 9 and 10 below.

Some breadboards have rails that are cut in the middle. If you use both halves, join them with a short wire.

## Step 3: battery reading (optional)

![Battery reading](3-battery-reading.png)

Leave this out if time is short. Then set `HAS_BATTERY_SENSE = false` in `config.h`.

1. Battery off. USB unplugged.
2. Find six empty rows. Call them A to F. Do not use the sensor rows or the motor rows.
3. Put a 10k resistor from A to B, B to C, C to D, D to E, and E to F. That is five resistors.
4. One thin wire from "12V" on the LEFT L298N to ROW A.
5. ROW F to GND.
6. Do not connect D32 yet. Do check 11 below first.
7. Battery off again. Then ROW E to D32.
8. In `config.h`, set `LEAD_ACID_12V = true` for the 12 V lead-acid battery. Use `false` for 2 x 18650.

## Pin table

### Prototype: wire these

| Part | Pin on the part | ESP32 pin |
|---|---|---|
| LEFT L298N | ENA + ENB | **D25** |
| LEFT 10k pull-down | one leg (other leg to GND) | **D25** |
| LEFT L298N | IN1 + IN3 | **D26** |
| LEFT L298N | IN2 + IN4 | **D27** |
| RIGHT L298N | ENA + ENB | **D33** |
| RIGHT 10k pull-down | one leg (other leg to GND) | **D33** |
| RIGHT L298N | IN1 + IN3 | **D14** |
| RIGHT L298N | IN2 + IN4 | **D13** |
| Front sensor | TRIG | **D21** |
| Front sensor | ECHO, after the resistors | **D35** |
| Front sensor | VCC | **VIN** (5 V from USB) |
| Front sensor and both L298Ns | GND | **GND** |
| Battery reading (optional) | ROW E (junction) | **D32** |
| Nothing | Leave empty | **D12** |

The 10k resistor and the L298N share one row, so only one wire goes to D25 and one to D33.

### Later: not needed for the prototype

Do not wire these now. Leave these ESP32 pins empty.

| Part | Pin on the part | ESP32 pin |
|---|---|---|
| Wall front sensor | TRIG | **D22** |
| Wall front sensor | ECHO, after the resistors | **D34** |
| Wall rear sensor | TRIG | **D23** |
| Wall rear sensor | ECHO, after the resistors | **VN** |
| Container sensor | TRIG | **D4** |
| Container sensor | ECHO, after the resistors | **VP** |

VN is GPIO 39. VP is GPIO 36.

When you add one later, wire it like the front sensor. Use two new rows, its own 1k and 2k, and the same + and - rails. Then set `HAS_WALL_SENSORS` or `HAS_BIN_SENSOR` to `true` in `config.h` and upload again. The wall sensors work as a pair, so add both.

## Before you switch on: multimeter checks

**Battery not connected. USB unplugged.** Set the meter to beep (continuity).

1. L298N "12V" to L298N "GND". It must not keep beeping. One short beep is fine.
2. LEFT GND to RIGHT GND, then to ESP32 GND, then to the - rail. Every pair must beep.
3. L298N "12V" to ESP32 VIN, then to 3V3. Neither may beep.
4. L298N "12V" to the metal chassis, then "GND" to the metal chassis. Neither may beep.
5. Each back pin behind ENA and ENB to D25, then to D33. None may beep.

**Pull the six signal wires out of the ESP32.** Leave their other ends in the breadboard.

6. Set the meter to ohms. Measure from each ENA + ENB row to the - rail. It should read near 10,000 ohm (near 1000 if you used 1k).

**Now connect the battery and switch on.** Set the meter to DC volts, 20 V range. Black probe on L298N GND.

7. Red probe on "12V" of each L298N. It should read about 12 to 12.8 V, with no minus sign. A minus sign means + and - are swapped: switch off now. Above 13 V: switch off, let the battery rest off the charger, then measure again.
8. Red probe on each back pin behind ENA and ENB. It reads about 5 V. This is the pin you must not use. Switch off. Put the six signal wires back.

**Battery off. Front sensor.**

9. USB unplugged. Measure each resistor before you fit it: 1k reads near 1000 ohm, 2k reads near 2000 ohm.
10. USB plugged in. Set the meter to DC volts. Black probe on the - rail, red probe on the + rail. It should read about 4.5 to 5.2 V.

**Only for step 3. D32 wire not connected. Battery on.**

11. Measure ROW E to GND. A 12.7 V battery gives about 2.5 V. A 12.0 V battery gives about 2.4 V. Above 3 V: do not connect D32. Find the wrong resistor.

## While it runs

- Lift the wheels off the table for every first test.
- If anything smells, smokes or gets hot, switch off and disconnect the battery.
- If a wheel is stuck, stop the motors. A stuck motor heats the L298N.
- If the power bank turns itself off after a minute, try another one. Some switch off when the load is small.

## Wire colours

| Colour in the pictures | What it is |
|---|---|
| Red, thick | battery + |
| Black, thick | battery - and ground |
| Red, thin | 5 V to the sensor, and battery + to ROW A in picture 3 |
| Black, thin | ground |
| Purple | ENA + ENB |
| Orange | IN1 + IN3 |
| Brown | IN2 + IN4 |
| Grey | motor leads |
| Blue | TRIG |
| Blue, very thick | USB cable |
| Green | ECHO, and the battery reading |

In the map picture, purple means all three motor signals, and blue means all four wires of the front sensor.

You do not need these exact colours. Keep red for + and black for ground. Put a small tape label on both ends of every other wire. Use thick wire for the battery and the motors. Thin jumper wires get hot there.

## Changing a pin

The pictures read the pin numbers from `DrainBot/config.h`. After a change, run these in this folder:

```
python make_diagrams.py --png
python make_diagrams.py --check
```

The check also tells you if the table on this page is out of date.
