// =====================================================================
//  The robot's decisions, in JavaScript. A line by line copy of
//  DrainBot/brain.h so the simulation behaves like the real code.
//
//  If you change brain.h, change this file too, then run
//      python tests/parity_test.py
//  It feeds the same inputs to both and shows the first difference.
//
//  Settings come from config.h (build.py reads them). None are typed here.
// =====================================================================
function makeDrainBrain(C) {
  "use strict";
  const f32 = Math.fround;                 // C++ `float` keeps about 7 digits, so round like it does

  const NO_ECHO = -1, FAULT = -2, FAR_CM = 999;
  const HOLD_TIMEOUT_MS = 500, LINK_TIMEOUT_MS = 1500, WALL_GRACE_MS = 1200;
  const BIN_CONFIRM_MS = 2000, BATTERY_LOW_MS = 3000;
  const STOP_HOLD_MS = 1000;               // a late "start" from before a STOP must not restart it

  // Time since `then`, never negative. `| 0` makes a signed 32-bit number, so it survives the 49-day wrap.
  const since = (now, then) => { const d = (now - then) | 0; return d < 0 ? 0 : d; };
  const clamp = (v, lo, hi) => v < lo ? lo : (v > hi ? hi : v);
  const int = v => Math.trunc(v) + 0;      // C++ (int) cuts the decimals off; + 0 turns -0 into 0

  // C atoi(): optional spaces, optional sign, digits, stop at anything else.
  function atoi(s) {
    const m = /^[ \t\n\v\f\r]*([+-]?\d+)/.exec(s);
    return m ? clamp(Number(m[1]), -2147483648, 2147483647) : 0;
  }
  // printf("%.1f"): an exact half goes to the even digit. toFixed() rounds it up.
  function oneDecimal(v) {
    const tenths = v * 10;                 // exact for a float
    let n = Math.floor(tenths);
    const rest = tenths - n;
    if (rest > 0.5 || (rest === 0.5 && n % 2 !== 0)) n++;
    return int(n / 10) + "." + (n % 10);
  }

  class RangeFilter {
    constructor() { this.last = [FAR_CM, FAR_CM, FAR_CM]; this.next = 0; this.count = 0; this.faults = 0; }
    add(cm) {
      if (cm === FAULT) { if (this.faults < 250) this.faults++; return; }
      this.faults = 0;
      this.last[this.next] = cm === NO_ECHO ? FAR_CM : cm;
      this.next = (this.next + 1) % 3;
      if (this.count < 3) this.count++;
    }
    faulty() { return this.faults >= 5; }
    ready() { return this.count >= 3 && !this.faulty(); }
    value() {
      if (!this.ready()) return FAR_CM;
      let [a, b, c] = this.last;
      if (a > b) { const t = a; a = b; b = t; }
      if (b > c) b = c;
      return a > b ? a : b;
    }
    report() {
      if (this.faulty()) return FAULT;
      const v = this.value();
      return v >= FAR_CM ? NO_ECHO : v;
    }
  }

  function usablePower(p) {
    if (p < int(C.SPEED_MIN / 2)) return 0;
    return clamp(p, C.SPEED_MIN, C.SPEED_MAX);
  }

  // Compare the two side sensors and steer. Positive steer = towards the wall.
  function followWall(frontCm, rearCm) {
    const frontSees = frontCm < C.WALL_LOST_CM, rearSees = rearCm < C.WALL_LOST_CM;
    let base = C.AUTO_SPEED, steer = 0, curve = false;
    if (!frontSees) {
      curve = true; steer = 70;
    } else {
      const rear = rearSees ? rearCm : frontCm;
      const angle = frontCm - rear;
      const offset = int((frontCm + rear) / 2) - C.WALL_TARGET_CM;
      if (angle >= C.CURVE_DIFF_CM) { curve = true; steer = 70; }
      else if (angle <= -C.CURVE_DIFF_CM) { curve = true; steer = -70; }
      else steer = clamp(3 * offset + 6 * angle, -50, 50);
    }
    if (curve) base = C.CURVE_SPEED;
    const towards = usablePower(base + steer), away = usablePower(base - steer);
    return C.WALL_ON_RIGHT ? { left: towards, right: away, curve } : { left: away, right: towards, curve };
  }

  const CLEAN_STEPS = [
    { arm: C.ARM_TRAVEL, bucket: C.BUCKET_DIG,  holdMs: 200, name: "Opening bucket" },
    { arm: C.ARM_DOWN,   bucket: C.BUCKET_DIG,  holdMs: 300, name: "Lowering into drain" },
    { arm: C.ARM_DOWN,   bucket: C.BUCKET_HOLD, holdMs: 300, name: "Scooping" },
    { arm: C.ARM_DUMP,   bucket: C.BUCKET_HOLD, holdMs: 300, name: "Lifting" },
    { arm: C.ARM_DUMP,   bucket: C.BUCKET_DUMP, holdMs: 700, name: "Dumping" },
    { arm: C.ARM_DUMP,   bucket: C.BUCKET_HOLD, holdMs: 100, name: "Closing bucket" },
    { arm: C.ARM_TRAVEL, bucket: C.BUCKET_HOLD, holdMs: 0,   name: "Returning" },
  ];

  // Finds key=value in a query string. The C++ buffer holds 11 characters plus the end mark.
  function param(q, key) {
    for (;;) {
      if (q.startsWith(key + "=")) return q.slice(key.length + 1).split("&", 1)[0].slice(0, 11);
      const i = q.indexOf("&");
      if (i < 0) return null;
      q = q.slice(i + 1);
    }
  }

  // SERVO_DEG_PER_SEC * dt / 1000.0f, with the same rounding at each step.
  const servoStep = dt => f32(f32((C.SERVO_DEG_PER_SEC * dt) >>> 0) / 1000);
  function moveServo(pos, target, dt) {
    const step = servoStep(dt);
    if (pos < target) return f32(pos + step) >= target ? target : f32(pos + step);
    if (pos > target) return f32(pos - step) <= target ? target : f32(pos - step);
    return pos;
  }

  const F_09 = f32(0.9), F_01 = f32(0.1), F_02 = f32(0.2);

  class RobotBrain {
    constructor() {
      // outputs, read these after tick()
      this.leftPower = 0; this.rightPower = 0;
      this.armDeg = C.ARM_TRAVEL; this.bucketDeg = C.BUCKET_HOLD;
      // sensor inputs
      this.front = new RangeFilter(); this.wallFront = new RangeFilter();
      this.wallRear = new RangeFilter(); this.bin = new RangeFilter();
      // private in C++
      this.mode_ = "manual"; this.speed_ = C.SPEED_DEFAULT; this.drive_ = "S";
      this.armHold_ = 0; this.bucketHold_ = 0;
      this.driveAt_ = 0; this.armAt_ = 0; this.bucketAt_ = 0; this.lastContact_ = 0; this.lastTick_ = 0;
      this.stopped_ = false; this.stopAt_ = 0;
      this.everLinked_ = false; this.wasLinked_ = false; this.ticked_ = false;
      this.blocked_ = false; this.full_ = false; this.curve_ = false; this.warnedBlock_ = false;
      this.armTarget_ = C.ARM_TRAVEL; this.bucketTarget_ = C.BUCKET_HOLD;
      this.step_ = 0; this.holding_ = false; this.holdFrom_ = 0;
      this.wallLost_ = false; this.wallLostAt_ = 0;
      this.batteryV_ = 0; this.batteryLow_ = false; this.belowSince_ = 0; this.notFullAt_ = 0;
      this.seq_ = 0; this.level_ = 0; this.msg_ = "";
    }

    setBattery(volts, now) {
      // Less than this means nothing is wired to the pin.
      if (volts < f32(C.BATTERY_FITTED_V)) { this.batteryV_ = 0; this.batteryLow_ = false; this.belowSince_ = now; return; }
      this.batteryV_ = this.batteryV_ === 0 ? volts : f32(f32(this.batteryV_ * F_09) + f32(volts * F_01));
      const lowAt = f32(f32(C.CELL_LOW_V) * C.BATTERY_CELLS);
      if (this.batteryV_ >= lowAt) this.belowSince_ = now;
      if (this.batteryV_ >= f32(lowAt + F_02)) this.batteryLow_ = false;
      else if (!this.batteryLow_ && since(now, this.belowSince_) >= BATTERY_LOW_MS) {
        this.batteryLow_ = true;
        this.say(2, "Battery low. Recharge soon.");
      }
    }

    mode() { return this.mode_; }
    blocked() { return this.blocked_; }
    full() { return this.full_; }
    batteryLow() { return this.batteryLow_; }
    message() { return this.msg_; }
    linked(now) { return this.everLinked_ && since(now, this.lastContact_) <= LINK_TIMEOUT_MS; }

    nudge(arm, bucket) {
      this.armTarget_ = clamp(int(this.armDeg) + arm, C.ARM_LIMIT_LOW, C.ARM_LIMIT_HIGH);
      this.bucketTarget_ = clamp(int(this.bucketDeg) + bucket, C.BUCKET_LIMIT_LOW, C.BUCKET_LIMIT_HIGH);
    }

    // One request from the phone, e.g. "d=F&v=170" or "act=clean".
    command(query, now) {
      this.everLinked_ = true;
      this.lastContact_ = now;
      let v;
      if ((v = param(query, "v")) !== null) this.speed_ = clamp(atoi(v), C.SPEED_MIN, C.SPEED_MAX);

      // STOP wins over anything else in the same request.
      if ((v = param(query, "act")) !== null) {
        if (v === "stop") { this.halt(); this.stopped_ = true; this.stopAt_ = now; this.say(1, "Stopped."); return; }
        const justStopped = this.stopped_ && since(now, this.stopAt_) < STOP_HOLD_MS;
        if (justStopped) this.say(1, "Just stopped. Press it again.");
        else if (v === "auto") this.startAuto();
        else if (v === "clean") this.startClean();
      }
      if ((v = param(query, "d")) !== null) {
        this.drive_ = v !== "" && "FBLR".includes(v[0]) ? v[0] : "S";
        this.driveAt_ = now;
        if (this.drive_ !== "S" && this.mode_ === "auto") {
          this.mode_ = "manual";
          this.say(1, "Auto off. You have control.");
        }
        if (this.drive_ !== "S" && this.mode_ === "clean") this.say(1, "Cleaning. Press STOP to take over.");
      }
      if ((v = param(query, "a")) !== null) { this.armHold_ = v[0] === "U" ? 1 : (v[0] === "D" ? -1 : 0); this.armAt_ = now; }
      if ((v = param(query, "b")) !== null) { this.bucketHold_ = v[0] === "U" ? 1 : (v[0] === "D" ? -1 : 0); this.bucketAt_ = now; }
    }

    // Call this about 50 times a second.
    tick(now) {
      let dt = this.ticked_ ? since(now, this.lastTick_) : 0;
      if (dt > 100) dt = 100;
      this.ticked_ = true;
      this.lastTick_ = now;

      // The phone vanished: nothing may keep moving.
      const link = this.linked(now);
      if (!link && this.wasLinked_) {
        const wasBusy = this.mode_ !== "manual" || this.leftPower !== 0 || this.rightPower !== 0;
        this.halt();
        this.say(2, wasBusy ? "Phone disconnected. Robot stopped." : "Phone disconnected.");
      }
      this.wasLinked_ = link;

      this.updateObstacle();
      this.updateBin(now);

      this.leftPower = this.rightPower = 0;
      if (this.mode_ === "clean") this.runClean(now);
      else if (this.mode_ === "auto") this.runAuto(now);
      else this.runManual(now, dt);

      this.armDeg = moveServo(this.armDeg, this.armTarget_, dt);
      this.bucketDeg = moveServo(this.bucketDeg, this.bucketTarget_, dt);
    }

    statusJson() {
      let pct = -1;
      if (C.HAS_BIN_SENSOR && this.bin.ready() && this.bin.value() < FAR_CM)
        pct = clamp(int((C.BIN_EMPTY_CM - this.bin.value()) * 100 / (C.BIN_EMPTY_CM - C.BIN_FULL_CM)), 0, 100);
      const step = this.mode_ === "clean" ? CLEAN_STEPS[this.step_].name : (this.mode_ === "auto" && this.curve_ ? "Bend" : "");
      return `{"mode":"${this.mode_}","step":"${step}","f":${this.front.report()},"wf":${this.wallFront.report()},` +
        `"wr":${this.wallRear.report()},"bin":${this.bin.faulty() ? FAULT : pct},` +
        `"blk":${+this.blocked_},"full":${+this.full_},"bat":${oneDecimal(this.batteryV_)},"low":${+this.batteryLow_},` +
        `"arm":${int(this.armDeg)},"bkt":${int(this.bucketDeg)},` +
        `"has":[${+C.HAS_FRONT_SENSOR},${+C.HAS_WALL_SENSORS},${+C.HAS_BIN_SENSOR},${+C.HAS_BATTERY_SENSE},${+C.HAS_ARM}],` +
        `"spd":[${C.SPEED_MIN},${C.SPEED_DEFAULT},${C.SPEED_MAX}],"right":${+C.WALL_ON_RIGHT},"seq":${this.seq_},"lvl":${this.level_},"msg":"${this.msg_}"}`;
    }

    say(level, text) { this.level_ = level; this.msg_ = text; this.seq_ = (this.seq_ + 1) >>> 0; }

    halt() {
      this.mode_ = "manual";
      this.drive_ = "S";
      this.armHold_ = this.bucketHold_ = 0;
      this.leftPower = this.rightPower = 0;
      this.armTarget_ = this.armDeg;         // freeze the servos where they are
      this.bucketTarget_ = this.bucketDeg;
      this.curve_ = false;
    }

    startAuto() {
      if (this.mode_ === "clean") return this.say(1, "Finish cleaning or press STOP first.");
      if (!C.HAS_FRONT_SENSOR || !C.HAS_WALL_SENSORS) return this.say(2, "Auto needs the front and wall sensors.");
      if (this.front.faulty()) return this.say(2, "Front sensor not responding. Check its wires.");
      if (this.wallFront.faulty() || this.wallRear.faulty()) return this.say(2, "Wall sensor not responding. Check its wires.");
      if (!this.front.ready() || !this.wallFront.ready() || !this.wallRear.ready()) return this.say(1, "Sensors are starting. Try again.");
      if (this.blocked_) return this.say(2, "Obstacle ahead. Clear it first.");
      if (this.wallFront.value() >= C.WALL_LOST_CM || this.wallRear.value() >= C.WALL_LOST_CM)
        return this.say(2, "No wall beside the robot. Move closer.");
      this.halt();
      this.wallLost_ = false;
      this.armTarget_ = C.ARM_TRAVEL;        // never drive along with the bucket down
      this.bucketTarget_ = C.BUCKET_HOLD;
      this.mode_ = "auto";
      this.say(0, "Following the wall.");
    }

    startClean() {
      if (this.mode_ === "clean") return;
      if (!C.HAS_ARM) return this.say(2, "No bucket arm fitted.");
      if (this.full_) return this.say(2, "Container full. Empty it first.");
      this.halt();
      this.mode_ = "clean";
      this.step_ = 0;
      this.holding_ = false;
      this.say(0, "Cleaning started.");
    }

    updateObstacle() {
      if (!C.HAS_FRONT_SENSOR) { this.blocked_ = false; return; }
      const cm = this.front.value();
      if (cm <= C.OBSTACLE_STOP_CM) this.blocked_ = true;
      else if (cm >= C.OBSTACLE_CLEAR_CM) { this.blocked_ = false; this.warnedBlock_ = false; }
    }

    updateBin(now) {
      if (!C.HAS_BIN_SENSOR || this.mode_ === "clean" || !this.bin.ready() || this.armDeg > C.ARM_TRAVEL + 5) { this.notFullAt_ = now; return; }
      const cm = this.bin.value();
      if (cm > C.BIN_FULL_CM) this.notFullAt_ = now;
      if (!this.full_ && since(now, this.notFullAt_) >= BIN_CONFIRM_MS) { this.full_ = true; this.say(2, "Container full. Empty it to continue."); }
      else if (this.full_ && cm >= C.BIN_FULL_CM + 2) { this.full_ = false; this.say(0, "Container has space again."); }
    }

    runManual(now, dt) {
      if (since(now, this.driveAt_) > HOLD_TIMEOUT_MS) this.drive_ = "S";
      if (since(now, this.armAt_) > HOLD_TIMEOUT_MS) this.armHold_ = 0;
      if (since(now, this.bucketAt_) > HOLD_TIMEOUT_MS) this.bucketHold_ = 0;

      switch (this.drive_) {
        case "F":
          if (!this.blocked_) this.leftPower = this.rightPower = this.speed_;
          else if (!this.warnedBlock_) { this.warnedBlock_ = true; this.say(2, "Obstacle ahead. Forward is locked."); }
          break;
        case "B": this.leftPower = this.rightPower = -this.speed_; break;
        case "L": this.leftPower = -this.speed_; this.rightPower = this.speed_; break;
        case "R": this.leftPower = this.speed_; this.rightPower = -this.speed_; break;
      }
      if (C.HAS_ARM) {
        const lead = servoStep(dt);
        if (this.armHold_) this.armTarget_ = clamp(f32(this.armDeg + this.armHold_ * lead), C.ARM_LIMIT_LOW, C.ARM_LIMIT_HIGH);
        if (this.bucketHold_) this.bucketTarget_ = clamp(f32(this.bucketDeg + this.bucketHold_ * lead), C.BUCKET_LIMIT_LOW, C.BUCKET_LIMIT_HIGH);
      }
    }

    runAuto(now) {
      if (this.front.faulty()) { this.halt(); this.say(2, "Front sensor stopped responding. Auto off."); return; }
      if (this.wallFront.faulty() || this.wallRear.faulty()) { this.halt(); this.say(2, "Wall sensor stopped responding. Auto off."); return; }
      if (this.blocked_) { this.halt(); this.warnedBlock_ = true; this.say(2, "Obstacle detected. Robot stopped."); return; }

      if (C.HAS_ARM && (this.armDeg !== this.armTarget_ || this.bucketDeg !== this.bucketTarget_)) return;   // wait for the arm

      const f = this.wallFront.value(), r = this.wallRear.value();
      if (f >= C.WALL_LOST_CM && r >= C.WALL_LOST_CM) {
        if (!this.wallLost_) { this.wallLost_ = true; this.wallLostAt_ = now; }
        if (since(now, this.wallLostAt_) > WALL_GRACE_MS) { this.halt(); this.say(2, "Wall lost. Robot stopped."); return; }
      } else this.wallLost_ = false;

      const s = followWall(f, r);
      this.leftPower = s.left;
      this.rightPower = s.right;
      this.curve_ = s.curve;
    }

    runClean(now) {
      const s = CLEAN_STEPS[this.step_];
      this.armTarget_ = s.arm;
      this.bucketTarget_ = s.bucket;
      if (this.armDeg !== this.armTarget_ || this.bucketDeg !== this.bucketTarget_) { this.holding_ = false; return; }
      if (!this.holding_) { this.holding_ = true; this.holdFrom_ = now; }
      if (since(now, this.holdFrom_) < s.holdMs) return;
      this.holding_ = false;
      if (++this.step_ >= CLEAN_STEPS.length) {
        this.step_ = 0;
        this.mode_ = "manual";
        this.say(0, "Cleaning cycle finished.");
      }
    }
  }

  return { NO_ECHO, FAULT, FAR_CM, LINK_TIMEOUT_MS, RangeFilter, RobotBrain, followWall, since, clamp };
}
if (typeof module !== "undefined") module.exports = makeDrainBrain;
