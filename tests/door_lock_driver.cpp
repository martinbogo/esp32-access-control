// Host driver for door_lock_logic.h; see test_door_lock_logic.py.
//
//   schedule <wday> <minute> <days,from,to>...   -> 1 or 0
//   output <type> <unlocked>                     -> 1 or 0
//   valid <days> <from> <to>                     -> 1 or 0

#include "../components/door_lock/door_lock_logic.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace esphome;

int main(int argc, char **argv) {
  if (argc < 2) {
    return 2;
  }
  const std::string cmd = argv[1];
  if (cmd == "schedule" && argc >= 4) {
    std::vector<door_lock::ScheduleEntry> entries;
    for (int i = 4; i < argc; i++) {
      unsigned d = 0, f = 0, t = 0;
      if (sscanf(argv[i], "%u,%u,%u", &d, &f, &t) != 3) {
        return 2;
      }
      entries.push_back({static_cast<uint8_t>(d), static_cast<uint16_t>(f), static_cast<uint16_t>(t)});
    }
    printf("%d\n", door_lock::in_schedule(entries.data(), entries.size(), static_cast<uint8_t>(atoi(argv[2])),
                                          static_cast<uint16_t>(atoi(argv[3])))
                       ? 1
                       : 0);
    return 0;
  }
  if (cmd == "output" && argc == 4) {
    printf("%d\n", door_lock::output_on(static_cast<door_lock::LockType>(atoi(argv[2])), atoi(argv[3]) != 0) ? 1 : 0);
    return 0;
  }
  if (cmd == "valid" && argc == 5) {
    door_lock::ScheduleEntry e{static_cast<uint8_t>(atoi(argv[2])), static_cast<uint16_t>(atoi(argv[3])),
                               static_cast<uint16_t>(atoi(argv[4]))};
    printf("%d\n", door_lock::entry_valid(e) ? 1 : 0);
    return 0;
  }
  return 2;
}
