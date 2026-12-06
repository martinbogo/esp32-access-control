#include "access_site.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <cstring>

namespace esphome {
namespace access_site {

static const char *const TAG = "access_site";
static constexpr size_t SITE_NAME_MAX = 32;

struct StoredName {
  char name[SITE_NAME_MAX + 1];
};

void AccessSite::setup() {
  this->config_name_ = this->name_;
  this->pref_ = global_preferences->make_preference<StoredName>(fnv1_hash("access_site_name"));
  StoredName stored{};
  if (this->pref_.load(&stored)) {
    stored.name[SITE_NAME_MAX] = '\0';
    if (stored.name[0] != '\0') {
      std::lock_guard<std::mutex> lock(this->mutex_);
      this->name_ = stored.name;
    }
  }
  if (this->name_sensor_ != nullptr) {
    this->name_sensor_->publish_state(this->get_name());
  }
}

bool AccessSite::set_runtime_name(const std::string &name) {
  if (name.size() > SITE_NAME_MAX) {
    return false;
  }
  for (char c : name) {
    if (c < 0x20 || c > 0x7e) {
      return false;
    }
  }
  StoredName stored{};
  strncpy(stored.name, name.c_str(), SITE_NAME_MAX);
  this->pref_.save(&stored);
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->name_ = name.empty() ? this->config_name_ : name;
  }
  if (this->name_sensor_ != nullptr) {
    this->name_sensor_->publish_state(this->get_name());
  }
  return true;
}

void AccessSite::dump_config() {
  ESP_LOGCONFIG(TAG, "Access Site:");
  ESP_LOGCONFIG(TAG, "  Name: %s", this->get_name().c_str());
}

}  // namespace access_site
}  // namespace esphome
