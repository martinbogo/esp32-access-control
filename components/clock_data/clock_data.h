#pragma once

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"

#include <cstdint>
#include <string>
#include <vector>

namespace esphome {
namespace clock_data {

struct ClockDataStore {
  // Longest frame kept. A Track 2 frame is under 300 bits: about 22 leading
  // zeros, 40 characters of 5 bits and trailing zeros (MagTek 99875148).
  static constexpr uint16_t MAX_BITS = 512;

  ISRInternalGPIOPin data;
  volatile uint8_t bits[MAX_BITS];
  volatile uint16_t count{0};
  volatile uint32_t last_bit_time{0};
  volatile bool overflow{false};

  static void clock_intr(ClockDataStore *arg);
};

class ClockDataTagTrigger : public Trigger<std::string> {};
class ClockDataRawTrigger : public Trigger<std::string> {};

class ClockData : public Component {
 public:
  float get_setup_priority() const override { return setup_priority::HARDWARE; }
  void setup() override;
  void loop() override;
  void dump_config() override;

  void set_data_pin(InternalGPIOPin *pin) { this->data_pin_ = pin; }
  void set_clock_pin(InternalGPIOPin *pin) { this->clock_pin_ = pin; }
  void set_frame_timeout(uint32_t ms) { this->frame_timeout_ms_ = ms; }
  void set_min_bits(uint16_t bits) { this->min_bits_ = bits; }
  void register_tag_trigger(ClockDataTagTrigger *trig) { this->tag_triggers_.push_back(trig); }
  void register_raw_trigger(ClockDataRawTrigger *trig) { this->raw_triggers_.push_back(trig); }

 protected:
  InternalGPIOPin *data_pin_{nullptr};
  InternalGPIOPin *clock_pin_{nullptr};
  uint32_t frame_timeout_ms_{25};
  uint16_t min_bits_{10};
  ClockDataStore store_{};
  std::vector<ClockDataTagTrigger *> tag_triggers_;
  std::vector<ClockDataRawTrigger *> raw_triggers_;
};

}  // namespace clock_data
}  // namespace esphome
