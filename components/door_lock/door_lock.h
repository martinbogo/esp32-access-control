#pragma once

#include "door_lock_logic.h"

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/lock/lock.h"
#include "esphome/components/output/binary_output.h"
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"

#ifdef USE_ACCESS_LOG
#include "esphome/components/access_log/access_log.h"
#endif

#include <mutex>
#include <string>

namespace esphome {
namespace door_lock {

// Settings kept in flash, edited from the admin panel with set_settings().
// Until it is first called, the defaults from the YAML.
struct DoorSettings {
  uint8_t lock_type{static_cast<uint8_t>(LockType::STRIKE_FAIL_SECURE)};
  uint8_t sensor_mode{static_cast<uint8_t>(SensorMode::NONE)};
  uint8_t relock_on_close{1};
  uint8_t exit_unlocks{0};
  uint16_t unlock_s{3};
  uint16_t held_open_s{0};  // 0: no alarm
  uint8_t schedule_count{0};
  ScheduleEntry schedule[SCHEDULE_MAX]{};
};

// A snapshot for the admin panel, read from the HTTP task.
struct DoorStatus {
  bool unlocked{false};
  bool held{false};
  bool scheduled{false};
  uint32_t remaining_s{0};
  std::string last_open;  // "HH:MM by <who>"
};

// Drives a door strike, maglock or relay from the configured output(s),
// with an optional door sensor and exit button. Shows up as a lock in Home
// Assistant: lock, unlock (stays unlocked) and open (timed unlock).
class DoorLock : public lock::Lock, public Component {
 public:
  void set_output(output::BinaryOutput *out) { this->output_ = out; }
  void set_output_2(output::BinaryOutput *out) { this->output_2_ = out; }
  void set_door_sensor(binary_sensor::BinarySensor *s) { this->sensor_ = s; }
  void set_exit_button(binary_sensor::BinarySensor *s) { this->exit_ = s; }
  void set_default_lock_type(uint8_t t) { this->defaults_.lock_type = t; }
  void set_default_unlock_s(uint16_t s) { this->defaults_.unlock_s = s; }
  void set_default_sensor_mode(uint8_t m) { this->defaults_.sensor_mode = m; }
  void set_default_relock_on_close(bool b) { this->defaults_.relock_on_close = b; }
  void set_default_held_open_s(uint16_t s) { this->defaults_.held_open_s = s; }
  void set_default_exit_unlocks(bool b) { this->defaults_.exit_unlocks = b; }
#ifdef USE_ACCESS_LOG
  void set_access_log(access_log::AccessLog *log) { this->log_ = log; }
#endif

  // Early, so a fail-safe lock or maglock is locked as soon as possible.
  float get_setup_priority() const override { return setup_priority::HARDWARE; }
  void setup() override;
  void loop() override;
  void dump_config() override;

  // Main loop only. seconds 0 uses the configured unlock time.
  void unlock_timed(uint32_t seconds, const std::string &who);
  bool hold(const std::string &who);
  void lock_now(const std::string &who);

  // Any thread.
  DoorSettings get_settings() const;
  DoorStatus get_status() const;
  // The relay outputs (output_2 is nullptr with one relay).
  output::BinaryOutput *get_output() const { return this->output_; }
  output::BinaryOutput *get_output_2() const { return this->output_2_; }
  bool has_sensor() const { return this->sensor_ != nullptr; }
  bool has_exit_button() const { return this->exit_ != nullptr; }
  // Main loop only. Validates, saves to flash and logs. Returns nullptr on
  // success, else the reason it was refused.
  const char *set_settings(const DoorSettings &s, const std::string &who);

 protected:
  void control(const lock::LockCall &call) override;
  void open_latch() override;
  void apply_(uint32_t now);
  void event_(const std::string &text, const std::string &who = "");
  bool door_closed_() const;
  LockType type_() const { return static_cast<LockType>(this->settings_.lock_type); }

  output::BinaryOutput *output_{nullptr};
  output::BinaryOutput *output_2_{nullptr};
  binary_sensor::BinarySensor *sensor_{nullptr};
  binary_sensor::BinarySensor *exit_{nullptr};
#ifdef USE_ACCESS_LOG
  access_log::AccessLog *log_{nullptr};
#endif
  ESPPreferenceObject pref_;
  DoorSettings defaults_{};
  DoorSettings settings_{};
  // settings_ is written only on the main loop, which reads it freely; the
  // HTTP task reads it, and status_, through the getters under this lock.
  mutable std::mutex mutex_;
  DoorStatus status_{};

  uint32_t unlock_until_{0};  // millis; 0 = no timed unlock
  bool held_{false};
  bool scheduled_{false};
  bool unlocked_{false};
  bool output_state_{false};
  bool output_applied_{false};
  bool opened_since_unlock_{false};
  bool last_closed_{true};
  bool sensor_seen_{false};
  bool last_exit_{false};
  uint32_t opened_at_{0};
  uint32_t relocked_at_{0};
  uint32_t last_held_beep_{0};
  bool held_open_logged_{false};
  uint32_t last_schedule_check_{0};
  std::string unlock_who_;
};

}  // namespace door_lock
}  // namespace esphome
