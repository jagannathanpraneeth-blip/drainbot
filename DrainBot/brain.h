// =====================================================================
//  The robot's decisions. No ESP32 code in here on purpose: this file
//  also compiles on a PC, which is how it gets tested without the robot.
//
//  In:  phone commands, sensor distances, battery voltage, the time
//  Out: left/right motor power, arm angle, bucket angle, status text
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"

constexpr int NO_ECHO = -1;     // sensor works, nothing in range
constexpr int FAULT   = -2;     // sensor never answered: wiring or power
constexpr int FAR_CM  = 999;

constexpr uint32_t HOLD_TIMEOUT_MS = 500;    // a held button must keep repeating
constexpr uint32_t LINK_TIMEOUT_MS = 1500;   // phone silent this long = stop all
constexpr uint32_t WALL_GRACE_MS   = 1200;   // keep turning this long to re-find the wall
constexpr uint32_t BIN_CONFIRM_MS  = 2000;   // ignore an arm or hand passing over the container
constexpr uint32_t BATTERY_LOW_MS  = 3000;   // ignore short dips when motors start
constexpr uint32_t STOP_HOLD_MS    = 1000;   // a late "start" from before a STOP must not restart it

// Time since `then`, never negative.
inline uint32_t since(uint32_t now, uint32_t then) {
  int32_t d = (int32_t)(now - then);
  return d < 0 ? 0 : (uint32_t)d;
}
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Middle value of the last three readings, so one bad echo is ignored.
struct RangeFilter {
  int last[3] = {FAR_CM, FAR_CM, FAR_CM};
  uint8_t next = 0, count = 0, faults = 0;

  void add(int cm) {
    if (cm == FAULT) { if (faults < 250) faults++; return; }
    faults = 0;
    last[next] = (cm == NO_ECHO) ? FAR_CM : cm;
    next = (next + 1) % 3;
    if (count < 3) count++;
  }
  bool faulty() const { return faults >= 5; }
  bool ready()  const { return count >= 3 && !faulty(); }
  int value() const {
    if (!ready()) return FAR_CM;
    int a = last[0], b = last[1], c = last[2];
    if (a > b) { int t = a; a = b; b = t; }
    if (b > c) b = c;
    return a > b ? a : b;
  }
  int report() const {            // what the phone shows
    if (faulty()) return FAULT;
    int v = value();
    return v >= FAR_CM ? NO_ECHO : v;
  }
};

struct WallSteer { int left, right; bool curve; };

// Motors only hum below SPEED_MIN, so avoid that zone.
inline int usablePower(int p) {
  if (p < SPEED_MIN / 2) return 0;
  return clampi(p, SPEED_MIN, SPEED_MAX);
}

// Compare the two side sensors and steer. Positive steer = towards the wall.
inline WallSteer followWall(int frontCm, int rearCm) {
  bool frontSees = frontCm < WALL_LOST_CM, rearSees = rearCm < WALL_LOST_CM;
  int base = AUTO_SPEED, steer = 0;
  bool curve = false;

  if (!frontSees) {                                   // wall has turned away
    curve = true; steer = 70;
  } else {
    int rear = rearSees ? rearCm : frontCm;
    int angle = frontCm - rear;                       // + = nose points away
    int offset = (frontCm + rear) / 2 - WALL_TARGET_CM;  // + = too far out
    if (angle >= CURVE_DIFF_CM)       { curve = true; steer = 70; }
    else if (angle <= -CURVE_DIFF_CM) { curve = true; steer = -70; }
    else steer = clampi(3 * offset + 6 * angle, -50, 50);
  }
  if (curve) base = CURVE_SPEED;

  int towards = usablePower(base + steer), away = usablePower(base - steer);
  // Turning towards a wall on the right means the LEFT wheels go faster.
  return WALL_ON_RIGHT ? WallSteer{towards, away, curve} : WallSteer{away, towards, curve};
}

struct CleanStep { int arm, bucket; uint16_t holdMs; const char* name; };
constexpr CleanStep CLEAN_STEPS[] = {
  {ARM_TRAVEL, BUCKET_DIG,  200, "Opening bucket"},
  {ARM_DOWN,   BUCKET_DIG,  300, "Lowering into drain"},
  {ARM_DOWN,   BUCKET_HOLD, 300, "Scooping"},
  {ARM_DUMP,   BUCKET_HOLD, 300, "Lifting"},
  {ARM_DUMP,   BUCKET_DUMP, 700, "Dumping"},
  {ARM_DUMP,   BUCKET_HOLD, 100, "Closing bucket"},
  {ARM_TRAVEL, BUCKET_HOLD, 0,   "Returning"},
};
constexpr int CLEAN_STEP_COUNT = sizeof(CLEAN_STEPS) / sizeof(CLEAN_STEPS[0]);

