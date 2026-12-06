#include "clock_data.h"
#include "aba_track2.h"

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome {
namespace clock_data {

static const char *const TAG = "clock_data";

// One bit per falling clock edge. MagTek 99875148, section 1: interrupt on the
// falling edge of the strobe, and a low data line means a one. HID ProxPro
// installation guide (5355-900 Rev N.1, section 8.5): data is valid 10 us
// (min) before the negative edge of the clock/strobe.
void IRAM_ATTR HOT ClockDataStore::clock_intr(ClockDataStore *arg) {
  const bool one = !arg->data.digital_read();
  const uint16_t count = arg->count;
  if (count < MAX_BITS) {
    arg->bits[count] = one ? 1 : 0;
    arg->count = count + 1;
  } else {
    arg->overflow = true;
  }
  arg->last_bit_time = millis();
}

void ClockData::setup() {
  this->data_pin_->setup();
  this->store_.data = this->data_pin_->to_isr();
  this->clock_pin_->setup();
  this->clock_pin_->attach_interrupt(ClockDataStore::clock_intr, &this->store_, gpio::INTERRUPT_FALLING_EDGE);
}

void ClockData::loop() {
  if (this->store_.count == 0) {
    return;
  }
  // The frame ends when the clock has been quiet for the timeout. The board's
  // reader ports have no card-present line, so it can't end the frame.
  if (millis() - this->store_.last_bit_time < this->frame_timeout_ms_) {
    return;
  }

  uint8_t bits[ClockDataStore::MAX_BITS];
  uint16_t count;
  bool overflow;
  {
    InterruptLock lock;
    count = this->store_.count;
    for (uint16_t i = 0; i < count; i++) {
      bits[i] = this->store_.bits[i];
    }
    overflow = this->store_.overflow;
    this->store_.count = 0;
    this->store_.overflow = false;
  }

  if (count < this->min_bits_) {
    ESP_LOGV(TAG, "Ignoring %u-bit burst", count);
    return;
  }
  if (overflow) {
    ESP_LOGW(TAG, "Frame longer than %u bits; kept the first %u", ClockDataStore::MAX_BITS, count);
  }

  std::string raw(count, '0');
  for (uint16_t i = 0; i < count; i++) {
    if (bits[i]) {
      raw[i] = '1';
    }
  }
  ESP_LOGV(TAG, "Received %u bits: %s", count, raw.c_str());
  for (auto *trigger : this->raw_triggers_) {
    trigger->trigger(raw);
  }

  const AbaResult result = aba_track2_decode(bits, count);
  if (result.status != AbaStatus::OK) {
    ESP_LOGW(TAG, "%u-bit frame not ABA Track 2: %s", count, aba_status_str(result.status));
    return;
  }
  ESP_LOGD(TAG, "Received tag: %s%s", result.data.c_str(), result.reversed ? " (reversed)" : "");
  for (auto *trigger : this->tag_triggers_) {
    trigger->trigger(result.data);
  }
}

void ClockData::dump_config() {
  ESP_LOGCONFIG(TAG, "Clock-and-data reader:");
  LOG_PIN("  Data pin: ", this->data_pin_);
  LOG_PIN("  Clock pin: ", this->clock_pin_);
  ESP_LOGCONFIG(TAG, "  Frame timeout: %u ms", (unsigned) this->frame_timeout_ms_);
  ESP_LOGCONFIG(TAG, "  Minimum bits: %u", this->min_bits_);
}

}  // namespace clock_data
}  // namespace esphome
