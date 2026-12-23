# Drain Bot: notes for working on this code

ESP32 DevKit V1 robot. A phone drives it and two L298Ns run four motors. The prototype has one HC-SR04 (front). Three more are planned: the code is ready but switched off in `config.h`.

- `DrainBot/config.h`: pins and settings. The only file a builder should need to edit.
- `DrainBot/brain.h`: every decision, in plain C++ with no ESP32 code, so it runs in PC tests.
- `DrainBot/DrainBot.ino`: hardware only. `DrainBot/page.h`: the phone page.
- `simulation/index.html` (from `simulation/src/template.html`), the `.vlx` files and the pictures in `wiring/` are generated. Edit their sources and rebuild:
  `python simulation/build.py`, `python wiring/make_diagrams.py`.
- The guide PDF is built from `guide/build-guide.html` with `guide/make-pdf.ps1`.

## Checks

```
python tests/run_tests.py          # robot decisions, needs g++
python tests/parity_test.py        # simulation makes the same decisions, needs g++ and Node.js
python simulation/build.py --check
python wiring/make_diagrams.py --check
python simulation/velxio/build.py --check
```

## Rules

- `secrets.h` is private and ignored by Git. Never put the password anywhere else.
- If a pin changes in `config.h`, update the guide's pin table and rebuild the diagrams.
- After a change in `DrainBot/`, rebuild both simulations. The Velxio `.bin` files must be compiled again by hand (see its README).
- The web link serves the `gh-pages` branch, which holds a copy of `simulation/index.html` named `index.html`. Push a new copy there after a rebuild.
- `brain.js` is a copy of `brain.h`. Change both, then run the parity test.
- Do not write that something works on the robot until it has been tested on the robot.
