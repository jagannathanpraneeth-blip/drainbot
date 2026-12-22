// Runs the real brain.h on a list of inputs and prints what it decided.
// parity_test.py gives the same list to simulation/brain.js and compares.
#include "../DrainBot/brain.h"

static unsigned bits(float f) { unsigned u; memcpy(&u, &f, 4); return u; }

int main(int argc, char** argv) {
  FILE* in = argc > 1 ? fopen(argv[1], "rb") : nullptr;
  if (!in) return 2;
  RobotBrain* b = new RobotBrain();
  char line[128], json[512];
  while (fgets(line, sizeof line, in)) {
    line[strcspn(line, "\r\n")] = 0;
    char* p = line + 1;
    uint32_t now = (uint32_t)strtoul(p, &p, 10);     // every line starts: letter, time
    if (*p == ' ') p++;
    switch (line[0]) {
      case 'R': delete b; b = new RobotBrain(); break;              // robot restarted
      case 'C': b->command(p, now); break;                          // phone request
      case 'T': b->tick(now); break;
      case 'V': b->setBattery(atoi(p) / 1000.0f, now); break;       // millivolts
      case 'S': {                                                   // sensor number, cm
        int which = (int)strtol(p, &p, 10), cm = atoi(p);
        (which == 0 ? b->front : which == 1 ? b->wallFront : which == 2 ? b->wallRear : b->bin).add(cm);
        break;
      }
      case 'N': { int a = (int)strtol(p, &p, 10); b->nudge(a, atoi(p)); break; }
      case 'W': {                                                   // steering on its own
        int f = (int)strtol(p, &p, 10);
        WallSteer s = followWall(f, atoi(p));
        printf("steer %d %d %d\n", s.left, s.right, s.curve);
        continue;
      }
    }
    b->statusJson(json, sizeof json);
    printf("%d %d %08x %08x %d %s\n", b->leftPower, b->rightPower, bits(b->armDeg), bits(b->bucketDeg), b->linked(now), json);
  }
  return 0;
}
