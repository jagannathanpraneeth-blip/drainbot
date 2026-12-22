// =====================================================================
//  SEMI-AUTONOMOUS DRAIN CLEANING ROBOT - ESP32
//
//  config.h  pins and settings  <- edit this one
//  brain.h   decisions (obstacle stop, wall following, bucket cycle)
//  page.h    the phone control page
//  this file talks to the hardware: motors, servos, sensors, Wi-Fi
//
//  No extra libraries needed. Arduino IDE board: "ESP32 Dev Module".
//  Phone: join Wi-Fi "DrainBot", then open http://192.168.4.1
//  Serial Monitor at 115200: type ? for the wiring test menu.
// =====================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_system.h>
#include "config.h"
#include "brain.h"
#include "page.h"

#if !defined(CONFIG_IDF_TARGET_ESP32)
#error "These pins are for a classic ESP32 (WROOM). Change config.h for S3/C3/CAM boards first."
#endif

RobotBrain brain;
SemaphoreHandle_t brainLock;      // the web server runs as a separate task
httpd_handle_t server = nullptr;
bool livePrint = false;

// ---------- PWM. The ESP32 core changed these calls in version 3.
constexpr int CH_ENA = 0, CH_ENB = 1, CH_ARM = 2, CH_BUCKET = 3;

void pwmSetup(int pin, int channel, int freq, int bits) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttachChannel(pin, freq, bits, channel);
#else
  ledcSetup(channel, freq, bits);
  ledcAttachPin(pin, channel);
#endif
}

void pwmWrite(int pin, int channel, uint32_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)channel;
  ledcWrite(pin, duty);
#else
  (void)pin;
  ledcWrite(channel, duty);
#endif
}

// ---------- Motors
void setSide(int power, bool invert, int inA, int inB, int enPin, int channel) {
  if (invert) power = -power;
  digitalWrite(inA, power > 0);
  digitalWrite(inB, power < 0);
  pwmWrite(enPin, channel, abs(power));
}

void setMotors(int left, int right) {
  setSide(left, INVERT_LEFT, PIN_IN1, PIN_IN2, PIN_ENA, CH_ENA);
  setSide(right, INVERT_RIGHT, PIN_IN3, PIN_IN4, PIN_ENB, CH_ENB);
}

// ---------- Servos: a 0.5-2.4 ms pulse, 50 times a second
void setServo(int pin, int channel, float angle) {
  float us = 500.0f + angle * (1900.0f / 180.0f);
  pwmWrite(pin, channel, (uint32_t)(us * 65536.0f / 20000.0f));
}

// ---------- Ultrasonic sensor. Returns cm, NO_ECHO or FAULT.
int readCm(int trig, int echo) {
  static uint32_t lowAt[40] = {};              // when each echo pin was last seen low
  if (digitalRead(echo)) return millis() - lowAt[echo] > 400 ? FAULT : NO_ECHO;   // stuck, or finishing the last ping
  lowAt[echo] = millis();
  digitalWrite(trig, HIGH);
  delayMicroseconds(10);
  digitalWrite(trig, LOW);

  uint32_t t0 = micros();
  while (!digitalRead(echo))
    if (micros() - t0 > 3000) return FAULT;    // it never even started
  uint32_t start = micros();
  while (digitalRead(echo))
    if (micros() - start > 8000) return NO_ECHO;   // beyond about 135 cm
  return (int)((micros() - start) / 58);
}

// One sensor per turn, 35 ms apart, so they don't hear each other's pings.
// The front one gets every second turn because it is the safety sensor.
void readNextSensor() {
  static uint32_t last = 0;
  static uint8_t turn = 0;
  if (millis() - last < 35) return;
  last = millis();

  RangeFilter* target = nullptr;
  int cm = NO_ECHO;
  if (turn % 2 == 0) {
    if (HAS_FRONT_SENSOR) { target = &brain.front; cm = readCm(PIN_TRIG_FRONT, PIN_ECHO_FRONT); }
  } else if (turn == 1) {
    if (HAS_WALL_SENSORS) { target = &brain.wallFront; cm = readCm(PIN_TRIG_WALL_FRONT, PIN_ECHO_WALL_FRONT); }
  } else if (turn == 3) {
    if (HAS_WALL_SENSORS) { target = &brain.wallRear; cm = readCm(PIN_TRIG_WALL_REAR, PIN_ECHO_WALL_REAR); }
  } else {
    if (HAS_BIN_SENSOR) { target = &brain.bin; cm = readCm(PIN_TRIG_BIN, PIN_ECHO_BIN); }
  }
  turn = (turn + 1) % 6;

  if (target) {
    xSemaphoreTake(brainLock, portMAX_DELAY);
    target->add(cm);
    xSemaphoreGive(brainLock);
  }
}

void readBattery() {
  static uint32_t last = 0;
  if (!HAS_BATTERY_SENSE || millis() - last < 200) return;
  last = millis();
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BATTERY);
  float volts = (mv / 8) / 1000.0f * (DIVIDER_TOP_K + DIVIDER_BOTTOM_K) / DIVIDER_BOTTOM_K * BATTERY_TRIM;
  xSemaphoreTake(brainLock, portMAX_DELAY);
  brain.setBattery(volts, millis());
  xSemaphoreGive(brainLock);
}

// ---------- Web server
esp_err_t sendPage(httpd_req_t* req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, CONTROL_PAGE, HTTPD_RESP_USE_STRLEN);
}

