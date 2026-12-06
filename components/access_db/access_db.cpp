#include "access_db.h"
#include "access_db_index.h"

#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/core/log.h"

#include <ArduinoJson.h>
#include <esp_littlefs.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <cinttypes>
#include <dirent.h>
#include <esp_random.h>
#include <lwip/inet.h>
#include <lwip/sockets.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <vector>

namespace esphome {
namespace access_db {

static const char *const TAG = "access_db";
static constexpr size_t STREAM_CHUNK_SIZE = 4096;
// Longest a PUT upload may take from its start, however many receive timeouts.
static constexpr uint32_t UPLOAD_DEADLINE_MS = 30000;
// After this long a busy flag with no finished upload is considered stuck.
static constexpr uint32_t UPLOAD_WATCHDOG_MS = 60000;

AccessDb *global_access_db = nullptr;  // NOLINT

static bool write_u16(FILE *f, uint16_t value) { return fwrite(&value, sizeof(value), 1, f) == 1; }

static bool write_string(FILE *f, const std::string &value) {
  if (value.size() > UINT16_MAX) {
    return false;
  }
  if (!write_u16(f, static_cast<uint16_t>(value.size()))) {
    return false;
  }
  return value.empty() || fwrite(value.data(), 1, value.size(), f) == value.size();
}

static bool read_u16(FILE *f, uint16_t &value) { return fread(&value, sizeof(value), 1, f) == 1; }

static bool read_string(FILE *f, std::string &value) {
  uint16_t len = 0;
  if (!read_u16(f, len)) {
    return false;
  }
  value.resize(len);
  if (len == 0) {
    return true;
  }
  return fread(&value[0], 1, len, f) == len;
}

float AccessDb::get_setup_priority() const { return setup_priority::WIFI - 1.0f; }

void AccessDb::setup() {
  global_access_db = this;
  this->db_path_ = this->mount_path_ + "/access.db";

  if (!this->mount_filesystem_()) {
    this->mark_failed();
    return;
  }
  this->check_factory_reset_();

  bool loaded;
  LoadedHeader header;
  {
    std::lock_guard<std::mutex> lock(this->db_mutex_);
    loaded = this->load_header_();
    header = this->header_;
  }
  if (loaded) {
    this->publish_healthy_(true);
    this->publish_status_("ready");
    if (this->version_sensor_ != nullptr) {
      this->version_sensor_->publish_state(header.version);
    }
    if (this->entry_count_sensor_ != nullptr) {
      this->entry_count_sensor_->publish_state(header.entry_count);
    }
  } else {
    this->publish_healthy_(false);
    this->publish_status_("idle");
  }

  auto *base = web_server_base::global_web_server_base;
  if (base == nullptr) {
    ESP_LOGE(TAG, "WebServerBase not found");
    this->mark_failed();
    return;
  }

  base->add_handler_without_auth(this);

  httpd_uri_t put_uri = {
      .uri = this->path_.c_str(),
      .method = HTTP_PUT,
      .handler = [](httpd_req_t *req) -> esp_err_t {
        if (global_access_db == nullptr) {
          httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, nullptr);
          return ESP_FAIL;
        }
        return global_access_db->handle_put_(req);
      },
      .user_ctx = nullptr,
  };

  auto *server = base->get_server();
  if (server != nullptr && server->get_server() != nullptr) {
    httpd_register_uri_handler(server->get_server(), &put_uri);
  }
}

void AccessDb::dump_config() {
  ESP_LOGCONFIG(TAG, "Access DB:");
  ESP_LOGCONFIG(TAG, "  Path: %s", this->path_.c_str());
  ESP_LOGCONFIG(TAG, "  Mount: %s", this->mount_path_.c_str());
  ESP_LOGCONFIG(TAG, "  Partition: %s", this->partition_label_.c_str());
  ESP_LOGCONFIG(TAG, "  Max body: %u bytes", static_cast<unsigned>(this->max_body_size_));
}

bool AccessDb::mount_filesystem_() {
  esp_vfs_littlefs_conf_t conf = {
      .base_path = this->mount_path_.c_str(),
      .partition_label = this->partition_label_.c_str(),
      .format_if_mount_failed = true,
      .dont_mount = false,
  };
  const esp_err_t ret = esp_vfs_littlefs_register(&conf);
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "LittleFS mount failed: %s", esp_err_to_name(ret));
    this->fs_mounted_ = false;
    return false;
  }
  this->fs_mounted_ = true;
  return true;
}

