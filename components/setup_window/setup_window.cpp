#include "setup_window.h"

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/defines.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif

#include <esp_attr.h>
#include <esp_system.h>

namespace esphome {
namespace setup_window {

static const char *const TAG = "setup_window";

// Survives restarts the device does itself, but not a power-up, so a closed
// window stays closed across them.
static constexpr uint32_t CLOSED_MAGIC = 0x534E5743;  // "CWNS"
static RTC_NOINIT_ATTR uint32_t closed_marker;        // NOLINT

SetupWindow *global_setup_window = nullptr;  // NOLINT

// A reset that needs someone at the device: power, the reset button or USB.
static bool physical_reset(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
    case ESP_RST_EXT:
    case ESP_RST_BROWNOUT:
    case ESP_RST_USB:
    case ESP_RST_UNKNOWN:
      return true;
    default:
      return false;
  }
}

void SetupWindow::setup() {
  global_setup_window = this;
  this->deadline_ms_ = this->timeout_ms_;
  auto *wifi = wifi::global_wifi_component;
  if (wifi == nullptr || !wifi->has_sta()) {
    this->open_reason_ = "no Wi-Fi network saved";
  } else if (physical_reset(esp_reset_reason())) {
    this->open_reason_ = "power-up or reset";
  } else if (closed_marker != CLOSED_MAGIC) {
    this->open_reason_ = "still open before restart";
  } else {
    this->close_(false);
    return;
  }
  closed_marker = 0;
}

void SetupWindow::loop() {
  auto *wifi = wifi::global_wifi_component;
  const uint32_t now = millis();
  if (!this->joined_) {
    if (wifi == nullptr || !wifi->is_connected()) {
      return;  // not on a network yet: stay open
    }
    // A full window from now, so the first login isn't refused moments after
    // joining.
    this->joined_ = true;
    if (now + this->timeout_ms_ > this->deadline_ms_) {
      this->deadline_ms_ = now + this->timeout_ms_;
    }
    ESP_LOGI(TAG, "Joined a network; setup stays open for %u s",
             (unsigned) ((this->deadline_ms_ - now) / 1000));
  }
  if (now > this->deadline_ms_) {
    this->close_(true);
  }
}

void SetupWindow::close_(bool log) {
  this->closed_ = true;
  closed_marker = CLOSED_MAGIC;
  auto *wifi = wifi::global_wifi_component;
  if (wifi != nullptr) {
    // No new fallback hotspot for the rest of this run. One already running
    // (Wi-Fi was down when the window closed) stops when Wi-Fi reconnects;
    // its portal stops now.
    wifi->set_ap_timeout(0);
  }
#ifdef USE_CAPTIVE_PORTAL
  auto *portal = captive_portal::global_captive_portal;
  if (portal != nullptr && portal->is_active()) {
    portal->end();
  }
#endif
  if (log) {
    ESP_LOGI(TAG, "Setup window closed: no fallback hotspot or default login until power-up");
  }
  this->disable_loop();
}

void SetupWindow::dump_config() {
  ESP_LOGCONFIG(TAG, "Setup window:");
  ESP_LOGCONFIG(TAG, "  Timeout: %u s", (unsigned) (this->timeout_ms_ / 1000));
  if (this->closed_) {
    ESP_LOGCONFIG(TAG, "  State: closed (restarted by the device; power-up or reset opens it)");
  } else {
    ESP_LOGCONFIG(TAG, "  State: open (%s)", this->open_reason_);
  }
}

}  // namespace setup_window
}  // namespace esphome
