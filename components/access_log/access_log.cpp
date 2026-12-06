#include "access_log.h"

#include "esphome/components/access_db/access_db_index.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <esp_heap_caps.h>

#include <cinttypes>
#include <cstdio>
#include <ctime>

namespace esphome {
namespace access_log {

static const char *const TAG = "access_log";
static constexpr uint32_t FILE_MAGIC = 0x474F4C41;  // "ALOG"
static constexpr uint32_t FILE_VERSION = 2;
// Two files, appended to in turn: LittleFS rewrites everything after a write
// in the middle of a file, but an append only touches the last block. When
// the current file is full the older one is replaced, so the flash holds
// the last 250 to 500 events.
static constexpr size_t FILE_RECORDS = LOG_CAPACITY / 2;
static constexpr uint32_t LEARN_MS = 30000;
static constexpr uint32_t FRAME_MATCH_MS = 1000;  // a tag follows its frame within this

struct FileHeader {
  uint32_t magic;
  uint32_t version;
  uint32_t record_size;
  uint32_t generation;  // higher is newer
};

AccessLog *global_access_log = nullptr;  // NOLINT

static bool clock_valid(time_t t) { return t >= 1600000000; }

static std::string to_hex(uint64_t v) {
  char buf[20];
  snprintf(buf, sizeof(buf), "0x%" PRIx64, v);
  return buf;
}

std::string AccessLog::format_time(const Event &e, bool full) {
  char buf[32];
  if (e.flags & FLAG_UPTIME) {
    snprintf(buf, sizeof(buf), "boot+%02" PRIu32 ":%02" PRIu32 ":%02" PRIu32, e.time / 3600, (e.time / 60) % 60,
             e.time % 60);
    return buf;
  }
  time_t t = e.time;
  struct tm tm {};
  localtime_r(&t, &tm);
  strftime(buf, sizeof(buf), full ? "%Y-%m-%d %H:%M:%S" : "%m-%d %H:%M:%S", &tm);
  return buf;
}

std::string AccessLog::display_name(const std::string &uid, const std::string &name, const std::string &nickname) {
  const std::string &shown = !nickname.empty() ? nickname : name;
  if (uid.empty()) {
    return shown;
  }
  return shown.empty() ? uid : uid + " (" + shown + ")";
}

void AccessLog::setup() {
  global_access_log = this;
  void *mem = heap_caps_calloc(LOG_CAPACITY, sizeof(Event), MALLOC_CAP_SPIRAM);
  if (mem == nullptr) {
    mem = calloc(LOG_CAPACITY, sizeof(Event));
  }
  this->ring_ = static_cast<Event *>(mem);
  if (this->ring_ == nullptr) {
    ESP_LOGE(TAG, "No memory for the event log");
    this->mark_failed();
    return;
  }
  this->open_file_();
  if (this->db_ != nullptr) {
    this->db_->add_on_loaded_callback([this](uint32_t version, uint32_t count) {
      this->log(EventKind::SYSTEM,
                "card list v" + std::to_string(version) + " loaded, " + std::to_string(count) + " cards");
    });
  }
  this->log(EventKind::SYSTEM, "started");
}

std::string AccessLog::file_path_(int which) const {
  return this->db_->mount_path() + (which == 0 ? "/events0.bin" : "/events1.bin");
}

// Header and record count of one log file; false if missing or not ours.
static bool read_header(const std::string &path, FileHeader &h, size_t &records) {
  FILE *f = fopen(path.c_str(), "rb");
  if (f == nullptr) {
    return false;
  }
  bool ok = fread(&h, sizeof(h), 1, f) == 1 && h.magic == FILE_MAGIC && h.version == FILE_VERSION &&
            h.record_size == sizeof(Event);
  if (ok) {
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    records = size > (long) sizeof(h) ? (size - sizeof(h)) / sizeof(Event) : 0;
  }
  fclose(f);
  return ok;
}

void AccessLog::push_(const Event &e) {
  this->ring_[this->head_] = e;
  this->head_ = (this->head_ + 1) % LOG_CAPACITY;
  if (this->count_ < LOG_CAPACITY) {
    this->count_++;
  }
  this->total_++;
}

bool AccessLog::start_file_(int which, uint32_t generation) {
  FILE *f = fopen(this->file_path_(which).c_str(), "wb");
  if (f == nullptr) {
    return false;
  }
  FileHeader h{FILE_MAGIC, FILE_VERSION, sizeof(Event), generation};
  const bool ok = fwrite(&h, sizeof(h), 1, f) == 1;
  fclose(f);
  this->cur_ = which;
  this->cur_gen_ = generation;
  this->cur_records_ = 0;
  return ok;
}

void AccessLog::open_file_() {
  if (this->db_ == nullptr || !this->db_->fs_mounted()) {
    ESP_LOGW(TAG, "No filesystem; the log is kept in memory only");
    return;
  }
  remove((this->db_->mount_path() + "/events.bin").c_str());  // the old single-file format
  FileHeader h[2]{};
  size_t records[2]{};
  bool ok[2];
  for (int i = 0; i < 2; i++) {
    ok[i] = read_header(this->file_path_(i), h[i], records[i]);
    if (!ok[i]) {
      remove(this->file_path_(i).c_str());
    }
  }
  if (!ok[0] && !ok[1]) {
    this->file_ok_ = this->start_file_(0, 1);
    return;
  }
  // Older file first, so the ring ends with the newest events.
  int order[2] = {0, 1};
  if (ok[0] && ok[1] && h[0].generation > h[1].generation) {
    order[0] = 1;
    order[1] = 0;
  }
  int newest = -1;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    for (int i : order) {
      if (!ok[i]) {
        continue;
      }
      newest = i;
      FILE *f = fopen(this->file_path_(i).c_str(), "rb");
      if (f == nullptr) {
        continue;
      }
      fseek(f, sizeof(FileHeader), SEEK_SET);
      Event e;
      for (size_t n = 0; n < records[i] && fread(&e, sizeof(e), 1, f) == 1; n++) {
        this->push_(e);
      }
      fclose(f);
    }
    this->flushed_total_ = this->total_;
  }
  this->cur_ = newest;
  this->cur_gen_ = h[newest].generation;
  this->cur_records_ = records[newest];
  this->file_ok_ = true;
  ESP_LOGD(TAG, "Loaded %u events", (unsigned) this->count_);
}

void AccessLog::flush_() {
  Event pending[16];
  size_t n;
  uint32_t lost = 0;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    uint32_t unflushed = this->total_ - this->flushed_total_;
    if (unflushed == 0) {
      return;
    }
    if (unflushed > LOG_CAPACITY) {
      lost = unflushed - LOG_CAPACITY;  // overwritten in the ring before they were written
      unflushed = LOG_CAPACITY;
    }
    n = unflushed < 16 ? unflushed : 16;
    const size_t first = (this->head_ + LOG_CAPACITY - unflushed) % LOG_CAPACITY;
    for (size_t i = 0; i < n; i++) {
      pending[i] = this->ring_[(first + i) % LOG_CAPACITY];
    }
  }
  size_t written = 0;
  while (written < n) {
    if (this->cur_records_ >= FILE_RECORDS && !this->start_file_(1 - this->cur_, this->cur_gen_ + 1)) {
      break;
    }
    FILE *f = fopen(this->file_path_(this->cur_).c_str(), "ab");
    if (f == nullptr) {
      break;
    }
    while (written < n && this->cur_records_ < FILE_RECORDS) {
      if (fwrite(&pending[written], sizeof(Event), 1, f) != 1) {
        break;
      }
      written++;
      this->cur_records_++;
    }
    fclose(f);
    if (this->cur_records_ < FILE_RECORDS && written < n) {
      break;  // a write failed
    }
  }
  std::lock_guard<std::mutex> lock(this->mutex_);
  if (written == 0) {
    ESP_LOGW(TAG, "Can't write the event log");
    this->file_ok_ = false;
    return;
  }
  this->flushed_total_ += lost + written;
}

