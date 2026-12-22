// Runs the robot's real decision code against made-up situations.
#include <functional>
#include <string>
#include "world.h"

int passed = 0, failed = 0;
void check(bool ok, const char* what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); ok ? passed++ : failed++; }

struct Rig {
  RobotBrain b; World w; uint32_t now;
  explicit Rig(uint32_t start = 1000) : now(start) { w.nextPing = start; w.nextBat = start; }
  // Run for `ms`, sending `held` every 120 ms like the phone does (nullptr = phone gone).
  void run(uint32_t ms, const char* held = "", std::function<void()> each = nullptr) {
    for (uint32_t t = 0; t < ms; t += 10) {
      if (held && t % 120 == 0) b.command(held, now);
      b.tick(now);
      w.step(b, now, 0.01);
      if (each) each();
      now += 10;
    }
  }
  void wallRight(double gap) { w.walls.push_back({-100, -9 - gap, 1000, -9 - gap}); }
  bool still() const { return b.leftPower == 0 && b.rightPower == 0; }
  bool said(const char* s) const { return strstr(b.message(), s) != nullptr; }
};

// The one-sensor prototype: only the front sensor is wired.
int prototypeTests() {
  puts("-- One front sensor");
  { Rig r; r.run(500, "d=F"); check(!r.still(), "drives from the phone");
    r.run(300, "act=stop"); check(r.still(), "STOP works"); }
  { Rig r; r.w.walls.push_back({70, -50, 70, 50}); r.run(500); r.run(6000, "d=F&v=255");
    double gap = 70 - (r.w.x + 12); check(r.still() && r.b.blocked() && gap > 8, "stops before an obstacle at full speed");
    r.run(300, "d=B"); check(!r.still(), "reverse still allowed"); }
  { Rig r; r.wallRight(15); r.run(1500); r.b.command("act=auto", r.now); r.run(500);
    check(r.b.mode() == Mode::Manual && r.still(), "Follow wall is refused without wall sensors"); }
  { Rig r; r.w.binLevelCm = 1; r.run(5000); check(!r.b.full(), "no container alert without its sensor"); }
  { Rig r; r.run(500, "d=F"); r.run(1700, nullptr); check(r.still() && r.said("disconnected"), "phone gone: stops"); }
  { Rig r; r.run(500); for (int i = 0; i < 6; i++) r.b.front.add(FAULT); check(r.b.front.report() == FAULT, "a dead front sensor is reported"); }
  printf("\n%d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}

int main() {
  if (!HAS_WALL_SENSORS) return prototypeTests();
  puts("-- Driving and phone link");
  { Rig r; r.run(500); check(r.still(), "stays still until told to move");
    r.run(400, "d=F&v=150"); check(r.b.leftPower == 150 && r.b.rightPower == 150, "forward uses the chosen speed");
    r.run(300, "d=S"); check(r.still(), "releasing the button stops it");
    r.run(300, "d=L"); check(r.b.leftPower < 0 && r.b.rightPower > 0, "left spins left");
    r.run(300, "d=B"); check(r.b.leftPower < 0 && r.b.rightPower < 0, "back goes back"); }
  { Rig r; r.run(500); r.run(300, "d=F"); r.run(600, ""); check(r.still(), "lost release message: stops after 0.5 s"); }
  { Rig r; r.run(500); r.run(300, "d=F"); r.run(1700, nullptr); check(r.still() && r.said("disconnected"), "phone gone: stops and says so"); }
  { Rig r; r.run(300); r.b.command("d=F&v=9999", r.now); r.b.tick(r.now); check(r.b.leftPower == SPEED_MAX, "speed is capped"); 
    r.b.command("d=%00&a=zz&act=xyz&&&=", r.now); r.b.tick(r.now); check(r.still(), "nonsense request means stop, not move"); 
    r.b.command("d=", r.now); r.b.tick(r.now); check(r.still(), "empty drive value means stop"); }
  { Rig r; r.run(300); r.b.command("d=F", r.now + 5); r.b.tick(r.now); check(!r.still(), "a request stamped slightly later is not seen as a timeout"); }
  { Rig r(0xFFFFFFFFu - 1500); r.run(600); r.run(2500, "d=F"); check(!r.still(), "keeps driving when the 49-day clock wraps"); }

  { Rig r; r.wallRight(15); r.run(1000); r.b.command("act=stop", r.now); r.run(400); r.b.command("act=auto", r.now);
    check(r.b.mode() == Mode::Manual, "a late Follow wall request cannot restart it right after STOP");
    r.run(1000); r.b.command("act=auto", r.now); check(r.b.mode() == Mode::Auto, "a second later Follow wall works again"); }

  puts("-- Obstacle stop");
  { Rig r; r.w.walls.push_back({70, -50, 70, 50}); r.run(500); r.run(6000, "d=F&v=255");
    double gap = 70 - (r.w.x + 12);
    check(r.still() && gap > 8, "stops before an obstacle at full speed"); printf("      stopped %.1f cm away\n", gap);
    r.run(300, "d=F"); check(r.still(), "forward stays locked");
    r.run(300, "d=R"); check(!r.still(), "turning still allowed");
    r.run(300, "d=B"); check(!r.still(), "reverse still allowed"); }
  { Rig r; for (int i = 0; i < 3; i++) r.b.front.add(100); r.b.front.add(5); r.b.command("d=F", r.now); r.b.tick(r.now);
    check(!r.still(), "one false echo does not stop it"); r.b.front.add(5); r.b.tick(r.now); check(r.still(), "two in a row do"); }

  puts("-- Wall following (Auto)");
  { Rig r; r.wallRight(15); r.run(100); r.b.command("act=auto", r.now); check(r.b.mode() == Mode::Manual && r.said("starting"), "waits until the sensors have settled"); }
  { Rig r; r.run(1000); r.b.command("act=auto", r.now); check(r.b.mode() == Mode::Manual && r.said("No wall"), "refuses with no wall"); }
  { Rig r; r.wallRight(15); r.run(400); for (int i = 0; i < 6; i++) r.b.front.add(FAULT);
    r.b.command("act=auto", r.now); check(r.b.mode() == Mode::Manual && r.said("Front sensor"), "refuses if the front sensor is dead"); }
  { Rig r; r.wallRight(15); r.run(1000); for (int i = 0; i < 6; i++) r.b.wallRear.add(FAULT);
    r.b.command("act=auto", r.now); check(r.b.mode() == Mode::Manual && r.said("Wall sensor"), "refuses if a wall sensor is dead, and names it"); }
  for (double start : {8.0, 15.0, 28.0}) {
    Rig r; r.wallRight(start); r.run(1000); r.b.command("act=auto", r.now); r.run(15000);
    double gap = r.w.clearance(); char m[90];
    snprintf(m, sizeof m, "straight wall, start %.0f cm: ends at %.1f cm, closest %.1f cm", start, gap, r.w.minClear);
    check(r.b.mode() == Mode::Auto && fabs(gap - 15) < 4 && r.w.minClear > 3, m); }
  for (double deg : {-30.0, -45.0, -60.0, -90.0, 30.0}) {          // - = wall turns away, + = towards
    Rig r; double a = deg * M_PI / 180;
    r.w.walls.push_back({-100, -24, 90, -24});
    r.w.walls.push_back({90, -24, 90 + 600 * cos(a), -24 + 600 * sin(a)});
    r.run(1000); r.b.command("act=auto", r.now); r.run(16000);
    double err = fabs(remainder(r.w.th - a, 2 * M_PI)) * 180 / M_PI; char m[120];
    snprintf(m, sizeof m, "%3.0f deg bend %s: %s, heading off by %.0f deg, closest %.1f cm (%s)", fabs(deg), deg < 0 ? "away   " : "towards",
             r.b.mode() == Mode::Auto ? "still following" : "stopped", err, r.w.minClear, r.b.message());
    check(r.b.mode() == Mode::Auto && err < 15 && r.w.minClear > 1, m); }
  // The front sensor cannot tell a wall turning sharply inwards from an obstacle, so it stops.
  { Rig r; r.w.walls.push_back({-100, -24, 90, -24}); r.w.walls.push_back({90, -24, 500, 386});
    r.run(1000); r.b.command("act=auto", r.now); r.run(12000);
    check(r.still() && r.said("Obstacle") && r.w.minClear > 3, "sharp 45 deg bend towards it: stops safely, operator steers"); }
  // It cannot tell the end of a wall from a bend either, so the display wall needs a box at its end.
  { Rig r; r.w.walls.push_back({-100, -24, 90, -24}); r.w.walls.push_back({90, -30, 90, 30});
    r.run(1000); r.b.command("act=auto", r.now); r.run(12000);
    check(r.still() && r.said("Obstacle") && r.w.minClear > 8, "box at the end of the wall: stops in front of it"); }
  { Rig r; r.wallRight(15); r.run(1000); r.b.command("act=auto", r.now); r.run(1000); r.w.walls.clear(); r.run(4000);
    check(r.still() && r.b.mode() == Mode::Manual && r.said("Wall lost"), "wall disappears completely: gives up and stops"); }
  { Rig r; r.wallRight(15); r.w.walls.push_back({110, -20, 110, 40}); r.run(1000); r.b.command("act=auto", r.now); r.run(9000);
    check(r.still() && r.said("Obstacle"), "obstacle in Auto: stops and hands back control"); }
  if (HAS_ARM) { Rig r; r.wallRight(15); r.run(1000); r.run(1500, "a=D"); bool down = r.b.armDeg == ARM_LIMIT_LOW, early = false;
    r.b.command("act=auto", r.now); r.run(3000, "", [&] { if (!r.still() && r.b.armDeg != ARM_TRAVEL) early = true; });
    check(down && !early && !r.still(), "Auto lifts the bucket first, then drives"); }
  { Rig r; r.wallRight(15); r.run(1000); r.b.command("act=auto", r.now); r.run(1000); bool was = r.b.mode() == Mode::Auto; r.run(200, "d=L");
    check(was && r.b.mode() == Mode::Manual, "touching the drive pad takes over from Auto"); }
  { Rig r; r.wallRight(15); r.run(1000); r.b.command("act=auto", r.now); r.run(500); r.run(1800, nullptr);
    check(r.still() && r.b.mode() == Mode::Manual, "phone lost in Auto: stops"); r.run(500); check(r.still(), "and does not restart when it returns"); }

  puts("-- Container");
  { Rig r; r.w.binLevelCm = 4; r.run(1500); check(!r.b.full(), "waits before believing it is full"); r.run(2000); check(r.b.full() && r.said("full"), "container full is detected");
    r.w.binLevelCm = 14; r.run(800); check(!r.b.full(), "emptying it clears the alert"); }
  { Rig r; r.run(1000); r.w.binLevelCm = 3; r.run(1300); r.w.binLevelCm = 14; r.run(3000); check(!r.b.full() && !r.said("full"), "an arm passing over the sensor gives no false alarm"); }
  { Rig r; r.wallRight(15); r.run(1000); r.w.binLevelCm = 4; r.run(3000); r.run(300, "d=F"); check(!r.still(), "a full container does not stop you driving to empty it"); }

  if (!HAS_ARM) {
    puts("-- Arm on its own remote");
    Rig r; r.run(1000); r.b.command("act=clean", r.now); check(r.b.mode() == Mode::Manual && r.still(), "Clean here is refused");
    r.run(1000, "a=U&b=U"); check(r.b.armDeg == ARM_TRAVEL && r.b.bucketDeg == BUCKET_HOLD, "bucket commands do nothing");
    r.run(300, "d=F"); check(!r.still(), "driving still works");
  } else {
  puts("-- Bucket");
  { Rig r; r.run(500); r.b.command("act=clean", r.now); bool moved = false, low = false, dumped = false, limits = true; uint32_t t0 = r.now, end = 0;
    r.run(20000, "", [&] { if (!r.still()) moved = true; if (r.b.armDeg == ARM_DOWN) low = true;
      if (r.b.armDeg == ARM_DUMP && r.b.bucketDeg == BUCKET_DUMP) dumped = true;
      if (r.b.armDeg < ARM_LIMIT_LOW || r.b.armDeg > ARM_LIMIT_HIGH) limits = false;
      if (!end && r.b.mode() == Mode::Manual) end = r.now; });
    check(low && dumped && end, "cycle reaches the drain, dumps, and finishes"); printf("      cycle takes %.1f s\n", (end - t0) / 1000.0);
    check(!moved && limits, "wheels stay still and arm stays inside its limits");
    check(r.b.armDeg == ARM_TRAVEL && r.b.bucketDeg == BUCKET_HOLD, "returns to the driving position"); }
  { Rig r; r.run(500); r.b.command("act=clean", r.now); r.run(1200); r.run(200, "d=F"); check(r.still(), "cannot drive with the arm down mid-cycle");
    r.b.command("act=stop", r.now); float a = r.b.armDeg; r.run(1000); check(r.b.armDeg == a && r.b.mode() == Mode::Manual, "STOP freezes the arm at once"); }
  { Rig r; r.run(500); r.b.command("act=clean", r.now); r.run(1000); r.run(1600, nullptr); float a = r.b.armDeg; r.run(1000, nullptr);
    check(r.b.armDeg == a && r.b.mode() == Mode::Manual, "phone lost mid-cycle: arm freezes"); }
  { Rig r; r.run(500); r.run(9000, "a=U"); check(r.b.armDeg == ARM_LIMIT_HIGH, "holding Arm up stops at the limit");
    r.run(9000, "a=D"); check(r.b.armDeg == ARM_LIMIT_LOW, "holding Arm down stops at the limit"); }
  { Rig r; r.w.binLevelCm = 4; r.run(3500); r.b.command("act=clean", r.now); check(r.b.full() && r.b.mode() == Mode::Manual, "cleaning is refused when full"); }
  }

  puts("-- Battery");
  const float LOW_V = CELL_LOW_V * BATTERY_CELLS;
  { Rig r; r.run(1000); r.w.volts = LOW_V - 0.8f; r.run(800); r.w.volts = LOW_V + 1.0f; r.run(3000); check(!r.b.batteryLow(), "short dip is ignored");
    r.w.volts = LOW_V - 0.3f; r.run(9000); check(r.b.batteryLow() && r.said("Battery"), "a really low battery warns"); }
  for (float v : {0.1f, 1.5f, 3.0f}) { Rig r; r.w.volts = v; r.run(6000); check(!r.b.batteryLow(), "unconnected battery wire gives no false alarm"); }

  puts("-- Status sent to the phone");
  { Rig r; r.wallRight(15); r.run(600); r.b.command("act=clean", r.now); size_t longest = 0; bool fits = true;
    r.run(20000, "", [&] { char j[512]; int n = r.b.statusJson(j, sizeof j); if (n >= (int)sizeof j) fits = false; if ((size_t)n > longest) longest = n; });
    check(fits, "always fits in the ESP32's buffer"); printf("      longest %u of 512 bytes\n", (unsigned)longest); }

  printf("\n%d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