bool AccessDb::canHandle(web_server_idf::AsyncWebServerRequest *request) const {
  if (request->method() != HTTP_POST) {
    return false;
  }
  char url_buf[web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
  return request->url_to(url_buf) == this->path_;
}

void AccessDb::handleRequest(web_server_idf::AsyncWebServerRequest *request) { this->handle_raw_request_(*request); }

// ESPHome's web server reads a POST body that isn't a form before it calls
// handleRequest() and hands it over in chunks here, so the body has to be
// consumed in this method; httpd_req_recv() in handleRequest() finds nothing.
// Clients must send a non-form Content-Type such as application/json.
void AccessDb::handleBody(web_server_idf::AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                          size_t total) {
  this->on_body_(*request, data, len, index, total);
}

// The PUT route is registered with httpd directly, so ESPHome has not read its
// body; read it here in chunks and feed it through the same path.
// httpd_req_recv() returns HTTPD_SOCK_ERR_TIMEOUT for a stalled but live
// connection, so that is retried until UPLOAD_DEADLINE_MS after the start of
// the upload; 0 (closed by the peer) and every other negative value mean the
// socket is gone, and the handler returns ESP_FAIL so httpd closes it. A
// rejected or failed upload is answered at once and also closes the socket,
// since the unread rest of the body would corrupt a kept-alive connection.
esp_err_t AccessDb::handle_put_(httpd_req_t *req) {
  const size_t total = req->content_len;
  const uint32_t start = millis();
  auto buffer = std::make_unique<uint8_t[]>(STREAM_CHUNK_SIZE);
  size_t index = 0;
  if (total == 0) {
    this->on_body_(req, buffer.get(), 0, 0, 0);
  }
  while (index < total) {
    const int n =
        httpd_req_recv(req, reinterpret_cast<char *>(buffer.get()), std::min(total - index, STREAM_CHUNK_SIZE));
    if (n == HTTPD_SOCK_ERR_TIMEOUT) {
      if (millis() - start > UPLOAD_DEADLINE_MS) {
        this->abort_upload_("upload_timeout");
        httpd_resp_set_status(req, "408 Request Timeout");
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"ok\":false,\"error\":\"upload_timeout\"}", HTTPD_RESP_USE_STRLEN);
        return ESP_FAIL;
      }
      continue;
    }
    if (n <= 0) {
      this->abort_upload_("connection_lost");
      return ESP_FAIL;
    }
    this->on_body_(req, buffer.get(), n, index, total);
    index += n;
    if (this->body_state_ != BodyState::RECEIVING) {
      break;
    }
  }
  const bool complete = index >= total;
  this->handle_raw_request_(req);
  return complete ? ESP_OK : ESP_FAIL;
}

// Throws away a half-received upload (HTTP task): closes and removes the temp
// files, clears the busy flag and reports why in the status.
void AccessDb::abort_upload_(const char *detail) {
  if (this->body_file_ != nullptr) {
    fclose(this->body_file_);
    this->body_file_ = nullptr;
  }
  remove((this->mount_path_ + "/upload.json.tmp").c_str());
  remove((this->mount_path_ + "/access.db.tmp").c_str());
  this->body_state_ = BodyState::NONE;
  this->busy_ = false;
  this->publish_healthy_(this->index_loaded());
  this->publish_status_("error", detail);
}

// Main loop. An upload whose connection died inside ESPHome's body reader
// never reaches handleRequest, so nothing on the HTTP task clears busy_. After
// UPLOAD_WATCHDOG_MS the busy flag and status are reset here; the open temp
// file is closed by the next upload (on_body_, first chunk).
void AccessDb::loop() {
  if (!this->busy_ || millis() - this->upload_start_ms_ <= UPLOAD_WATCHDOG_MS) {
    return;
  }
  bool expected = true;
  if (this->busy_.compare_exchange_strong(expected, false)) {
    this->publish_healthy_(this->index_loaded());
    this->publish_status_("error", "upload_stalled");
  }
}

