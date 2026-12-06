#include "device_key.h"

#include "esphome/components/api/api_server.h"
#include "esphome/core/defines.h"
#include "esphome/core/alloc_helpers.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <esp_random.h>

namespace esphome {
namespace device_key {

static const char *const TAG = "device_key";

void DeviceKey::setup() {
  this->ensure_key_();
#ifndef USE_API_NOISE_PSK_FROM_YAML
  // A client holding the key may clear it; make a new one rather than leave
  // the device open to whoever connects next.
  this->set_interval(5000, [this]() { this->ensure_key_(); });
#endif
}

void DeviceKey::ensure_key_() {
#ifndef USE_API_NOISE_PSK_FROM_YAML
  auto *api = api::global_api_server;
  if (api == nullptr || api->get_noise_ctx().has_psk()) {
    return;
  }
  noise::psk_t psk{};
  do {
    // A true RNG while Wi-Fi or Bluetooth is enabled (ESP-IDF esp_random
    // docs); Wi-Fi is set up before this runs.
    esp_fill_random(psk.data(), psk.size());
  } while (noise::NoiseContext::is_all_zeros(psk));  // all zeros means "no key"
  if (api->save_noise_psk(psk, true)) {
    ESP_LOGI(TAG, "Made a new API key; the admin can see it at /admin");
  } else {
    ESP_LOGE(TAG, "Couldn't save the new API key");
  }
#endif
}

std::string DeviceKey::key_base64() const {
  auto *api = api::global_api_server;
  if (api == nullptr || !api->get_noise_ctx().has_psk()) {
    return "";
  }
  noise::psk_t psk{};
  api->get_noise_ctx().load_psk(psk);
  return base64_encode(psk.data(), psk.size());
}

void DeviceKey::dump_config() {
  ESP_LOGCONFIG(TAG, "Device key:");
  ESP_LOGCONFIG(TAG, "  API key: %s", this->key_base64().empty() ? "NOT SET" : "set (shown at /admin)");
  ESP_LOGCONFIG(TAG, "  OTA: encryption required");
}

}  // namespace device_key
}  // namespace esphome
