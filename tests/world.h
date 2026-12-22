// A simple simulated robot and drain, used only for testing on a PC.
#pragma once
#include <math.h>
#include <vector>
#include "../DrainBot/brain.h"

struct Seg { double x1, y1, x2, y2; };

struct World {
  std::vector<Seg> walls;
  double x = 0, y = 0, th = 0;            // cm, radians. th = 0 faces +x
  double binLevelCm = BIN_EMPTY_CM;
  float volts = CELL_LOW_V * BATTERY_CELLS + 1.0f;   // a healthy battery of the fitted type
  double minClear = 999;                  // closest any corner came to a wall
  uint32_t nextPing = 0; int turn = 0; uint32_t nextBat = 0;
  int wasStep = 0;

  double ray(double ox, double oy, double a) const {
    double best = 1e9, dx = cos(a), dy = sin(a);
    for (auto& s : walls) {
      double ex = s.x2 - s.x1, ey = s.y2 - s.y1, d = dx * ey - dy * ex;
      if (fabs(d) < 1e-9) continue;
      double t = ((s.x1 - ox) * ey - (s.y1 - oy) * ex) / d;
      double u = ((s.x1 - ox) * dy - (s.y1 - oy) * dx) / d;
      if (t > 0 && u >= 0 && u <= 1 && t < best) best = t;
    }
    return best;
  }
  // Sensor mounted at (fx forward, fy left) looking in direction `look`.
  int sense(double fx, double fy, double look) const {
    double ox = x + fx * cos(th) - fy * sin(th), oy = y + fx * sin(th) + fy * cos(th);
    double d = ray(ox, oy, th + look);
    return d > 135 ? NO_ECHO : (int)d;
  }
  double clearance() const {
    double best = 999;
    for (int i = 0; i < 4; i++) {
      double fx = i < 2 ? 12 : -12, fy = i % 2 ? 9 : -9;
      double cx = x + fx * cos(th) - fy * sin(th), cy = y + fx * sin(th) + fy * cos(th);
      for (auto& s : walls) {
        double ex = s.x2 - s.x1, ey = s.y2 - s.y1;
        double t = ((cx - s.x1) * ex + (cy - s.y1) * ey) / (ex * ex + ey * ey);
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        double d = hypot(cx - s.x1 - t * ex, cy - s.y1 - t * ey);
        if (d < best) best = d;
      }
    }
    return best;
  }
  // Speed follows the average voltage. The L298N loses about 2 V, and the motors
  // need about 1.5 V to start. GUESS until the real car is timed: 11.5 cm/s per volt,
  // which is 45 cm/s flat out on 7.4 V and about 105 cm/s flat out on 12.7 V.
  double cmPerVolt = 11.5;
  double wheel(int p) const {
    double v = abs(p) / 255.0 * ((LEAD_ACID_12V ? 12.7 : 7.4) - 2.0) - 1.5;
    double s = v <= 0 ? 0 : v * cmPerVolt;
    return p < 0 ? -s : s;
  }
  void step(RobotBrain& b, uint32_t now, double dt) {
    double l = wheel(b.leftPower), r = wheel(b.rightPower);
    th += (r - l) / (16 * 1.5) * dt;
    x += (l + r) / 2 * cos(th) * dt;
    y += (l + r) / 2 * sin(th) * dt;
    double c = clearance();
    if (c < minClear) minClear = c;

    if (now >= nextPing) {                // same order and timing as DrainBot.ino
      nextPing = now + 35;
      const double side = WALL_ON_RIGHT ? -M_PI / 2 : M_PI / 2, sy = WALL_ON_RIGHT ? -9 : 9;
      if (turn % 2 == 0) b.front.add(sense(12, 0, 0));
      else if (turn == 1) b.wallFront.add(sense(10, sy, side));
      else if (turn == 3) b.wallRear.add(sense(-10, sy, side));
      else b.bin.add((int)binLevelCm);
      turn = (turn + 1) % 6;
    }
    if (now >= nextBat) { nextBat = now + 200; b.setBattery(volts, now); }
  }
};