void AccessDb::on_body_(httpd_req_t *req, uint8_t *data, size_t len, size_t index, size_t total) {
  const std::string json_tmp = this->mount_path_ + "/upload.json.tmp";

  if (index == 0) {
    if (this->body_file_ != nullptr) {
      // A previous upload died mid-body (connection dropped); clean it up.
      fclose(this->body_file_);
      this->body_file_ = nullptr;
      remove(json_tmp.c_str());
      this->busy_ = false;
    }
    if (this->auth_ == nullptr || !this->auth_->validate_raw(req)) {
      this->body_state_ = BodyState::BAD_TOKEN;
    } else if (this->busy_) {
      this->body_state_ = BodyState::BUSY;
    } else if (total == 0 || total > this->max_body_size_) {
      this->body_state_ = BodyState::BAD_SIZE;
    } else {
      this->body_file_ = fopen(json_tmp.c_str(), "wb");
      if (this->body_file_ == nullptr) {
        ESP_LOGE(TAG, "Failed to open %s for writing", json_tmp.c_str());
        this->body_state_ = BodyState::STREAM_FAILED;
      } else {
        this->upload_start_ms_ = millis();
        this->busy_ = true;
        this->body_state_ = BodyState::RECEIVING;
        this->publish_status_("receiving");
      }
    }
  }

  if (this->body_state_ != BodyState::RECEIVING || this->body_file_ == nullptr) {
    return;
  }
  if (fwrite(data, 1, len, this->body_file_) != len) {
    fclose(this->body_file_);
    this->body_file_ = nullptr;
    remove(json_tmp.c_str());
    this->busy_ = false;
    this->body_state_ = BodyState::STREAM_FAILED;
    return;
  }
  if (index + len >= total) {
    fclose(this->body_file_);
    this->body_file_ = nullptr;
  }
}

void AccessDb::handle_raw_request_(httpd_req_t *req) {
  const BodyState state = this->body_state_;
  this->body_state_ = BodyState::NONE;

  const char *error = nullptr;
  switch (state) {
    case BodyState::RECEIVING:
      if (this->body_file_ != nullptr) {
        // The body never finished (see loop()); don't build from a partial file.
        this->abort_upload_("stream_failed");
        error = "stream_failed";
      }
      break;
    case BodyState::BAD_TOKEN:
      error = "invalid_token";
      break;
    case BodyState::BUSY:
      error = "busy";
      break;
    case BodyState::STREAM_FAILED:
      error = "stream_failed";
      break;
    case BodyState::BAD_SIZE:
      error = "payload_too_large";
      break;
    case BodyState::NONE:
      // No body was delivered (empty, or sent as a form).
      error = (this->auth_ == nullptr || !this->auth_->validate_raw(req)) ? "invalid_token" : "payload_too_large";
      break;
  }
  if (error != nullptr) {
    if (state == BodyState::STREAM_FAILED) {
      this->publish_status_("error", "stream_failed");
    }
    char response[64];
    snprintf(response, sizeof(response), "{\"ok\":false,\"error\":\"%s\"}", error);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, response, HTTPD_RESP_USE_STRLEN);
    return;
  }

  const std::string json_tmp = this->mount_path_ + "/upload.json.tmp";
  const std::string db_tmp = this->mount_path_ + "/access.db.tmp";

  this->publish_status_("building");
  std::string response_json;
  if (!this->build_index_from_json_file_(json_tmp, response_json)) {
    this->busy_ = false;
    remove(json_tmp.c_str());
    remove(db_tmp.c_str());
    this->publish_status_("error", "parse_failed");
    this->publish_healthy_(this->index_loaded());
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, "{\"ok\":false,\"error\":\"parse_failed\"}", HTTPD_RESP_USE_STRLEN);
    return;
  }

  remove(json_tmp.c_str());
  // rename() replaces the live database in one step (LittleFS); deleting it
  // first would lose the access list if the rename then failed. The lock keeps
  // lookups (main loop) from reading the file while it is swapped.
  bool renamed;
  bool loaded;
  LoadedHeader header;
  {
    std::lock_guard<std::mutex> lock(this->db_mutex_);
    renamed = rename(db_tmp.c_str(), this->db_path_.c_str()) == 0;
    if (renamed) {
      this->load_header_();
    }
    loaded = this->index_loaded_;
    header = this->header_;
  }
  if (!renamed) {
    remove(db_tmp.c_str());
    this->busy_ = false;
    this->publish_healthy_(loaded);
    this->publish_status_("error", "rename_failed");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, "{\"ok\":false,\"error\":\"rename_failed\"}", HTTPD_RESP_USE_STRLEN);
    return;
  }

  this->busy_ = false;
  this->publish_healthy_(loaded);
  this->publish_sync_time_();
  this->publish_status_("ready");
  {
    char when[24] = "";
    time_t now = time(nullptr);
    struct tm tm {};
    if (now >= 1600000000 && localtime_r(&now, &tm) != nullptr) {
      strftime(when, sizeof(when), "%m-%d %H:%M:%S", &tm);
    }
    char from[INET_ADDRSTRLEN + 8] = "";
    struct sockaddr_storage addr {};
    socklen_t len = sizeof(addr);
    if (getpeername(httpd_req_to_sockfd(req), reinterpret_cast<struct sockaddr *>(&addr), &len) == 0) {
#if LWIP_IPV6
      if (addr.ss_family == AF_INET6) {
        auto *a6 = reinterpret_cast<struct sockaddr_in6 *>(&addr);
        if (IN6_IS_ADDR_V4MAPPED(&a6->sin6_addr)) {
          inet_ntop(AF_INET, &a6->sin6_addr.un.u32_addr[3], from, sizeof(from));
        }
      }
#endif
      if (addr.ss_family == AF_INET) {
        inet_ntop(AF_INET, &reinterpret_cast<struct sockaddr_in *>(&addr)->sin_addr, from, sizeof(from));
      }
    }
    std::lock_guard<std::mutex> lock(this->info_mutex_);
    this->last_push_ = when;
    this->last_push_from_ = from;
  }
  for (auto &cb : this->loaded_callbacks_) {
    cb(header.version, header.entry_count);
  }

  if (this->version_sensor_ != nullptr) {
    this->version_sensor_->publish_state(header.version);
  }
  if (this->entry_count_sensor_ != nullptr) {
    this->entry_count_sensor_->publish_state(header.entry_count);
  }

  httpd_resp_set_type(req, "application/json");
  httpd_resp_send(req, response_json.c_str(), HTTPD_RESP_USE_STRLEN);
}

