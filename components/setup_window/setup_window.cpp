#include "setup_window.h"

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace setup_window {

static const char *const TAG = "setup_window";

SetupWindow *global_setup_window = nullptr;  // NOLINT

void SetupWindow::setup() {
  global_setup_window = this;
  this->has_network_ = wifi::global_wifi_component != nullptr && wifi::global_wifi_component->has_sta();
  this->deadline_ms_ = this->timeout_ms_;
}

void SetupWindow::loop() {
  auto *wifi = wifi::global_wifi_component;
  if (wifi == nullptr) {
    this->disable_loop();
    return;
  }
  const uint32_t now = millis();
  if (!this->has_network_) {
    if (!wifi->is_connected()) {
      return;  // never set up: stay open
    }
    // Set up during this boot: a full window from now, so the first login
    // isn't refused moments after joining the network.
    this->has_network_ = true;
    if (now + this->timeout_ms_ > this->deadline_ms_) {
      this->deadline_ms_ = now + this->timeout_ms_;
    }
    ESP_LOGI(TAG, "Joined a network; setup stays open for %u s", (unsigned) (this->timeout_ms_ / 1000));
  }
  if (now > this->deadline_ms_) {
    this->close_();
  }
}

void SetupWindow::close_() {
  this->closed_ = true;
  // No new fallback hotspot for the rest of this run. One already running (the
  // network was down when the window closed) stops when Wi-Fi reconnects.
  wifi::global_wifi_component->set_ap_timeout(0);
  ESP_LOGI(TAG, "Setup window closed: no fallback hotspot or default login until restart");
  this->disable_loop();
}

void SetupWindow::dump_config() {
  ESP_LOGCONFIG(TAG, "Setup window:");
  ESP_LOGCONFIG(TAG, "  Timeout: %u s", (unsigned) (this->timeout_ms_ / 1000));
  ESP_LOGCONFIG(TAG, "  Wi-Fi network set: %s", YESNO(this->has_network_));
}

}  // namespace setup_window
}  // namespace esphome