enum class Mode : uint8_t { Manual, Auto, Clean };

class RobotBrain {
 public:
  // ---- outputs, read these after tick()
  int leftPower = 0, rightPower = 0;               // -255..255
  float armDeg = ARM_TRAVEL, bucketDeg = BUCKET_HOLD;

  // ---- sensor inputs
  RangeFilter front, wallFront, wallRear, bin;
  void setBattery(float volts, uint32_t now) {
    if (volts < BATTERY_FITTED_V) { batteryV_ = 0; batteryLow_ = false; belowSince_ = now; return; }
    batteryV_ = (batteryV_ == 0) ? volts : batteryV_ * 0.9f + volts * 0.1f;
    float lowAt = CELL_LOW_V * BATTERY_CELLS;
    if (batteryV_ >= lowAt) belowSince_ = now;
    if (batteryV_ >= lowAt + 0.2f) batteryLow_ = false;
    else if (!batteryLow_ && since(now, belowSince_) >= BATTERY_LOW_MS) {
      batteryLow_ = true;
      say(2, "Battery low. Recharge soon.");
    }
  }

  Mode mode() const { return mode_; }
  bool blocked() const { return blocked_; }
  bool full() const { return full_; }
  bool batteryLow() const { return batteryLow_; }
  const char* message() const { return msg_; }
  bool linked(uint32_t now) const { return everLinked_ && since(now, lastContact_) <= LINK_TIMEOUT_MS; }

  // Used by the serial test menu to find servo angles.
  void nudge(int arm, int bucket) {
    armTarget_    = clampi((int)armDeg + arm, ARM_LIMIT_LOW, ARM_LIMIT_HIGH);
    bucketTarget_ = clampi((int)bucketDeg + bucket, BUCKET_LIMIT_LOW, BUCKET_LIMIT_HIGH);
  }

  // One request from the phone, e.g. "d=F&v=170" or "act=clean".
  void command(const char* query, uint32_t now) {
    everLinked_ = true;
    lastContact_ = now;
    char v[12];
    if (param(query, "v", v, sizeof v)) speed_ = clampi(atoi(v), SPEED_MIN, SPEED_MAX);

    // STOP wins over anything else in the same request.
    if (param(query, "act", v, sizeof v)) {
      if (!strcmp(v, "stop")) { halt(); stopped_ = true; stopAt_ = now; say(1, "Stopped."); return; }
      bool justStopped = stopped_ && since(now, stopAt_) < STOP_HOLD_MS;
      if (justStopped) say(1, "Just stopped. Press it again.");
      else if (!strcmp(v, "auto")) startAuto(now);
      else if (!strcmp(v, "clean")) startClean();
    }
    if (param(query, "d", v, sizeof v)) {
      drive_ = strchr("FBLR", v[0]) && v[0] ? v[0] : 'S';
      driveAt_ = now;
      if (drive_ != 'S' && mode_ == Mode::Auto) {
        mode_ = Mode::Manual;
        say(1, "Auto off. You have control.");
      }
      if (drive_ != 'S' && mode_ == Mode::Clean) say(1, "Cleaning. Press STOP to take over.");
    }
    if (param(query, "a", v, sizeof v)) { armHold_ = v[0] == 'U' ? 1 : (v[0] == 'D' ? -1 : 0); armAt_ = now; }
    if (param(query, "b", v, sizeof v)) { bucketHold_ = v[0] == 'U' ? 1 : (v[0] == 'D' ? -1 : 0); bucketAt_ = now; }
  }

  // Call this about 50 times a second.
  void tick(uint32_t now) {
    uint32_t dt = ticked_ ? since(now, lastTick_) : 0;
    if (dt > 100) dt = 100;
    ticked_ = true;
    lastTick_ = now;

    // The phone vanished: nothing may keep moving.
    bool link = linked(now);
    if (!link && wasLinked_) {
      bool wasBusy = mode_ != Mode::Manual || leftPower || rightPower;
      halt();
      say(2, wasBusy ? "Phone disconnected. Robot stopped." : "Phone disconnected.");
    }
    wasLinked_ = link;

    updateObstacle();
    updateBin(now);

    leftPower = rightPower = 0;
    if (mode_ == Mode::Clean) runClean(now);
    else if (mode_ == Mode::Auto) runAuto(now);
    else runManual(now, dt);

    moveServo(armDeg, armTarget_, dt);
    moveServo(bucketDeg, bucketTarget_, dt);
  }

