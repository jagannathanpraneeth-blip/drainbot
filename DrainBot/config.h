// =====================================================================
//  DRAIN BOT - settings. This is the only file you should need to edit.
//  Pins below are for a classic ESP32 DevKit (ESP32-WROOM, 30 or 38 pin).
//  They are NOT valid for ESP32-S3, C3 or ESP32-CAM boards.
// =====================================================================
#pragma once

// ---------- 1. WHICH PARTS ARE FITTED? (true = fitted, false = missing)
// Missing a part tomorrow? Set it to false. Everything else keeps working.
constexpr bool HAS_FRONT_SENSOR  = true;   // obstacle stop (Auto needs this)
constexpr bool HAS_WALL_SENSORS  = false;  // later: two side sensors, needed for Follow wall
constexpr bool HAS_BIN_SENSOR    = false;  // later: "container full"
constexpr bool HAS_BATTERY_SENSE = true;   // needs the resistor divider
constexpr bool LEAD_ACID_12V     = true;   // true = 12 V lead-acid, false = 2 x 18650 (7.4 V)
constexpr bool HAS_ARM           = false;  // servo bucket. false = the arm has its own remote

// ---------- 2. WI-FI the robot creates (the phone joins this)
#define AP_NAME     "DrainBot"
// The password lives in secrets.h, which Git ignores. No secrets.h? Then the
// one in secrets_example.h is used, and everyone can read that one on GitHub.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets_example.h"
#endif

// ---------- 3. PINS
constexpr int PIN_ENA = 25, PIN_IN1 = 26, PIN_IN2 = 27;   // LEFT L298N:  25 = ENA+ENB, 26 = IN1+IN3, 27 = IN2+IN4
constexpr int PIN_ENB = 33, PIN_IN3 = 14, PIN_IN4 = 13;   // RIGHT L298N: 33 = ENA+ENB, 14 = IN1+IN3, 13 = IN2+IN4
constexpr int PIN_SERVO_ARM = 18, PIN_SERVO_BUCKET = 19;

// Every ECHO wire goes through a 1k / 2k divider (HC-SR04 sends 5 V,
// an ESP32 pin is only safe up to 3.3 V). TRIG wires go straight in.
constexpr int PIN_TRIG_FRONT      = 21, PIN_ECHO_FRONT      = 35;
constexpr int PIN_TRIG_WALL_FRONT = 22, PIN_ECHO_WALL_FRONT = 34;
constexpr int PIN_TRIG_WALL_REAR  = 23, PIN_ECHO_WALL_REAR  = 39;  // "VN"
constexpr int PIN_TRIG_BIN        = 4,  PIN_ECHO_BIN        = 36;  // "VP"
constexpr int PIN_BATTERY = 32;
constexpr int PIN_LED     = 2;             // on-board LED: on = phone connected

// ---------- 4. MOTORS (power is 0-255)
// The same power pushes about twice as hard on 12 V, so each battery has its own numbers.
constexpr bool INVERT_LEFT  = false;       // true if the left side runs backwards
constexpr bool INVERT_RIGHT = false;       // true if the right side runs backwards
constexpr int  SPEED_DEFAULT = LEAD_ACID_12V ? 120 : 170;
constexpr int  SPEED_MIN     = 90;         // below this the motors only hum
constexpr int  SPEED_MAX     = LEAD_ACID_12V ? 170 : 255;   // about 7 V at the motors

// ---------- 5. BUCKET ANGLES (degrees) - only used when HAS_ARM is true
// PLACEHOLDERS, SET THESE FIRST.
// Find the real numbers with the serial test menu BEFORE screwing on the
// linkages. A wrong angle makes the servo push against the frame and stall.
constexpr int ARM_DOWN   = 20;             // bucket in the drain
constexpr int ARM_TRAVEL = 80;             // driving position
constexpr int ARM_DUMP   = 140;            // over the container
constexpr int BUCKET_DIG  = 40;            // open, ready to scoop
constexpr int BUCKET_HOLD = 100;           // curled, holding waste
constexpr int BUCKET_DUMP = 160;           // tipped out
constexpr int ARM_LIMIT_LOW = 10,    ARM_LIMIT_HIGH = 150;   // never go past these
constexpr int BUCKET_LIMIT_LOW = 30, BUCKET_LIMIT_HIGH = 170;
constexpr int SERVO_DEG_PER_SEC = 60;      // lower = smoother, less current

// ---------- 6. OBSTACLES (cm)
constexpr int OBSTACLE_STOP_CM  = 20;
constexpr int OBSTACLE_CLEAR_CM = 25;

// ---------- 7. WALL FOLLOWING (cm)
constexpr bool WALL_ON_RIGHT = true;       // which side the wall/bucket sensors face
constexpr int  WALL_TARGET_CM = 15;
constexpr int  WALL_LOST_CM   = 60;        // further than this = no wall
constexpr int  CURVE_DIFF_CM  = 12;        // front/rear difference that means "bend"
constexpr int  AUTO_SPEED     = LEAD_ACID_12V ? 95 : 140;
constexpr int  CURVE_SPEED    = LEAD_ACID_12V ? 90 : 115;

// ---------- 8. CONTAINER (cm from the sensor down to the waste)
constexpr int BIN_EMPTY_CM = 15;           // reading when empty
constexpr int BIN_FULL_CM  = 5;            // reading that counts as full

// ---------- 9. BATTERY
constexpr int   BATTERY_CELLS = LEAD_ACID_12V ? 6 : 2;
constexpr float CELL_LOW_V    = LEAD_ACID_12V ? 1.95f : 3.4f;   // warns at 11.7 V or 6.8 V
constexpr float BATTERY_FITTED_V = LEAD_ACID_12V ? 8.0f : 4.0f;  // less than this = not wired
constexpr float DIVIDER_TOP_K = 40.0f;     // four 10k resistors in series
constexpr float DIVIDER_BOTTOM_K = 10.0f;  // one 10k resistor
constexpr float BATTERY_TRIM  = 1.00f;     // multimeter volts / volts on the phone
