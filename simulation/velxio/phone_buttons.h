// VELXIO ONLY. Push buttons and typed letters that stand in for the phone page.
//
// The simulator's free plan cannot open the robot's own Wi-Fi page, so this file
// plays the phone's part. It sends brain.h the same requests as page.h, at the same
// pace: "d=F" every 120 ms while a button is held, "d=S" when it is let go, and an
// empty keep-alive every 220 ms. So letting go, STOP and losing the phone all stop
// the robot for the same reason as on the real one.
#pragma once
static_assert(!HAS_ARM, "Pins 18 and 19 are used by the buttons here, so HAS_ARM must stay false.");

struct HoldButton { int pin; char key; };
constexpr HoldButton HOLD_BUTTONS[] = {{19, 'F'}, {18, 'B'}, {5, 'L'}, {17, 'R'}};
constexpr int PIN_BTN_STOP = 16, PIN_BTN_FOLLOW = 15;

volatile char typedDrive = 0, typedAction = 0;
volatile bool phoneOff = false;

bool typedKey(char key) {
  switch (key) {
    case 'f': case 'b': case 'l': case 'r': typedDrive = key - 32; break;
    case 's': case 'w': typedDrive = 0; typedAction = key; break;
    case 'x': typedDrive = 0; phoneOff = true; Serial.println("(phone switched off)"); return true;
    default: return false;
  }
  phoneOff = false;
  return true;
}

// One request, like one fetch('/api?...') from the phone. Prints what the phone would show.
void phoneRequest(const char* query) {
  static int lastSeq = 0;
  static uint32_t lastLine = 0;
  static char shown[120] = "";
  char json[512], line[120], message[64] = "";

  xSemaphoreTake(brainLock, portMAX_DELAY);
  uint32_t now = millis();
  brain.command(query, now);
  brain.statusJson(json, sizeof json);
  const char* s = strstr(json, "\"seq\":");
  int seq = s ? atoi(s + 6) : 0;
  if (seq != lastSeq) snprintf(message, sizeof message, "%s", brain.message());
  int n = snprintf(line, sizeof line, "front %d cm", brain.front.report());
  if (HAS_WALL_SENSORS) n += snprintf(line + n, sizeof line - n, "  wall %d / %d cm", brain.wallFront.report(), brain.wallRear.report());
  if (HAS_BIN_SENSOR) n += snprintf(line + n, sizeof line - n, "  container %d cm", brain.bin.report());
  snprintf(line + n, sizeof line - n, "  motors L %d R %d  battery %.1f V", brain.leftPower, brain.rightPower,
           atof(strstr(json, "\"bat\":") + 6));
  xSemaphoreGive(brainLock);

  if (message[0]) Serial.printf("%6.1f s  >> %s\n", now / 1000.0f, message);
  lastSeq = seq;
  if (now - lastLine >= 500 && strcmp(line, shown)) {
    Serial.printf("%6.1f s  %s\n", now / 1000.0f, line);
    strcpy(shown, line);
    lastLine = now;
  }
}

// Runs beside loop(), like the web server does on the real robot.
void phoneTask(void*) {
  char held = 0;
  bool stopWas = false, followWas = false, waitForRelease = false;
  uint32_t lastSend = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(10));
    char pressed = 0;
    for (auto& b : HOLD_BUTTONS) if (!digitalRead(b.pin)) pressed = b.key;
    bool stop = !digitalRead(PIN_BTN_STOP), follow = !digitalRead(PIN_BTN_FOLLOW);
    char action = typedAction;
    typedAction = 0;
    if (stop && !stopWas) action = 's';
    else if (follow && !followWas) action = 'w';
    if (pressed || stop || follow) { typedDrive = 0; phoneOff = false; }   // a real press beats a typed letter
    stopWas = stop;
    followWas = follow;
    if (phoneOff) { held = 0; continue; }                 // a lost phone sends nothing at all

    if (!pressed) waitForRelease = false;
    if (action == 's') { waitForRelease = pressed; typedDrive = 0; }        // STOP lets go of every arrow
    char want = waitForRelease ? 0 : (pressed ? pressed : (char)typedDrive);

    uint32_t now = millis();
    char query[24] = "";
    if (action == 's') strcpy(query, "act=stop");
    else if (action == 'w') strcpy(query, brain.mode() == Mode::Auto ? "act=stop" : "act=auto");
    else if (want) snprintf(query, sizeof query, "d=%c", want);
    else if (held) strcpy(query, "d=S");
    else if (now - lastSend < 220) continue;
    if (want && want == held && !action && now - lastSend < 120) continue;
    held = want;
    lastSend = now;
    phoneRequest(query);
  }
}

void startPhoneButtons() {
  for (auto& b : HOLD_BUTTONS) pinMode(b.pin, INPUT_PULLUP);
  pinMode(PIN_BTN_STOP, INPUT_PULLUP);
  pinMode(PIN_BTN_FOLLOW, INPUT_PULLUP);
  Serial.println("Press the buttons, or type a letter and Send:");
  Serial.println("  f forward   b back   l left   r right   s STOP");
  if (HAS_WALL_SENSORS) Serial.println("  w follow the wall (again = stop)");
  Serial.println("  x switch the phone off, to see the robot stop by itself");
  xTaskCreate(phoneTask, "phone", 6144, nullptr, 5, nullptr);
}
