// The robot's real decision code running in a simulated drain, in real time.
// simulator.py feeds it one request per line and passes the answer to the page.
#include <chrono>
#include <iostream>
#include <string>
#include "world.h"
int main() {
  RobotBrain b; World w; uint32_t now = 0;
  auto reset = [&] {
    w = World(); w.nextPing = w.nextBat = now;
    w.walls = {{-100, -24, 160, -24}, {160, -24, 460, -197}, {420, -200, 440, -140}};  // straight, 30 deg bend, box
  };
  reset();
  auto t0 = std::chrono::steady_clock::now();
  std::string line;
  while (std::getline(std::cin, line)) {
    uint32_t target = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    while (now < target) {
      Mode before = b.mode();
      b.tick(now); w.step(b, now, 0.01); now += 10;
      if (before == Mode::Clean && b.mode() == Mode::Manual && !strcmp(b.message(), "Cleaning cycle finished.")) w.binLevelCm -= 3.5;
    }
    if (line[0] == '!') {                       // test controls: !box=1  !empty  !reset  !volts=6.4
      if (line == "!empty") w.binLevelCm = BIN_EMPTY_CM;
      else if (line == "!reset") reset();
      else if (line == "!box") { double c = cos(w.th), s = sin(w.th), X = w.x + 40 * c, Y = w.y + 40 * s; w.walls.push_back({X - 10 * s, Y + 10 * c, X + 10 * s, Y - 10 * c}); }
      else if (line.rfind("!volts=", 0) == 0) w.volts = (float)atof(line.c_str() + 7);
      std::cout << "{}" << std::endl;
      continue;
    }
    b.command(line.c_str() + 1, now);
    char j[512]; b.statusJson(j, sizeof j);
    std::cout << j << std::endl;
  }
}