  int statusJson(char* out, size_t size) const {
    const char* modeName = mode_ == Mode::Auto ? "auto" : (mode_ == Mode::Clean ? "clean" : "manual");
    int pct = -1;
    if (HAS_BIN_SENSOR && bin.ready() && bin.value() < FAR_CM)
      pct = clampi((BIN_EMPTY_CM - bin.value()) * 100 / (BIN_EMPTY_CM - BIN_FULL_CM), 0, 100);
    return snprintf(out, size,
      "{\"mode\":\"%s\",\"step\":\"%s\",\"f\":%d,\"wf\":%d,\"wr\":%d,\"bin\":%d,"
      "\"blk\":%d,\"full\":%d,\"bat\":%.1f,\"low\":%d,\"arm\":%d,\"bkt\":%d,"
      "\"has\":[%d,%d,%d,%d,%d],\"spd\":[%d,%d,%d],\"right\":%d,\"seq\":%u,\"lvl\":%d,\"msg\":\"%s\"}",
      modeName, mode_ == Mode::Clean ? CLEAN_STEPS[step_].name : (mode_ == Mode::Auto && curve_ ? "Bend" : ""),
      front.report(), wallFront.report(), wallRear.report(), bin.faulty() ? FAULT : pct,
      blocked_, full_, (double)batteryV_, batteryLow_, (int)armDeg, (int)bucketDeg,
      HAS_FRONT_SENSOR, HAS_WALL_SENSORS, HAS_BIN_SENSOR, HAS_BATTERY_SENSE, HAS_ARM,
      SPEED_MIN, SPEED_DEFAULT, SPEED_MAX, WALL_ON_RIGHT, (unsigned)seq_, level_, msg_);
  }

  void say(int level, const char* text) { level_ = level; msg_ = text; seq_++; }

 private:
  Mode mode_ = Mode::Manual;
  int speed_ = SPEED_DEFAULT;
  char drive_ = 'S';
  int armHold_ = 0, bucketHold_ = 0;
  uint32_t driveAt_ = 0, armAt_ = 0, bucketAt_ = 0, lastContact_ = 0, lastTick_ = 0;
  bool stopped_ = false;
  uint32_t stopAt_ = 0;
  bool everLinked_ = false, wasLinked_ = false, ticked_ = false;
  bool blocked_ = false, full_ = false, curve_ = false, warnedBlock_ = false;
  float armTarget_ = ARM_TRAVEL, bucketTarget_ = BUCKET_HOLD;
  int step_ = 0;
  bool holding_ = false;
  uint32_t holdFrom_ = 0;
  bool wallLost_ = false;
  uint32_t wallLostAt_ = 0;
  float batteryV_ = 0;
  bool batteryLow_ = false;
  uint32_t belowSince_ = 0, notFullAt_ = 0;
  uint32_t seq_ = 0;
  int level_ = 0;
  const char* msg_ = "";

  // Finds key=value in a query string.
  static bool param(const char* q, const char* key, char* out, size_t size) {
    size_t k = strlen(key);
    while (q && *q) {
      if (!strncmp(q, key, k) && q[k] == '=') {
        q += k + 1;
        size_t i = 0;
        while (*q && *q != '&' && i + 1 < size) out[i++] = *q++;
        out[i] = 0;
        return true;
      }
      q = strchr(q, '&');
      if (q) q++;
    }
    return false;
  }

  void halt() {
    mode_ = Mode::Manual;
    drive_ = 'S';
    armHold_ = bucketHold_ = 0;
    leftPower = rightPower = 0;
    armTarget_ = armDeg;            // freeze the servos where they are
    bucketTarget_ = bucketDeg;
    curve_ = false;
  }

  void startAuto(uint32_t) {
    if (mode_ == Mode::Clean) return say(1, "Finish cleaning or press STOP first.");
    if (!HAS_FRONT_SENSOR || !HAS_WALL_SENSORS) return say(2, "Auto needs the front and wall sensors.");
    if (front.faulty()) return say(2, "Front sensor not responding. Check its wires.");
    if (wallFront.faulty() || wallRear.faulty()) return say(2, "Wall sensor not responding. Check its wires.");
    if (!front.ready() || !wallFront.ready() || !wallRear.ready()) return say(1, "Sensors are starting. Try again.");
    if (blocked_) return say(2, "Obstacle ahead. Clear it first.");
    if (wallFront.value() >= WALL_LOST_CM || wallRear.value() >= WALL_LOST_CM)
      return say(2, "No wall beside the robot. Move closer.");
    halt();
    wallLost_ = false;
    armTarget_ = ARM_TRAVEL;        // never drive along with the bucket down
    bucketTarget_ = BUCKET_HOLD;
    mode_ = Mode::Auto;
    say(0, "Following the wall.");
  }

