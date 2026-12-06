// Host driver for access_log_record.h; see test_access_log_record.py.
//
//   h10301 <value>                               -> facility card parity
//   csv <text>                                   -> the field
//   event <reader> <who> <text>                  -> size and fields after truncation

#include "../components/access_log/access_log_record.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace esphome;

int main(int argc, char **argv) {
  if (argc < 2) {
    return 2;
  }
  const std::string cmd = argv[1];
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
