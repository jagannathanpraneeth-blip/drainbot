"""Tests the robot's code on a PC. Needs g++.   python tests/run_tests.py

Builds the tests four times (one sensor, both batteries, and a servo arm), and
type-checks the ESP32 sketch exactly as config.h has it now.
"""
import pathlib, re, shutil, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parent.parent
ok = True
with tempfile.TemporaryDirectory() as tmp:
    jobs = []
    for name, arm, lead, extra in (("one front sensor", "false", "true", "false"), ("four sensors, 12 V", "false", "true", "true"),
                                   ("four sensors, 7.4 V", "false", "false", "true"), ("servo arm fitted", "true", "true", "true")):
        d = pathlib.Path(tmp) / name.replace(" ", "_")
        shutil.copytree(root / "DrainBot", d / "DrainBot")
        shutil.copytree(root / "tests", d / "tests")
        cfg = d / "DrainBot/config.h"
        text = re.sub(r"(constexpr bool HAS_\w+\s*= )\w+;", r"\g<1>true;", cfg.read_text(encoding="utf-8"))
        text = re.sub(r"(LEAD_ACID_12V\s*= )\w+;", rf"\g<1>{lead};", text)
        text = re.sub(r"(HAS_(?:WALL_SENSORS|BIN_SENSOR)\s*= )\w+;", rf"\g<1>{extra};", text)
        cfg.write_text(re.sub(r"(HAS_ARM\s*= )\w+;", rf"\g<1>{arm};", text), encoding="utf-8")
        exe = d / "t.exe"
        cmd = ["g++", "-std=gnu++17", "-Wall", "-Wextra", "-O1", "-static", "-o", str(exe), str(d / "tests/brain_test.cpp")]
        jobs.append((name, exe, subprocess.Popen(cmd)))
    for core, std in ((2, "gnu++11"), (3, "gnu++2a")):
        cmd = ["g++", f"-std={std}", "-Wall", "-Wextra", "-fsyntax-only", f"-I{root / 'tests/stubs'}",
               f"-DESP_ARDUINO_VERSION_MAJOR={core}", "-x", "c++", str(root / "DrainBot/DrainBot.ino")]
        jobs.append((f"sketch type-check, ESP32 core {core}.x", None, subprocess.Popen(cmd)))
    for name, exe, build in jobs:
        if build.wait() != 0:
            print(f"BUILD FAILED  {name}"); ok = False
        elif exe is None:
            print(f"ok            {name}")
        else:
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout.splitlines()
            fails = [line for line in out if line.startswith("FAIL")]
            print(f"{out[-1]:20s}  {name}", *fails, sep="\n  " if fails else "")
            ok = ok and not fails
sys.exit(0 if ok else 1)