void AccessLog::loop() {
  if (this->file_ok_) {
    this->flush_();
  }
  if (this->learn_until_ != 0 && (int32_t) (millis() - this->learn_until_) >= 0) {
    std::lock_guard<std::mutex> lock(this->mutex_);
    this->learn_until_ = 0;
    this->learn_.active = false;
  }
}

void AccessLog::dump_config() {
  ESP_LOGCONFIG(TAG, "Access log:");
  ESP_LOGCONFIG(TAG, "  Capacity: %u events", (unsigned) LOG_CAPACITY);
  ESP_LOGCONFIG(TAG, "  Files: %s", this->file_ok_ ? "events0.bin, events1.bin" : "none (memory only)");
  ESP_LOGCONFIG(TAG, "  Readers: %u", (unsigned) this->readers_.size());
}

void AccessLog::log(EventKind kind, const std::string &text, const std::string &who, const std::string &reader,
                    bool has_card, uint64_t card) {
  time_t now = ::time(nullptr);
  const bool uptime = !clock_valid(now);
  const uint32_t t = uptime ? millis() / 1000 : (uint32_t) now;
  Event e = make_event(kind, t, uptime, reader, has_card, card, who, text);
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->ring_ == nullptr) {
      return;
    }
    this->push_(e);
  }
