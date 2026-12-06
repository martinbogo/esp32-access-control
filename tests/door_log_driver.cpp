// Host driver for door_lock_logic.h and access_log_record.h; see
// test_door_lock_logic.py and test_access_log_record.py.
//
//   schedule <wday> <minute> <days,from,to>...   -> 1 or 0
//   output <type> <unlocked>                     -> 1 or 0
//   valid <days> <from> <to>                     -> 1 or 0
//   h10301 <value>                               -> facility card parity
//   csv <text>                                   -> the field
//   event <reader> <who> <text>                  -> size and fields after truncation

#include "../components/access_log/access_log_record.h"
#include "../components/door_lock/door_lock_logic.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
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
  if (cmd == "h10301" && argc == 3) {
    auto h = access_log::h10301_decode(strtoull(argv[2], nullptr, 0));
    printf("%u %u %d\n", static_cast<unsigned>(h.facility), static_cast<unsigned>(h.card), h.parity_ok ? 1 : 0);
    return 0;
  }
  if (cmd == "csv" && argc == 3) {
    printf("%s\n", access_log::csv_field(argv[2]).c_str());
    return 0;
  }
  if (cmd == "event" && argc == 5) {
    auto e =
        access_log::make_event(access_log::EventKind::GRANTED, 1700000000, false, argv[2], true, 123, argv[3], argv[4]);
    printf("%zu|%s|%s|%s|%d\n", sizeof(e), e.reader, e.who, e.text, e.flags);
    return 0;
  }
  return 2;
}