  void startClean() {
    if (mode_ == Mode::Clean) return;
    if (!HAS_ARM) return say(2, "No bucket arm fitted.");
    if (full_) return say(2, "Container full. Empty it first.");
    halt();
    mode_ = Mode::Clean;
    step_ = 0;
    holding_ = false;
    say(0, "Cleaning started.");
  }

  void updateObstacle() {
    if (!HAS_FRONT_SENSOR) { blocked_ = false; return; }
    int cm = front.value();
    if (cm <= OBSTACLE_STOP_CM) blocked_ = true;
    else if (cm >= OBSTACLE_CLEAR_CM) { blocked_ = false; warnedBlock_ = false; }
  }

  void updateBin(uint32_t now) {
    // Only trust it with the arm out of the way of the sensor.
    if (!HAS_BIN_SENSOR || mode_ == Mode::Clean || !bin.ready() || armDeg > ARM_TRAVEL + 5) { notFullAt_ = now; return; }
    int cm = bin.value();
    if (cm > BIN_FULL_CM) notFullAt_ = now;
    if (!full_ && since(now, notFullAt_) >= BIN_CONFIRM_MS) { full_ = true; say(2, "Container full. Empty it to continue."); }
    else if (full_ && cm >= BIN_FULL_CM + 2) { full_ = false; say(0, "Container has space again."); }
  }

  void runManual(uint32_t now, uint32_t dt) {
    if (since(now, driveAt_) > HOLD_TIMEOUT_MS) drive_ = 'S';
    if (since(now, armAt_) > HOLD_TIMEOUT_MS) armHold_ = 0;
    if (since(now, bucketAt_) > HOLD_TIMEOUT_MS) bucketHold_ = 0;

    switch (drive_) {
      case 'F':
        if (!blocked_) leftPower = rightPower = speed_;
        else if (!warnedBlock_) { warnedBlock_ = true; say(2, "Obstacle ahead. Forward is locked."); }
        break;
      case 'B': leftPower = rightPower = -speed_; break;
      case 'L': leftPower = -speed_; rightPower = speed_; break;
      case 'R': leftPower = speed_;  rightPower = -speed_; break;
    }
    if (HAS_ARM) {
      float lead = SERVO_DEG_PER_SEC * dt / 1000.0f;
      if (armHold_) armTarget_ = clampf(armDeg + armHold_ * lead, ARM_LIMIT_LOW, ARM_LIMIT_HIGH);
      if (bucketHold_) bucketTarget_ = clampf(bucketDeg + bucketHold_ * lead, BUCKET_LIMIT_LOW, BUCKET_LIMIT_HIGH);
    }
  }

  void runAuto(uint32_t now) {
    if (front.faulty()) { halt(); say(2, "Front sensor stopped responding. Auto off."); return; }
    if (wallFront.faulty() || wallRear.faulty()) { halt(); say(2, "Wall sensor stopped responding. Auto off."); return; }
    if (blocked_) { halt(); warnedBlock_ = true; say(2, "Obstacle detected. Robot stopped."); return; }

    if (HAS_ARM && (armDeg != armTarget_ || bucketDeg != bucketTarget_)) return;   // wait for the arm

    int f = wallFront.value(), r = wallRear.value();
    if (f >= WALL_LOST_CM && r >= WALL_LOST_CM) {
      if (!wallLost_) { wallLost_ = true; wallLostAt_ = now; }
      if (since(now, wallLostAt_) > WALL_GRACE_MS) { halt(); say(2, "Wall lost. Robot stopped."); return; }
    } else wallLost_ = false;

    WallSteer s = followWall(f, r);
    leftPower = s.left;
    rightPower = s.right;
    curve_ = s.curve;
  }

  void runClean(uint32_t now) {
    const CleanStep& s = CLEAN_STEPS[step_];
    armTarget_ = s.arm;
    bucketTarget_ = s.bucket;
    if (armDeg != armTarget_ || bucketDeg != bucketTarget_) { holding_ = false; return; }
    if (!holding_) { holding_ = true; holdFrom_ = now; }
    if (since(now, holdFrom_) < s.holdMs) return;
    holding_ = false;
    if (++step_ >= CLEAN_STEP_COUNT) {
      step_ = 0;
      mode_ = Mode::Manual;
      say(0, "Cleaning cycle finished.");
    }
  }

  static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
  static void moveServo(float& pos, float target, uint32_t dt) {
    float step = SERVO_DEG_PER_SEC * dt / 1000.0f;
    if (pos < target) pos = (pos + step >= target) ? target : pos + step;
    else if (pos > target) pos = (pos - step <= target) ? target : pos - step;
  }
};
