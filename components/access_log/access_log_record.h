#pragma once

// Event records, the H10301 decode and CSV escaping, with no ESPHome
// dependencies, so tests/test_access_log_record.py can compile them on the host.

#include <cstdint>
#include <cstring>
#include <string>

namespace esphome {
namespace access_log {

enum class EventKind : uint8_t { GRANTED = 0, DENIED = 1, SYSTEM = 2, DOOR = 3 };

static constexpr uint8_t FLAG_HAS_CARD = 0x01;
static constexpr uint8_t FLAG_UPTIME = 0x02;  // time is seconds since boot, not epoch

// Fixed size, written in place in the log file.
struct Event {
  uint32_t time;
  uint8_t flags;
  uint8_t kind;
  uint8_t reserved[2];
  uint64_t card;
  char reader[12];
  char who[28];
  char text[48];
};
static_assert(sizeof(Event) == 104, "Event layout changed; bump the file version");

inline void copy_field(char *dst, size_t size, const std::string &src) {
  size_t n = src.size() < size - 1 ? src.size() : size - 1;
  memcpy(dst, src.data(), n);
  dst[n] = '\0';
}

inline Event make_event(EventKind kind, uint32_t time, bool uptime, const std::string &reader, bool has_card,
                        uint64_t card, const std::string &who, const std::string &text) {
  Event e{};
  e.time = time;
  e.flags = (has_card ? FLAG_HAS_CARD : 0) | (uptime ? FLAG_UPTIME : 0);
  e.kind = static_cast<uint8_t>(kind);
  e.card = has_card ? card : 0;
  copy_field(e.reader, sizeof(e.reader), reader);
  copy_field(e.who, sizeof(e.who), who);
  copy_field(e.text, sizeof(e.text), text);
  return e;
}

inline const char *kind_name(uint8_t kind) {
  switch (static_cast<EventKind>(kind)) {
    case EventKind::GRANTED:
      return "granted";
    case EventKind::DENIED:
      return "denied";
    case EventKind::SYSTEM:
      return "system";
    case EventKind::DOOR:
      return "door";
  }
  return "?";
}

// HID H10301 (26-bit): even parity over the first 13 bits, 8-bit facility
// code, 16-bit card number, odd parity over the last 13 bits.
struct H10301 {
  uint32_t facility;
  uint32_t card;
  bool parity_ok;
};

inline H10301 h10301_decode(uint64_t value) {
  H10301 r{};
  const bool even_ok = (__builtin_popcountll((value >> 13) & 0x1fff) & 1) == 0;
  const bool odd_ok = (__builtin_popcountll(value & 0x1fff) & 1) == 1;
  r.parity_ok = even_ok && odd_ok;
  r.facility = (value >> 17) & 0xff;
  r.card = (value >> 1) & 0xffff;
  return r;
}

// A CSV field: quoted when it holds a comma, quote or line break; a leading
// = + - @ gets a ' so spreadsheets don't run it as a formula.
inline std::string csv_field(const char *s) {
  std::string v(s);
  if (!v.empty() && (v[0] == '=' || v[0] == '+' || v[0] == '-' || v[0] == '@')) {
    v.insert(0, "'");
  }
  if (v.find_first_of(",\"\r\n") == std::string::npos) {
    return v;
  }
  std::string out = "\"";
  for (char c : v) {
    if (c == '"') {
      out += '"';
    }
    out += c;
  }
  out += '"';
  return out;
}

}  // namespace access_log
}  // namespace esphome