bool AccessDb::build_index_from_json_file_(const std::string &json_path, std::string &response_json) {
  FILE *json_file = fopen(json_path.c_str(), "rb");
  if (json_file == nullptr) {
    return false;
  }

  fseek(json_file, 0, SEEK_END);
  const long file_size = ftell(json_file);
  fseek(json_file, 0, SEEK_SET);
  if (file_size <= 0 || static_cast<size_t>(file_size) > this->max_body_size_) {
    fclose(json_file);
    return false;
  }

  std::string json(static_cast<size_t>(file_size), '\0');
  if (fread(&json[0], 1, file_size, json_file) != static_cast<size_t>(file_size)) {
    fclose(json_file);
    return false;
  }
  fclose(json_file);

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, json);
  json.clear();
  json.shrink_to_fit();
  if (err) {
    ESP_LOGE(TAG, "JSON parse failed: %s", err.c_str());
    return false;
  }

  if (!doc["version"].is<uint32_t>() && !doc["version"].is<int>()) {
    ESP_LOGE(TAG, "Missing version field");
    return false;
  }

  const uint32_t version = doc["version"].as<uint32_t>();
  JsonObject cards = doc["cards"].as<JsonObject>();
  if (cards.isNull()) {
    ESP_LOGE(TAG, "Missing cards object");
    return false;
  }

  struct PendingEntry {
    uint64_t rfid;
    std::string uid;
    std::string name;
    std::string nickname;
  };

  std::vector<PendingEntry> entries;
  entries.reserve(cards.size());

  for (JsonPair kv : cards) {
    PendingEntry entry;
    if (!access_db_parse_key(kv.key().c_str(), entry.rfid)) {
      ESP_LOGW(TAG, "Skipping card '%s': not a decimal number", kv.key().c_str());
      continue;
    }
    JsonObject card = kv.value().as<JsonObject>();
    if (card.isNull()) {
      continue;
    }
    if (card["uid"].is<const char *>()) {
      entry.uid = card["uid"].as<const char *>();
    }
    if (card["name"].is<const char *>()) {
      entry.name = card["name"].as<const char *>();
    }
    if (card["nickname"].is<const char *>()) {
      entry.nickname = card["nickname"].as<const char *>();
    }
    entries.push_back(std::move(entry));
  }

  std::stable_sort(entries.begin(), entries.end(),
                   [](const PendingEntry &a, const PendingEntry &b) { return a.rfid < b.rfid; });
  // Two keys that parse to the same number ("0123" and "123") would make a
  // lookup's answer depend on the search path; keep the first.
  auto dup = std::unique(entries.begin(), entries.end(),
                         [](const PendingEntry &a, const PendingEntry &b) { return a.rfid == b.rfid; });
  if (dup != entries.end()) {
    ESP_LOGW(TAG, "Dropping %u cards whose keys repeat an earlier one", static_cast<unsigned>(entries.end() - dup));
    entries.erase(dup, entries.end());
  }

  const std::string db_tmp = this->mount_path_ + "/access.db.tmp";
  remove(db_tmp.c_str());

  FILE *db_file = fopen(db_tmp.c_str(), "wb");
  if (db_file == nullptr) {
    return false;
  }

  if (fseek(db_file, sizeof(AccessDbFileHeader), SEEK_SET) != 0) {
    fclose(db_file);
    return false;
  }

  std::vector<IndexEntryV2> index;
  index.reserve(entries.size());

  for (const auto &entry : entries) {
    IndexEntryV2 idx{};
    idx.rfid = entry.rfid;
    idx.record_offset = static_cast<uint32_t>(ftell(db_file));
    index.push_back(idx);

    if (!write_string(db_file, entry.uid) || !write_string(db_file, entry.name) ||
        !write_string(db_file, entry.nickname)) {
      fclose(db_file);
      return false;
    }
  }

  AccessDbFileHeader header{};
  header.magic = ACCESS_DB_MAGIC_V2;
  header.version = version;
  header.entry_count = static_cast<uint32_t>(entries.size());
  header.index_offset = static_cast<uint32_t>(ftell(db_file));

  for (const auto &idx : index) {
    if (fwrite(&idx, sizeof(idx), 1, db_file) != 1) {
      fclose(db_file);
      return false;
    }
  }

  if (fseek(db_file, 0, SEEK_SET) != 0 || fwrite(&header, sizeof(header), 1, db_file) != 1) {
    fclose(db_file);
    return false;
  }

  fclose(db_file);

  char buf[96];
  snprintf(buf, sizeof(buf), "{\"ok\":true,\"version\":%" PRIu32 ",\"entries\":%u}", version,
           static_cast<unsigned>(entries.size()));
  response_json = buf;
  return true;
}