#ifdef USE_ACCESS_SYSLOG
  if (this->syslog_ != nullptr) {
    std::string line = std::string(kind_name(e.kind)) + ": " + text;
    if (!who.empty()) {
      line += ", " + who;
    }
    if (!reader.empty()) {
      line += ", reader " + reader;
    }
    if (has_card) {
      line += ", card " + std::to_string(card);
    }
    this->syslog_->send_message(line);
  }
#endif
}

const AccessLog::Reader *AccessLog::find_reader_(const std::string &id) const {
  for (const auto &r : this->readers_) {
    if (r.view.id == id) {
      return &r;
    }
  }
  return nullptr;
}

AccessLog::Reader *AccessLog::find_reader_(const std::string &id) {
  for (auto &r : this->readers_) {
    if (r.view.id == id) {
      return &r;
    }
  }
  return nullptr;
}

void AccessLog::register_reader(const std::string &id, const std::string &port, const std::string &name,
                                const std::string &type, bool led_inverted, bool beep_inverted,
                                std::function<void()> beep, std::function<void()> led) {
  std::lock_guard<std::mutex> lock(this->mutex_);
  if (this->find_reader_(id) != nullptr) {
    return;
  }
  Reader r;
  r.view.id = id;
  r.view.port = port;
  r.view.name = name;
  r.view.type = type;
  r.view.led_inverted = led_inverted;
  r.view.beep_inverted = beep_inverted;
  r.beep = std::move(beep);
  r.led = std::move(led);
  this->readers_.push_back(std::move(r));
}

void AccessLog::note_frame(const std::string &reader_id, int bits, uint64_t value) {
  std::lock_guard<std::mutex> lock(this->mutex_);
  Reader *r = this->find_reader_(reader_id);
  if (r == nullptr) {
    return;
  }
  r->frame_ms = millis();
  r->frame_bits = bits;
  r->frame_has_value = bits <= 64;
  r->frame_value = value;
  r->frame_hex = to_hex(value);
}

void AccessLog::note_frame_bits(const std::string &reader_id, const std::string &bits) {
  static const char *const DIGITS = "0123456789abcdef";
  std::string hex = "0x";
  for (size_t i = 0; i < bits.size(); i += 4) {
    uint8_t nibble = 0;
    for (size_t b = 0; b < 4; b++) {
      nibble <<= 1;
      if (i + b < bits.size() && bits[i + b] == '1') {
        nibble |= 1;
      }
    }
    hex.push_back(DIGITS[nibble]);
  }
  std::lock_guard<std::mutex> lock(this->mutex_);
  Reader *r = this->find_reader_(reader_id);
  if (r == nullptr) {
    return;
  }
  r->frame_ms = millis();
  r->frame_bits = (int) bits.size();
  r->frame_has_value = false;
  r->frame_hex = hex;
}

