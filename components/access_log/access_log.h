#pragma once

#include "access_log_record.h"

#include "esphome/components/access_db/access_db.h"
#include "esphome/core/component.h"
#include "esphome/core/defines.h"

#ifdef USE_ACCESS_SYSLOG
#include "esphome/components/access_syslog/access_syslog.h"
#endif

#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace esphome {
namespace access_log {

static constexpr size_t LOG_CAPACITY = 500;

// What the admin panel shows for a reader; set in YAML.
struct ReaderView {
  std::string id;
  std::string port;
  std::string name;
  std::string type;
  bool led_inverted{false};
  bool beep_inverted{false};
  bool has_last{false};
  std::string last_key;
  std::string last_time;
  bool last_granted{false};
};

struct LearnView {
  bool active{false};
  uint32_t remaining_s{0};
  bool done{false};
  std::string reader;
  std::string type;
  int bits{0};
  std::string hex;
  std::string key;
  std::string h10301;
  bool in_list{false};
  std::string who;
};

// The last 500 events, kept in flash (a file on the access database's
// LittleFS partition) and sent to syslog; the registry of readers; and
// learn mode, which reports the next card read in detail.
class AccessLog : public Component {
 public:
  void set_access_db(access_db::AccessDb *db) { this->db_ = db; }
#ifdef USE_ACCESS_SYSLOG
  void set_syslog(access_syslog::AccessSyslog *syslog) { this->syslog_ = syslog; }
#endif

  // After the access database, which mounts the filesystem.
  float get_setup_priority() const override { return setup_priority::WIFI - 2.0f; }
  void setup() override;
  void loop() override;
  void dump_config() override;

  // Any thread.
  void log(EventKind kind, const std::string &text, const std::string &who = "", const std::string &reader = "",
           bool has_card = false, uint64_t card = 0);

  // Main loop (reader packages).
  void register_reader(const std::string &id, const std::string &port, const std::string &name, const std::string &type,
                       bool led_inverted, bool beep_inverted, std::function<void()> beep, std::function<void()> led);
  void note_frame(const std::string &reader_id, int bits, uint64_t value);
  void note_frame_bits(const std::string &reader_id, const std::string &bits);
  // A tag and the grant result (access-grant.yaml).
  void card(const std::string &reader_id, const std::string &code, bool granted, const std::string &uid,
            const std::string &name, const std::string &nickname);
  void beep_all();
  bool test_beep(size_t index);
  bool test_led(size_t index);

  // Any thread.
  void start_learn();
  LearnView get_learn() const;
  std::vector<ReaderView> get_readers() const;
  size_t event_count() const;
  // Copies up to `max` events, newest first, skipping `offset` matching
  // ones. kinds: bit mask of EventKind (0 = all).
  std::vector<Event> get_events(size_t offset, size_t max, uint8_t kinds) const;
  // Clears the ring and deletes the file (factory reset).
  void erase();

  static std::string format_time(const Event &e, bool full);
  static std::string display_name(const std::string &uid, const std::string &name, const std::string &nickname);

 protected:
  struct Reader {
    ReaderView view;
    std::function<void()> beep;
    std::function<void()> led;
    uint32_t frame_ms{0};
    int frame_bits{0};
    std::string frame_hex;
    bool frame_has_value{false};
    uint64_t frame_value{0};
  };

  void open_file_();
  void flush_();
  void push_(const Event &e);  // caller holds mutex_
  std::string file_path_(int which) const;
  bool start_file_(int which, uint32_t generation);
  const Reader *find_reader_(const std::string &id) const;
  Reader *find_reader_(const std::string &id);

  access_db::AccessDb *db_{nullptr};
#ifdef USE_ACCESS_SYSLOG
  access_syslog::AccessSyslog *syslog_{nullptr};
#endif
  mutable std::mutex mutex_;
  Event *ring_{nullptr};
  size_t head_{0};             // next slot to write
  size_t count_{0};            // events held
  uint32_t total_{0};          // events ever pushed (wraps)
  uint32_t flushed_total_{0};  // of those, written to flash
  bool file_ok_{false};
  int cur_{0};  // file being appended to
  uint32_t cur_gen_{0};
  size_t cur_records_{0};

  std::vector<Reader> readers_;
  uint32_t learn_until_{0};  // millis; 0 = off
  LearnView learn_{};
};

extern AccessLog *global_access_log;  // NOLINT

}  // namespace access_log
}  // namespace esphome
