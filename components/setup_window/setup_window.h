#pragma once

#include "esphome/core/component.h"

#include <cstdint>

namespace esphome {
namespace setup_window {

// A time when the device can be set up: the Wi-Fi fallback hotspot (and its
// captive portal) may start, and web_admin accepts the default login.
//
// - It never closes before the device has joined a network during this
//   boot, so a device that was never set up, or whose network is gone, can't
//   be stranded unreachable.
// - Once joined, it closes `timeout` after boot or after joining, whichever
//   is later. Then no fallback hotspot starts for the rest of the run, so
//   knocking the device off Wi-Fi no longer offers a portal that could point
//   it at another network.
// - Only a power-up or a reset from the button or USB opens it again. A
//   restart the device does itself (Wi-Fi or API reboot timeout, a crash, a
//   restart button) keeps it as it was, so jamming Wi-Fi until the device
//   reboots doesn't reopen it. A device with no saved network always opens.
class SetupWindow : public Component {
 public:
  void set_timeout(uint32_t ms) { this->timeout_ms_ = ms; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  // After Wi-Fi, which loads networks saved by the portal or Improv.
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  bool is_open() const { return !this->closed_; }
  uint32_t timeout_ms() const { return this->timeout_ms_; }

 protected:
  void close_(bool log);

  uint32_t timeout_ms_{15 * 60 * 1000};
  uint32_t deadline_ms_{0};
  bool joined_{false};
  bool closed_{false};
  const char *open_reason_{""};
};

extern SetupWindow *global_setup_window;  // NOLINT

}  // namespace setup_window
}  // namespace esphome