void AccessLog::card(const std::string &reader_id, const std::string &code, bool granted, const std::string &uid,
                     const std::string &name, const std::string &nickname) {
  uint64_t key = 0;
  const bool has_key = access_db::access_db_parse_key(code, key);
  const std::string who = display_name(uid, name, nickname);
  std::string reader_label = reader_id;
  {
    std::lock_guard<std::mutex> lock(this->mutex_);
    Reader *r = this->find_reader_(reader_id);
    if (r != nullptr) {
      reader_label = r->view.port + " " + r->view.name;
      r->view.has_last = true;
      r->view.last_key = code;
      time_t now = ::time(nullptr);
      Event stamp = make_event(EventKind::SYSTEM, clock_valid(now) ? (uint32_t) now : millis() / 1000,
                               !clock_valid(now), "", false, 0, "", "");
      r->view.last_time = format_time(stamp, false);
      r->view.last_granted = granted;
    }
    if (this->learn_until_ != 0) {
      LearnView &l = this->learn_;
      l.done = true;
      l.active = false;
      this->learn_until_ = 0;
      l.reader = r != nullptr ? r->view.port + " " + r->view.name : reader_id;
      l.type = r != nullptr ? r->view.type : "";
      l.bits = 0;
      l.hex.clear();
      l.h10301.clear();
      if (r != nullptr && millis() - r->frame_ms < FRAME_MATCH_MS) {
        l.bits = r->frame_bits;
        l.hex = r->frame_hex;
        if (r->frame_has_value && r->frame_bits == 26) {
          H10301 h = h10301_decode(r->frame_value);
          l.h10301 = "facility " + std::to_string(h.facility) + ", card " + std::to_string(h.card) + ", parity " +
                     (h.parity_ok ? "ok" : "bad");
        }
      }
      l.key = code;
      l.in_list = granted;
      l.who = who;
    }
  }
  if (granted) {
    this->log(EventKind::GRANTED, "granted", who, reader_label, has_key, key);
  } else {
    this->log(EventKind::DENIED, "denied: unknown card", "", reader_label, has_key, key);
  }
}

void AccessLog::beep_all() {
  for (auto &r : this->readers_) {
    if (r.beep) {
      r.beep();
    }
  }
}

bool AccessLog::test_beep(size_t index) {
  if (index >= this->readers_.size() || !this->readers_[index].beep) {
    return false;
  }
  this->readers_[index].beep();
  return true;
}

bool AccessLog::test_led(size_t index) {
  if (index >= this->readers_.size() || !this->readers_[index].led) {
    return false;
  }
  this->readers_[index].led();
  return true;
}

void AccessLog::start_learn() {
  std::lock_guard<std::mutex> lock(this->mutex_);
  this->learn_ = LearnView{};
  this->learn_.active = true;
  this->learn_until_ = millis() + LEARN_MS;
  if (this->learn_until_ == 0) {
    this->learn_until_ = 1;
  }
}

LearnView AccessLog::get_learn() const {
  std::lock_guard<std::mutex> lock(this->mutex_);
  LearnView v = this->learn_;
  if (this->learn_until_ != 0) {
    v.active = true;
    v.remaining_s = (this->learn_until_ - millis() + 999) / 1000;
  }
  return v;
}

std::vector<ReaderView> AccessLog::get_readers() const {
  std::lock_guard<std::mutex> lock(this->mutex_);
  std::vector<ReaderView> out;
  for (const auto &r : this->readers_) {
    out.push_back(r.view);
  }
  return out;
}

size_t AccessLog::event_count() const {
  std::lock_guard<std::mutex> lock(this->mutex_);
  return this->count_;
}

std::vector<Event> AccessLog::get_events(size_t offset, size_t max, uint8_t kinds) const {
  std::vector<Event> out;
  std::lock_guard<std::mutex> lock(this->mutex_);
  if (this->ring_ == nullptr) {
    return out;
  }
  size_t skipped = 0;
  for (size_t i = 0; i < this->count_ && out.size() < max; i++) {
    const Event &e = this->ring_[(this->head_ + LOG_CAPACITY - 1 - i) % LOG_CAPACITY];
    if (kinds != 0 && !(kinds & (1u << e.kind))) {
      continue;
    }
    if (skipped < offset) {
      skipped++;
      continue;
    }
    out.push_back(e);
  }
  return out;
}

void AccessLog::erase() {
  std::lock_guard<std::mutex> lock(this->mutex_);
  if (this->ring_ != nullptr) {
    memset(this->ring_, 0, LOG_CAPACITY * sizeof(Event));
  }
  this->head_ = this->count_ = 0;
  this->total_ = this->flushed_total_ = 0;
  if (this->db_ != nullptr && this->db_->fs_mounted()) {
    remove(this->file_path_(0).c_str());
    remove(this->file_path_(1).c_str());
  }
  this->file_ok_ = false;
}

}  // namespace access_log
}  // namespace esphome
