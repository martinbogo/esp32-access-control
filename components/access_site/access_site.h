#pragma once

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/text_sensor/text_sensor.h"

#include <mutex>
#include <string>

namespace esphome {
namespace access_site {

class AccessSite : public Component {
 public:
  // The name from the config; a name set at run time replaces it.
  void set_name(const std::string &name) { this->name_ = name; }
  // Any thread.
  std::string get_name() const {
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->name_;
  }
  // Main loop. Kept in flash; empty goes back to the config's name.
  bool set_runtime_name(const std::string &name);

  void set_name_sensor(text_sensor::TextSensor *sensor) { this->name_sensor_ = sensor; }

  void setup() override;
  void dump_config() override;

 protected:
  std::string name_;
  std::string config_name_;
  mutable std::mutex mutex_;
  ESPPreferenceObject pref_;
  text_sensor::TextSensor *name_sensor_{nullptr};
};

}  // namespace access_site
}  // namespace esphome
