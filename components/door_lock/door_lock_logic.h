#pragma once

// Door lock rules with no ESPHome dependencies, so tests/test_door_lock_logic.py
// can compile them on the host.

#include <cstddef>
#include <cstdint>

namespace esphome {
namespace door_lock {

enum class LockType : uint8_t {
  STRIKE_FAIL_SECURE = 0,  // power unlocks
  STRIKE_FAIL_SAFE = 1,    // power locks
  MAGLOCK = 2,             // power locks
  PULSE = 3,               // a timed pulse, never held
};

enum class SensorMode : uint8_t {
  NONE = 0,
  CLOSED_WHEN_CONTACT_CLOSED = 1,
  CLOSED_WHEN_CONTACT_OPEN = 2,
};

static constexpr size_t SCHEDULE_MAX = 8;

// days: bit 0 = Sunday ... bit 6 = Saturday. Minutes from midnight. A span
// with to < from runs past midnight into the next day; from == to is empty.
struct ScheduleEntry {
  uint8_t days;
  uint16_t from_min;
  uint16_t to_min;
};

inline bool lock_type_valid(uint8_t t) { return t <= static_cast<uint8_t>(LockType::PULSE); }

// Whether the relay output is energized.
inline bool output_on(LockType type, bool unlocked) {
  if (type == LockType::STRIKE_FAIL_SAFE || type == LockType::MAGLOCK) {
    return !unlocked;
  }
  return unlocked;
}

// Pulse locks can only be pulsed; holding them open or scheduling them isn't
// possible.
inline bool can_hold(LockType type) { return type != LockType::PULSE; }

inline bool entry_valid(const ScheduleEntry &e) {
  return (e.days & 0x7F) != 0 && e.from_min < 1440 && e.to_min < 1440 && e.from_min != e.to_min;
}

// wday: 0 = Sunday. minute: 0..1439.
inline bool in_schedule(const ScheduleEntry *entries, size_t count, uint8_t wday, uint16_t minute) {
  const uint8_t today = 1u << (wday % 7);
  const uint8_t yesterday = 1u << ((wday + 6) % 7);
  for (size_t i = 0; i < count; i++) {
    const ScheduleEntry &e = entries[i];
    if (!entry_valid(e)) {
      continue;
    }
    if (e.from_min < e.to_min) {
      if ((e.days & today) && minute >= e.from_min && minute < e.to_min) {
        return true;
      }
    } else {
      if ((e.days & today) && minute >= e.from_min) {
        return true;
      }
      if ((e.days & yesterday) && minute < e.to_min) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace door_lock
}  // namespace esphome
