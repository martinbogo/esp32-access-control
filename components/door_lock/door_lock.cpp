#include "door_lock.h"

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <ctime>

namespace esphome {
namespace door_lock {

static const char *const TAG = "door_lock";
static constexpr uint32_t SETTINGS_VERSION = 1;
// While the door is held open past the alarm time, the readers beep this often.
static constexpr uint32_t HELD_BEEP_INTERVAL_MS = 10000;
// A door that opens this soon after relocking was let go late, not forced.
static constexpr uint32_t FORCED_GRACE_MS = 2000;
// Earlier than this (September 2020), the clock hasn't been set yet.
static constexpr time_t CLOCK_VALID_AFTER = 1600000000;

struct StoredSettings {
  uint32_t version;
  DoorSettings settings;
};

static const char *type_name(LockType t) {
  switch (t) {
    case LockType::STRIKE_FAIL_SECURE:
      return "strike, fail-secure";
    case LockType::STRIKE_FAIL_SAFE:
      return "strike, fail-safe";
    case LockType::MAGLOCK:
      return "maglock";
    case LockType::PULSE:
      return "relay pulse";
  }
  return "?";
}

static std::string clock_text() {
  time_t now = ::time(nullptr);
  if (now < CLOCK_VALID_AFTER) {
    return "";
  }
  struct tm tm {};
  localtime_r(&now, &tm);
  char buf[8];
  strftime(buf, sizeof(buf), "%H:%M", &tm);
  return buf;
}

void DoorLock::setup() {
  this->settings_ = this->defaults_;
  this->pref_ = global_preferences->make_preference<StoredSettings>(fnv1_hash("door_lock_settings"));
  StoredSettings stored{};
  if (this->pref_.load(&stored) && stored.version == SETTINGS_VERSION && lock_type_valid(stored.settings.lock_type) &&
      stored.settings.schedule_count <= SCHEDULE_MAX) {
    this->settings_ = stored.settings;
  }
  this->traits.set_supports_open(true);
  this->apply_(millis());
}

void DoorLock::dump_config() {
  ESP_LOGCONFIG(TAG, "Door lock:");
  ESP_LOGCONFIG(TAG, "  Type: %s", type_name(this->type_()));
  ESP_LOGCONFIG(TAG, "  Unlock time: %u s", this->settings_.unlock_s);
  ESP_LOGCONFIG(TAG, "  Door sensor: %s", this->sensor_ != nullptr ? "yes" : "no");
  ESP_LOGCONFIG(TAG, "  Exit button: %s", this->exit_ != nullptr ? "yes" : "no");
  ESP_LOGCONFIG(TAG, "  Schedule entries: %u", this->settings_.schedule_count);
}

void DoorLock::event_(const std::string &text, const std::string &who) {
  ESP_LOGI(TAG, "%s%s%s", text.c_str(), who.empty() ? "" : " by ", who.c_str());
#ifdef USE_ACCESS_LOG
  if (this->log_ != nullptr) {
    this->log_->log(access_log::EventKind::DOOR, text, who);
  }
#endif
}

bool DoorLock::door_closed_() const {
  if (this->sensor_ == nullptr || !this->sensor_->has_state()) {
    return true;
  }
  const bool contact = this->sensor_->state;
  switch (static_cast<SensorMode>(this->settings_.sensor_mode)) {
    case SensorMode::CLOSED_WHEN_CONTACT_CLOSED:
      return contact;
    case SensorMode::CLOSED_WHEN_CONTACT_OPEN:
      return !contact;
    default:
      return true;
  }
}

void DoorLock::unlock_timed(uint32_t seconds, const std::string &who) {
  if (seconds == 0) {
    seconds = this->settings_.unlock_s;
  }
  if (seconds == 0) {
    seconds = 1;
  }
  this->unlock_until_ = millis() + seconds * 1000;
  if (this->unlock_until_ == 0) {
    this->unlock_until_ = 1;
  }
  this->unlock_who_ = who;
  this->opened_since_unlock_ = false;
  this->event_("unlocked for " + std::to_string(seconds) + " s", who);
  this->apply_(millis());
}

bool DoorLock::hold(const std::string &who) {
  if (!can_hold(this->type_())) {
    return false;
  }
  this->held_ = true;
  this->unlock_who_ = who;
  this->event_("held unlocked", who);
  this->apply_(millis());
  return true;
}

void DoorLock::lock_now(const std::string &who) {
  this->held_ = false;
  this->unlock_until_ = 0;
  this->event_(this->scheduled_ ? "locked (schedule keeps it unlocked)" : "locked", who);
  this->apply_(millis());
}

void DoorLock::control(const lock::LockCall &call) {
  auto state = call.get_state();
  if (!state.has_value()) {
    return;
  }
  if (*state == lock::LOCK_STATE_LOCKED) {
    this->lock_now("Home Assistant");
  } else if (*state == lock::LOCK_STATE_UNLOCKED) {
    if (!this->hold("Home Assistant")) {
      this->unlock_timed(0, "Home Assistant");
    }
  }
}

void DoorLock::open_latch() { this->unlock_timed(0, "Home Assistant"); }

// Ends an expired timed unlock, works out whether the door should be
// unlocked now, and drives the outputs and the lock entity to match.
void DoorLock::apply_(uint32_t now) {
  if (this->unlock_until_ != 0 && (int32_t) (now - this->unlock_until_) >= 0) {
    this->unlock_until_ = 0;
    this->event_("relocked");
  }
  const bool holdable = can_hold(this->type_());
  const bool unlocked = this->unlock_until_ != 0 || (holdable && (this->held_ || this->scheduled_));
  if (unlocked != this->unlocked_ && !unlocked) {
    this->relocked_at_ = now;
  }
  this->unlocked_ = unlocked;
  const bool on = output_on(this->type_(), unlocked);
  if (!this->output_applied_ || on != this->output_state_) {
    this->output_state_ = on;
    this->output_applied_ = true;
    if (this->output_ != nullptr) {
      this->output_->set_state(on);
    }
    if (this->output_2_ != nullptr) {
      this->output_2_->set_state(on);
    }
  }
  this->publish_state(unlocked ? lock::LOCK_STATE_UNLOCKED : lock::LOCK_STATE_LOCKED);

  std::lock_guard<std::mutex> lock(this->mutex_);
  this->status_.unlocked = unlocked;
  this->status_.held = this->held_ && holdable;
  this->status_.scheduled = this->scheduled_ && holdable;
  this->status_.remaining_s = this->unlock_until_ != 0 ? (this->unlock_until_ - now + 999) / 1000 : 0;
}

void DoorLock::loop() {
  const uint32_t now = millis();

  // Schedule, once a second, only with a set clock.
  if (now - this->last_schedule_check_ >= 1000) {
    this->last_schedule_check_ = now;
    bool in = false;
    time_t t = ::time(nullptr);
    if (t >= CLOCK_VALID_AFTER && this->settings_.schedule_count > 0) {
      struct tm tm {};
      localtime_r(&t, &tm);
      in = in_schedule(this->settings_.schedule, this->settings_.schedule_count, tm.tm_wday,
                       tm.tm_hour * 60 + tm.tm_min);
    }
    if (in != this->scheduled_) {
      this->scheduled_ = in;
      if (can_hold(this->type_())) {
        this->event_(in ? "schedule: unlocked" : "schedule: locked");
      }
    }
  }

  // Exit button: unlock on press.
  if (this->exit_ != nullptr && this->exit_->has_state()) {
    const bool pressed = this->exit_->state;
    if (pressed && !this->last_exit_ && this->settings_.exit_unlocks) {
      this->unlock_timed(0, "exit button");
    }
    this->last_exit_ = pressed;
  }

  // Door sensor: opened, closed and forced-open events, relock on close,
  // and the held-open alarm.
  if (this->sensor_ != nullptr && this->settings_.sensor_mode != 0 && this->sensor_->has_state()) {
    const bool closed = this->door_closed_();
    if (!this->sensor_seen_) {
      this->sensor_seen_ = true;
      this->last_closed_ = closed;
    } else if (closed != this->last_closed_) {
      this->last_closed_ = closed;
      if (!closed) {
        // Opened while locked, and not just after a relock: forced.
        this->opened_at_ = now;
        this->held_open_logged_ = false;
        if (!this->unlocked_ && now - this->relocked_at_ > FORCED_GRACE_MS) {
          this->event_("forced open");
        } else {
          this->event_("opened");
          std::string text = clock_text();
          if (!this->unlock_who_.empty()) {
            text += (text.empty() ? "" : " ") + std::string("by ") + this->unlock_who_;
          }
          std::lock_guard<std::mutex> lock(this->mutex_);
          this->status_.last_open = text;
        }
        this->opened_since_unlock_ = true;
      } else {
        this->event_("closed");
        if (this->settings_.relock_on_close && this->unlock_until_ != 0 && this->opened_since_unlock_) {
          this->unlock_until_ = 0;
          this->event_("relocked");
        }
      }
    }
    if (!closed && this->settings_.held_open_s > 0 && now - this->opened_at_ >= this->settings_.held_open_s * 1000u) {
      if (!this->held_open_logged_) {
        this->held_open_logged_ = true;
        this->event_("held open");
        this->last_held_beep_ = now - HELD_BEEP_INTERVAL_MS;
      }
      if (now - this->last_held_beep_ >= HELD_BEEP_INTERVAL_MS) {
        this->last_held_beep_ = now;
#ifdef USE_ACCESS_LOG
        if (this->log_ != nullptr) {
          this->log_->beep_all();
        }
#endif
      }
    }
  }

  this->apply_(now);
}

DoorSettings DoorLock::get_settings() const {
  std::lock_guard<std::mutex> lock(this->mutex_);
  return this->settings_;
}

DoorStatus DoorLock::get_status() const {
  std::lock_guard<std::mutex> lock(this->mutex_);
  return this->status_;
}

const char *DoorLock::set_settings(const DoorSettings &s, const std::string &who) {
  if (!lock_type_valid(s.lock_type)) {
    return "Unknown lock type.";
  }
  if (s.sensor_mode > static_cast<uint8_t>(SensorMode::CLOSED_WHEN_CONTACT_OPEN)) {
    return "Unknown sensor setting.";
  }
  if (s.unlock_s < 1 || s.unlock_s > 600) {
    return "Unlock time: 1 to 600 s.";
  }
  if (s.held_open_s > 3600) {
    return "Held-open alarm: 0 to 3600 s.";
  }
  if (s.schedule_count > SCHEDULE_MAX) {
    return "Too many schedule entries (8 max).";
  }
  for (uint8_t i = 0; i < s.schedule_count; i++) {
    if (!entry_valid(s.schedule[i])) {
      return "Each schedule entry needs a day and different from/to times.";
    }
  }
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->settings_ = s;
  }
  if (!can_hold(this->type_())) {
    this->held_ = false;
  }
  StoredSettings stored{SETTINGS_VERSION, s};
  this->pref_.save(&stored);
  global_preferences->sync();
  this->last_schedule_check_ = millis() - 1000;  // re-check now
  this->event_("door settings saved", who);
  this->apply_(millis());
  return nullptr;
}

}  // namespace door_lock
}  // namespace esphome