bool AccessDb::load_header_() {
  FILE *file = fopen(this->db_path_.c_str(), "rb");
  if (file == nullptr) {
    this->index_loaded_ = false;
    return false;
  }

  AccessDbFileHeader header{};
  if (fread(&header, sizeof(header), 1, file) != 1) {
    fclose(file);
    this->index_loaded_ = false;
    return false;
  }
  fclose(file);

  if (!access_db_magic_known(header.magic)) {
    this->index_loaded_ = false;
    return false;
  }
  if (header.magic == ACCESS_DB_MAGIC_V1) {
    ESP_LOGW(TAG, "Database is in the 32-bit key format; tags over 32 bits won't match until the next push");
  }

  this->header_.magic = header.magic;
  this->header_.version = header.version;
  this->header_.entry_count = header.entry_count;
  this->header_.index_offset = header.index_offset;
  this->index_loaded_ = true;
  return true;
}

AccessDbLookupResult AccessDb::lookup(const std::string &rfid_code, bool remember) {
  std::lock_guard<std::mutex> lock(this->db_mutex_);
  if (!this->index_loaded_) {
    return {};
  }
  uint64_t key = 0;
  if (!access_db_parse_key(rfid_code, key)) {
    ESP_LOGW(TAG, "Tag '%s' is not a decimal number; no match", rfid_code.c_str());
    return {};
  }
  AccessDbLookupResult result = this->lookup_loaded_(key);
  result.key = key;
  if (result.found && remember) {
    this->last_match_ = result;
  }
  return result;
}

AccessDbLookupResult AccessDb::lookup_by_uid(const std::string &uid, bool remember) {
  AccessDbLookupResult result;
  std::lock_guard<std::mutex> lock(this->db_mutex_);
  if (!this->index_loaded_ || uid.empty()) {
    return result;
  }

  FILE *file = fopen(this->db_path_.c_str(), "rb");
  if (file == nullptr) {
    return result;
  }

  for (uint32_t i = 0; i < this->header_.entry_count; i++) {
    uint64_t rfid = 0;
    uint32_t record_offset = 0;
    if (!access_db_read_entry(file, this->header_.magic, this->header_.index_offset, i, rfid, record_offset)) {
      continue;
    }

    AccessDbLookupResult candidate;
    if (!this->read_record_at_(file, record_offset, candidate)) {
      continue;
    }

    if (candidate.uid == uid) {
      candidate.found = true;
      candidate.key = rfid;
      if (remember) {
        this->last_match_ = candidate;
      }
      fclose(file);
      return candidate;
    }
  }

  fclose(file);
  return result;
}