esp_err_t handleApi(httpd_req_t* req) {
  char query[64] = "";
  char json[512];
  httpd_req_get_url_query_str(req, query, sizeof query);   // stays "" if there is none

  xSemaphoreTake(brainLock, portMAX_DELAY);
  brain.command(query, millis());
  brain.statusJson(json, sizeof json);
  xSemaphoreGive(brainLock);

  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

bool startServer() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = 6144;
  cfg.lru_purge_enable = true;                 // drop the oldest connection if full
  if (httpd_start(&server, &cfg) != ESP_OK) return false;

  httpd_uri_t page = {};
  page.uri = "/";
  page.method = HTTP_GET;
  page.handler = sendPage;
  httpd_uri_t api = {};
  api.uri = "/api";
  api.method = HTTP_GET;
  api.handler = handleApi;
  return httpd_register_uri_handler(server, &page) == ESP_OK &&
         httpd_register_uri_handler(server, &api) == ESP_OK;
}

// ---------- Serial test menu: check one part at a time
void printHelp() {
  Serial.println(F("\n--- TEST MENU (lift the wheels off the ground) ---"));
  Serial.println(F("1  left motors forward, 1 second"));
  Serial.println(F("2  right motors forward, 1 second"));
  Serial.println(F("p  sensor readings on/off   (-1 = nothing near, -2 = check wiring)"));
  if (HAS_ARM) {
    Serial.println(F("a / z  arm    +5 / -5 degrees"));
    Serial.println(F("s / x  bucket +5 / -5 degrees"));
  }
  Serial.println(F("?  this menu"));
}

void testMotor(int left, int right) {
  setMotors(left, right);
  delay(1000);
  setMotors(0, 0);
}

void nudgeServo(int arm, int bucket) {
  if (!HAS_ARM) return;
  xSemaphoreTake(brainLock, portMAX_DELAY);
  brain.nudge(arm, bucket);
  int a = (int)brain.armDeg + arm, b = (int)brain.bucketDeg + bucket;
  xSemaphoreGive(brainLock);
  Serial.printf("moving to: arm %d, bucket %d\n",
                clampi(a, ARM_LIMIT_LOW, ARM_LIMIT_HIGH), clampi(b, BUCKET_LIMIT_LOW, BUCKET_LIMIT_HIGH));
}

void serialMenu() {
  while (Serial.available()) {
    switch (Serial.read()) {
      case '1': Serial.println("left motors");  testMotor(SPEED_DEFAULT, 0); break;
      case '2': Serial.println("right motors"); testMotor(0, SPEED_DEFAULT); break;
      case 'p': livePrint = !livePrint; break;
      case 'a': nudgeServo(5, 0);  break;
      case 'z': nudgeServo(-5, 0); break;
      case 's': nudgeServo(0, 5);  break;
      case 'x': nudgeServo(0, -5); break;
      case '?': printHelp(); break;
    }
  }
}

void printReadings() {
  static uint32_t last = 0;
  if (!livePrint || millis() - last < 500) return;
  last = millis();
  char json[512];
  xSemaphoreTake(brainLock, portMAX_DELAY);
  brain.statusJson(json, sizeof json);
  xSemaphoreGive(brainLock);
  Serial.println(json);
}

// ---------- Start-up
void setup() {
  // Motors off before anything else happens.
  for (int pin : {PIN_IN1, PIN_IN2, PIN_IN3, PIN_IN4, PIN_ENA, PIN_ENB}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  pwmSetup(PIN_ENA, CH_ENA, 1000, 8);
  pwmSetup(PIN_ENB, CH_ENB, 1000, 8);
  setMotors(0, 0);

  Serial.begin(115200);
  brainLock = xSemaphoreCreateMutex();
  pinMode(PIN_LED, OUTPUT);

  for (int pin : {PIN_TRIG_FRONT, PIN_TRIG_WALL_FRONT, PIN_TRIG_WALL_REAR, PIN_TRIG_BIN}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  for (int pin : {PIN_ECHO_FRONT, PIN_ECHO_WALL_FRONT, PIN_ECHO_WALL_REAR, PIN_ECHO_BIN}) pinMode(pin, INPUT);

  if (HAS_ARM) {
    pwmSetup(PIN_SERVO_ARM, CH_ARM, 50, 16);
    pwmSetup(PIN_SERVO_BUCKET, CH_BUCKET, 50, 16);
  }

  Serial.println("\nDrain Bot starting");
  if (esp_reset_reason() == ESP_RST_BROWNOUT) {
    Serial.println("!! Last restart was a BROWNOUT: the ESP32's supply dipped. Check its power.");
    brain.say(2, "Robot restarted: ESP32 power dipped.");
  }

  WiFi.mode(WIFI_AP);
  bool wifiOk = WiFi.softAP(AP_NAME, AP_PASSWORD, 6, 0, 2);
  bool webOk = wifiOk && startServer();
  if (webOk) Serial.printf("Join Wi-Fi \"%s\", then open http://%s\n", AP_NAME, WiFi.softAPIP().toString().c_str());
  else Serial.println("!! Wi-Fi or web page failed to start. Is AP_PASSWORD 8+ characters?");
  printHelp();
}

void loop() {
  readNextSensor();
  readBattery();
  serialMenu();

  xSemaphoreTake(brainLock, portMAX_DELAY);
  uint32_t now = millis();
  brain.tick(now);
  int left = brain.leftPower, right = brain.rightPower;
  float arm = brain.armDeg, bucket = brain.bucketDeg;
  bool linked = brain.linked(now);
  xSemaphoreGive(brainLock);

  setMotors(left, right);
  if (HAS_ARM) {
    setServo(PIN_SERVO_ARM, CH_ARM, arm);
    setServo(PIN_SERVO_BUCKET, CH_BUCKET, bucket);
  }
  digitalWrite(PIN_LED, linked);
  printReadings();
  delay(5);
}
