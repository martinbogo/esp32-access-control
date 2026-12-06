#pragma once

#include "esphome/core/component.h"
#include "esphome/components/push_auth/push_auth.h"
#include "esphome/components/web_server_idf/web_server_idf.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include <esp_http_server.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace esphome {
namespace access_db {

// The last successful push, for the admin panel. Kept in memory only.
struct AccessDbPush {
  std::string when;  // "MM-DD HH:MM:SS", empty if the clock wasn't set
  std::string from;  // the client's IPv4 address
};

struct AccessDbLookupResult {
  bool found{false};
  std::string uid;
  std::string name;
  std::string nickname;
  uint64_t key{0};  // the card-list key the code parsed to
};

class AccessDb : public web_server_idf::AsyncWebHandler, public Component {
 public:
  AccessDb() = default;

  void set_auth(push_auth::PushAuth *auth) { this->auth_ = auth; }
  void set_path(const std::string &path) { this->path_ = path; }
  void set_max_body_size(size_t size) { this->max_body_size_ = size; }
  void set_partition_label(const std::string &label) { this->partition_label_ = label; }
  void set_mount_path(const std::string &path) { this->mount_path_ = path; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override;

  // remember: keep a match for get_last_match() (a grant); the admin
  // panel's look-up passes false.
  AccessDbLookupResult lookup(const std::string &rfid_code, bool remember = true);
  AccessDbLookupResult lookup_by_uid(const std::string &uid, bool remember = true);
  // A copy: the stored match is replaced by lookups on other tasks.
  AccessDbLookupResult get_last_match() const {
    std::lock_guard<std::mutex> lock(this->db_mutex_);
    return this->last_match_;
  }
  bool fs_mounted() const { return this->fs_mounted_; }
  const std::string &mount_path() const { return this->mount_path_; }
  AccessDbPush get_last_push() const;  // any thread
  // Called on the HTTP task after a pushed list is loaded: version, count.
  void add_on_loaded_callback(std::function<void(uint32_t, uint32_t)> cb) {
    this->loaded_callbacks_.push_back(std::move(cb));
  }
  bool index_loaded() const {
    std::lock_guard<std::mutex> lock(this->db_mutex_);
    return this->index_loaded_;
  }

  void set_version_sensor(sensor::Sensor *sensor) { this->version_sensor_ = sensor; }
  void set_entry_count_sensor(sensor::Sensor *sensor) { this->entry_count_sensor_ = sensor; }
  void set_status_text_sensor(text_sensor::TextSensor *sensor) { this->status_text_sensor_ = sensor; }
  void set_last_sync_text_sensor(text_sensor::TextSensor *sensor) { this->last_sync_text_sensor_ = sensor; }
  void set_last_error_text_sensor(text_sensor::TextSensor *sensor) { this->last_error_text_sensor_ = sensor; }
  void set_healthy_binary_sensor(binary_sensor::BinarySensor *sensor) { this->healthy_binary_sensor_ = sensor; }

  bool canHandle(web_server_idf::AsyncWebServerRequest *request) const override;
  void handleRequest(web_server_idf::AsyncWebServerRequest *request) override;
  void handleBody(web_server_idf::AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                  size_t total) override;
  esp_err_t handle_put_(httpd_req_t *req);
  void loop() override;
  void handle_raw_request_(httpd_req_t *req);
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  void abort_upload_(const char *detail);
  void on_body_(httpd_req_t *req, uint8_t *data, size_t len, size_t index, size_t total);
  bool mount_filesystem_();
  void check_factory_reset_();
  void record_push_(httpd_req_t *req);
  void publish_status_(const std::string &status, const std::string &error = "");
  void publish_healthy_(bool healthy);
  void publish_sync_time_();
  bool build_index_from_json_file_(const std::string &json_path, std::string &response_json);
  bool load_header_();  // caller holds db_mutex_
  AccessDbLookupResult lookup_loaded_(uint64_t rfid) const;
  bool read_record_at_(FILE *file, uint32_t record_offset, AccessDbLookupResult &result) const;

  push_auth::PushAuth *auth_{nullptr};
  std::string path_{"/access-db"};
  std::string mount_path_{"/storage"};
  std::string partition_label_{"storage"};
  size_t max_body_size_{131072};
  bool fs_mounted_{false};
  // Threads: the main loop (lookup on a tag, setup) and the HTTP server task
  // (uploads, lookup_by_uid for the unlock endpoint). db_mutex_ guards
  // header_, index_loaded_, last_match_ and every read of or swap of the
  // database file; it is never held across network or HTTP calls. The upload
  // state below (busy_, body_*) is only touched on the HTTP server task, which
  // runs one request at a time.
  mutable std::mutex db_mutex_;
  std::atomic<bool> busy_{false};  // also read by loop()
  std::atomic<uint32_t> upload_start_ms_{0};
  enum class BodyState { NONE, RECEIVING, BAD_TOKEN, BUSY, BAD_SIZE, STREAM_FAILED };
  BodyState body_state_{BodyState::NONE};
  FILE *body_file_{nullptr};

  struct LoadedHeader {
    uint32_t magic{0};
    uint32_t version{0};
    uint32_t entry_count{0};
    uint32_t index_offset{0};
  };
  LoadedHeader header_{};
  bool index_loaded_{false};
  std::string db_path_;
  AccessDbLookupResult last_match_{};
  mutable std::mutex info_mutex_;  // guards last_push_
  AccessDbPush last_push_;
  // Added at setup, before any push can arrive.
  std::vector<std::function<void(uint32_t, uint32_t)>> loaded_callbacks_;

  sensor::Sensor *version_sensor_{nullptr};
  sensor::Sensor *entry_count_sensor_{nullptr};
  text_sensor::TextSensor *status_text_sensor_{nullptr};
  text_sensor::TextSensor *last_sync_text_sensor_{nullptr};
  text_sensor::TextSensor *last_error_text_sensor_{nullptr};
  binary_sensor::BinarySensor *healthy_binary_sensor_{nullptr};
};

extern AccessDb *global_access_db;  // NOLINT

}  // namespace access_db
}  // namespace esphome