bool AccessDb::read_record_at_(FILE *file, uint32_t record_offset, AccessDbLookupResult &result) const {
  if (fseek(file, static_cast<long>(record_offset), SEEK_SET) != 0) {
    return false;
  }
  return read_string(file, result.uid) && read_string(file, result.name) && read_string(file, result.nickname);
}

AccessDbLookupResult AccessDb::lookup_loaded_(uint64_t rfid) const {
  AccessDbLookupResult result;

  FILE *file = fopen(this->db_path_.c_str(), "rb");
  if (file == nullptr) {
    return result;
  }

  AccessDbFileHeader header{};
  header.magic = this->header_.magic;
  header.version = this->header_.version;
  header.entry_count = this->header_.entry_count;
  header.index_offset = this->header_.index_offset;
  uint32_t record_offset = 0;
  if (access_db_find(file, header, rfid, record_offset)) {
    if (this->read_record_at_(file, record_offset, result)) {
      result.found = true;
    } else {
      result = {};
    }
  }

  fclose(file);
  return result;
}

AccessDbInfo AccessDb::get_info() const {
  AccessDbInfo info;
  {
    std::lock_guard<std::mutex> lock(this->db_mutex_);
    info.loaded = this->index_loaded_;
    info.version = this->header_.version;
    info.count = this->header_.entry_count;
  }
  std::lock_guard<std::mutex> lock(this->info_mutex_);
  info.status = this->busy_ ? "receiving" : this->status_;
  info.last_push = this->last_push_;
  info.last_push_from = this->last_push_from_;
  return info;
}

// A factory reset clears the preferences (NVS) but not this partition. A
// random id kept in both tells them apart: the file without the preference
// means the device was reset, so the card list and the event log go too,
// whichever way the reset was done.
void AccessDb::check_factory_reset_() {
  const std::string id_path = this->mount_path_ + "/nvs-id";
  auto pref = global_preferences->make_preference<uint32_t>(fnv1_hash("access_db_nvs_id"), true);
  uint32_t nvs_id = 0;
  uint32_t file_id = 0;
  const bool have_pref = pref.load(&nvs_id) && nvs_id != 0;
  bool have_file = false;
  if (FILE *f = fopen(id_path.c_str(), "rb")) {
    have_file = fread(&file_id, sizeof(file_id), 1, f) == 1;
    fclose(f);
  }
  if (have_pref && have_file && nvs_id == file_id) {
    return;
  }
  if (have_file && !have_pref) {
    ESP_LOGW(TAG, "Factory reset: erasing the card list and the event log");
    if (DIR *dir = opendir(this->mount_path_.c_str())) {
      while (struct dirent *entry = readdir(dir)) {
        if (entry->d_type == DT_REG) {
          remove((this->mount_path_ + "/" + entry->d_name).c_str());
        }
      }
      closedir(dir);
    }
  }
  if (!have_pref) {
    nvs_id = esp_random() | 1;
    pref.save(&nvs_id);
    global_preferences->sync();
  }
  if (FILE *f = fopen(id_path.c_str(), "wb")) {
    fwrite(&nvs_id, sizeof(nvs_id), 1, f);
    fclose(f);
  }
}

void AccessDb::erase() {
  std::lock_guard<std::mutex> lock(this->db_mutex_);
  remove(this->db_path_.c_str());
  this->index_loaded_ = false;
  this->header_ = {};
}

void AccessDb::publish_status_(const std::string &status, const std::string &error) {
  {
    std::lock_guard<std::mutex> lock(this->info_mutex_);
    this->status_ = error.empty() ? status : status + ": " + error;
  }
  if (this->status_text_sensor_ != nullptr) {
    this->status_text_sensor_->publish_state(status);
  }
  if (this->last_error_text_sensor_ != nullptr) {
    this->last_error_text_sensor_->publish_state(error);
  }
}

void AccessDb::publish_healthy_(bool healthy) {
  if (this->healthy_binary_sensor_ != nullptr) {
    this->healthy_binary_sensor_->publish_state(healthy);
  }
}

void AccessDb::publish_sync_time_() {
  if (this->last_sync_text_sensor_ == nullptr) {
    return;
  }
  char buf[32];
  time_t now = time(nullptr);
  struct tm timeinfo {};
  if (localtime_r(&now, &timeinfo) != nullptr) {
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &timeinfo);
    this->last_sync_text_sensor_->publish_state(buf);
  }
}

}  // namespace access_db
}  // namespace esphome
