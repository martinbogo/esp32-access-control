#pragma once

// ABA Track 2 decoding for clock-and-data readers. Pure logic with no ESPHome
// dependencies, so tests/test_aba_track2.py can compile it on the host.
//
// Format, from MagTek "I/O Interface for TTL Magnetic Stripe Readers"
// (99875148), section 1:
// - leading clocking zeros, then 5-bit characters sent least significant bit
//   first and followed by an odd parity bit ("1, 2, 4, 8, parity");
// - start sentinel 0xB, data characters, end sentinel 0xF, then an LRC
//   character whose four data bits make every bit column even (the XOR of all
//   characters from the start sentinel through the end sentinel);
// - characters print as their ASCII equivalent, 0x30 + value (';' for 0xB,
//   '=' for 0xD, '?' for 0xF).
// Data is stored from the first one bit, which is the start sentinel's.

#include <cstddef>
#include <cstdint>
#include <string>

namespace esphome {
namespace clock_data {

enum class AbaStatus : uint8_t { OK, NO_START, PARITY, NO_END, LRC };

struct AbaResult {
  AbaStatus status{AbaStatus::NO_START};
  std::string data;  // the characters between the sentinels
  bool reversed{false};
};

inline const char *aba_status_str(AbaStatus status) {
  switch (status) {
    case AbaStatus::OK:
      return "ok";
    case AbaStatus::NO_START:
      return "no start sentinel";
    case AbaStatus::PARITY:
      return "character parity error";
    case AbaStatus::NO_END:
      return "no end sentinel";
    case AbaStatus::LRC:
      return "LRC mismatch";
  }
  return "unknown";
}

namespace detail {

static constexpr uint8_t ABA_START_SENTINEL = 0xB;
static constexpr uint8_t ABA_END_SENTINEL = 0xF;
// Track 2 holds at most 37 data characters (MagTek 99875148, section 1).
static constexpr size_t ABA_MAX_CHARS = 40;

inline bool aba_bit(const uint8_t *bits, size_t count, size_t i, bool reversed) {
  return bits[reversed ? count - 1 - i : i] != 0;
}

// Reads the 5-bit character at `pos`. Returns false on a parity error.
inline bool aba_char(const uint8_t *bits, size_t count, size_t pos, bool reversed, uint8_t &value) {
  value = 0;
  int ones = 0;
  for (int b = 0; b < 4; b++) {
    if (aba_bit(bits, count, pos + b, reversed)) {
      value |= 1 << b;
      ones++;
    }
  }
  if (aba_bit(bits, count, pos + 4, reversed)) {
    ones++;
  }
  return (ones & 1) == 1;
}

inline AbaResult aba_decode_direction(const uint8_t *bits, size_t count, bool reversed) {
  AbaResult result;
  result.reversed = reversed;

  size_t pos = 0;
  while (pos < count && !aba_bit(bits, count, pos, reversed)) {
    pos++;
  }
  uint8_t value = 0;
  if (pos + 5 > count || !aba_char(bits, count, pos, reversed, value) || value != ABA_START_SENTINEL) {
    result.status = AbaStatus::NO_START;
    return result;
  }

  uint8_t lrc = value;
  pos += 5;
  for (size_t chars = 0; chars <= ABA_MAX_CHARS; chars++) {
    if (pos + 5 > count) {
      result.status = AbaStatus::NO_END;
      return result;
    }
    if (!aba_char(bits, count, pos, reversed, value)) {
      result.status = AbaStatus::PARITY;
      return result;
    }
    pos += 5;
    lrc ^= value;
    if (value == ABA_END_SENTINEL) {
      uint8_t check = 0;
      if (pos + 5 > count) {
        result.status = AbaStatus::LRC;
        return result;
      }
      if (!aba_char(bits, count, pos, reversed, check)) {
        result.status = AbaStatus::PARITY;
        return result;
      }
      result.status = check == lrc ? AbaStatus::OK : AbaStatus::LRC;
      return result;
    }
    result.data.push_back(static_cast<char>('0' + value));
  }
  result.status = AbaStatus::NO_END;
  return result;
}

}  // namespace detail

// `bits` holds one bit per byte (0 or 1) in the order the reader sent them.
// A forward read is tried first, then a reversed one (a card swiped
// backwards). On failure the forward result's status is returned.
inline AbaResult aba_track2_decode(const uint8_t *bits, size_t count) {
  AbaResult forward = detail::aba_decode_direction(bits, count, false);
  if (forward.status == AbaStatus::OK) {
    return forward;
  }
  AbaResult backward = detail::aba_decode_direction(bits, count, true);
  if (backward.status == AbaStatus::OK) {
    return backward;
  }
  forward.data.clear();
  return forward;
}

}  // namespace clock_data
}  // namespace esphome
