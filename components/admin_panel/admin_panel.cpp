#include "admin_panel.h"
#include "admin_page.h"

#include "esphome/components/network/util.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/version.h"

#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_sntp.h>
#include <esp_system.h>

#include <cinttypes>
#include <cstring>
#include <ctime>

namespace esphome {
namespace admin_panel {

static const char *const TAG = "admin_panel";
static const char *const PAGE_PATH = "/admin";
static const char *const API_PREFIX = "/admin/api/";
static constexpr size_t BODY_MAX = 2048;
static constexpr size_t LOG_PAGE = 100;
static constexpr uint32_t WIFI_FALLBACK_MS = 60 * 1000;

struct StoredNtp {
  char server[NTP_MAX + 1];
};

static bool clock_valid() { return ::time(nullptr) >= 1600000000; }

static std::string time_string(time_t t, const char *fmt) {
  struct tm tm {};
  localtime_r(&t, &tm);
  char buf[40];
  strftime(buf, sizeof(buf), fmt, &tm);
  return buf;
}

static const char *reset_reason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
      return "power on";
    case ESP_RST_EXT:
      return "reset pin";
    case ESP_RST_SW:
      return "restart";
    case ESP_RST_PANIC:
      return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
      return "watchdog";
    case ESP_RST_DEEPSLEEP:
      return "deep sleep";
    case ESP_RST_BROWNOUT:
      return "brownout";
    case ESP_RST_USB:
      return "USB";
    default:
      return "unknown";
  }
}

// The value of ?name=... in the request's query string, or "".
static std::string query_arg(web_server_idf::AsyncWebServerRequest *request, const char *name) {
  return request->hasArg(name) ? request->arg(name) : std::string();
}

void AdminPanel::setup() {
  this->ntp_pref_ = global_preferences->make_preference<StoredNtp>(fnv1_hash("admin_panel_ntp"), true);
  StoredNtp stored{};
  if (this->ntp_pref_.load(&stored)) {
    stored.server[NTP_MAX] = '\0';
    strncpy(this->ntp_, stored.server, NTP_MAX);
  }
  if (this->ntp_[0] == '\0') {
    strncpy(this->ntp_, this->default_ntp_.c_str(), NTP_MAX);
  }
  // After the sntp component has set its own servers.
  this->set_timeout("ntp", 2000, [this]() { this->apply_ntp_(); });
  this->admin_->set_panel_present(true);
  this->admin_->add_on_change_callback([this](const std::string &user) {
    this->log_->log(access_log::EventKind::SYSTEM, "web login changed", "web: " + user);
  });
  web_server_base::global_web_server_base->add_handler(this);
}

void AdminPanel::dump_config() {
  ESP_LOGCONFIG(TAG, "Admin panel:");
  ESP_LOGCONFIG(TAG, "  Path: %s", PAGE_PATH);
  ESP_LOGCONFIG(TAG, "  NTP server: %s", this->ntp_);
}

void AdminPanel::apply_ntp_() {
  if (this->ntp_[0] == '\0') {
    return;
  }
  esp_sntp_setservername(0, this->ntp_);
  if (esp_sntp_enabled()) {
    esp_sntp_restart();
  }
}

bool AdminPanel::canHandle(web_server_idf::AsyncWebServerRequest *request) const {
  if (this->admin_->using_default()) {
    return false;  // web_admin's set-password page has these
  }
  char url_buf[web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
  const StringRef url_ref = request->url_to(url_buf);
  const std::string url(url_ref.c_str(), url_ref.size());
  if (url == PAGE_PATH) {
    return request->method() == HTTP_GET;
  }
  return url.rfind(API_PREFIX, 0) == 0 && (request->method() == HTTP_GET || request->method() == HTTP_POST);
}

void AdminPanel::handleBody(web_server_idf::AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                            size_t total) {
  if (index == 0) {
    this->body_.clear();
    this->body_too_big_ = total > BODY_MAX;
  }
  if (!this->body_too_big_ && this->body_.size() + len <= BODY_MAX) {
    this->body_.append(reinterpret_cast<const char *>(data), len);
  } else {
    this->body_too_big_ = true;
  }
}

void AdminPanel::handleRequest(web_server_idf::AsyncWebServerRequest *request) {
  char url_buf[web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
  const StringRef url_ref = request->url_to(url_buf);
  const std::string url(url_ref.c_str(), url_ref.size());

  if (request->method() == HTTP_GET) {
    if (url == PAGE_PATH) {
      this->send_page_(request);
    } else if (url == "/admin/api/status") {
      this->get_status_(request);
    } else if (url == "/admin/api/log") {
      this->get_log_(request, false);
    } else if (url == "/admin/api/log.csv") {
      this->get_log_(request, true);
    } else if (url == "/admin/api/learn") {
      this->get_learn_(request);
    } else {
      this->send_error_(request, 404, "Not found.");
    }
    return;
  }

  // POST: a JSON body only. A browser can't send that cross-site without
  // asking first, and a plain form post can't set it.
  std::string body;
  body.swap(this->body_);
  const bool too_big = this->body_too_big_;
  this->body_too_big_ = false;
  const auto type = request->get_header("Content-Type");
  if (!type.has_value() || type->rfind("application/json", 0) != 0) {
    this->send_error_(request, 415, "Send JSON.");
    return;
  }
  if (too_big) {
    this->send_error_(request, 413, "Too big.");
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body.empty() ? std::string("{}") : body) != DeserializationError::Ok ||
      !doc.is<JsonObject>()) {
    this->send_error_(request, 400, "Bad JSON.");
    return;
  }
  this->post_(request, url.substr(strlen(API_PREFIX)), doc.as<JsonObject>());
}

std::string AdminPanel::who_() const { return "web: " + this->admin_->username(); }

void AdminPanel::send_page_(web_server_idf::AsyncWebServerRequest *request) {
  auto *response = request->beginResponse(200, "text/html", ADMIN_PAGE_GZ, sizeof(ADMIN_PAGE_GZ));
  response->addHeader("Content-Encoding", "gzip");
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void AdminPanel::send_doc_(web_server_idf::AsyncWebServerRequest *request, JsonDocument &doc) {
  std::string out;
  serializeJson(doc, out);
  auto *response = request->beginResponse(200, "application/json", out);
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void AdminPanel::send_ok_(web_server_idf::AsyncWebServerRequest *request) {
  auto *response = request->beginResponse(200, "application/json", std::string("{\"ok\":true}"));
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void AdminPanel::send_error_(web_server_idf::AsyncWebServerRequest *request, int code, const char *error) {
  JsonDocument doc;
  doc["ok"] = false;
  doc["error"] = error;
  std::string out;
  serializeJson(doc, out);
  auto *response = request->beginResponse(code, "application/json", out);
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

static void add_event(JsonArray arr, const access_log::Event &e, bool full) {
  JsonObject o = arr.add<JsonObject>();
  o["time"] = access_log::AccessLog::format_time(e, full);
  o["kind"] = access_log::kind_name(e.kind);
  o["reader"] = e.reader;
  if (e.flags & access_log::FLAG_HAS_CARD) {
    o["card"] = std::to_string(static_cast<unsigned long long>(e.card));
  }
  o["who"] = e.who;
  o["text"] = e.text;
}

void AdminPanel::get_status_(web_server_idf::AsyncWebServerRequest *request) {
  JsonDocument doc;
  doc["ok"] = true;

  // Header
  doc["name"] = this->site_->get_name();
  doc["host"] = App.get_name().c_str();
  std::string ip;
  if (wifi::global_wifi_component != nullptr) {
    for (auto &addr : wifi::global_wifi_component->get_ip_addresses()) {
      if (addr.is_set() && addr.is_ip4()) {
        char buf[network::IP_ADDRESS_BUFFER_SIZE];
        ip = addr.str_to(buf);
        break;
      }
    }
  }
  doc["ip"] = ip;
  doc["uptime"] = millis() / 1000;
#ifdef ESPHOME_PROJECT_VERSION
  doc["firmware"] = ESPHOME_PROJECT_VERSION;
#endif
  doc["esphome"] = ESPHOME_VERSION;
  doc["user"] = this->admin_->username();
  const bool clock = clock_valid();
  doc["clock"] = clock;
  if (clock) {
    doc["time"] = time_string(::time(nullptr), "%Y-%m-%d %H:%M:%S %Z");
  }

  // Door
  const auto st = this->door_->get_status();
  const auto ds = this->door_->get_settings();
  JsonObject door = doc["door"].to<JsonObject>();
  door["unlocked"] = st.unlocked;
  door["held"] = st.held;
  door["scheduled"] = st.scheduled;
  door["remaining"] = st.remaining_s;
  door["has_sensor"] = this->door_->has_sensor();
  door["has_exit"] = this->door_->has_exit_button();
  door["closed"] = st.closed;
  door["last_open"] = st.last_open;
  door["output"] = this->output_label_;
  door["lock_type"] = ds.lock_type;
  door["sensor_mode"] = ds.sensor_mode;
  door["relock"] = ds.relock_on_close != 0;
  door["exit_unlocks"] = ds.exit_unlocks != 0;
  door["unlock_s"] = ds.unlock_s;
  door["held_open_s"] = ds.held_open_s;
  JsonArray sched = door["schedule"].to<JsonArray>();
  for (uint8_t i = 0; i < ds.schedule_count && i < door_lock::SCHEDULE_MAX; i++) {
    JsonObject e = sched.add<JsonObject>();
    e["days"] = ds.schedule[i].days;
    e["from"] = ds.schedule[i].from_min;
    e["to"] = ds.schedule[i].to_min;
  }

  // Readers
  JsonArray readers = doc["readers"].to<JsonArray>();
  for (auto &r : this->log_->get_readers()) {
    JsonObject o = readers.add<JsonObject>();
    o["id"] = r.id;
    o["port"] = r.port;
    o["name"] = r.name;
    o["type"] = r.type;
    o["led_inverted"] = r.led_inverted;
    o["beep_inverted"] = r.beep_inverted;
    if (r.has_last) {
      o["last_key"] = r.last_key;
      o["last_time"] = r.last_time;
      o["last_granted"] = r.last_granted;
    }
  }

  // Card list
  const auto info = this->db_->get_info();
  JsonObject cards = doc["cards"].to<JsonObject>();
  cards["loaded"] = info.loaded;
  cards["version"] = info.version;
  cards["count"] = info.count;
  cards["status"] = info.status;
  cards["last_push"] = info.last_push;
  cards["last_push_from"] = info.last_push_from;

  // Recent
  JsonArray recent = doc["recent"].to<JsonArray>();
  for (auto &e : this->log_->get_events(0, 5, 0)) {
    add_event(recent, e, false);
  }

  // Network
  JsonObject net = doc["network"].to<JsonObject>();
  if (wifi::global_wifi_component != nullptr && wifi::global_wifi_component->is_connected()) {
    char ssid[wifi::SSID_BUFFER_SIZE];
    net["ssid"] = wifi::global_wifi_component->wifi_ssid_to(ssid);
    net["rssi"] = wifi::global_wifi_component->wifi_rssi();
  }
  char mac[MAC_ADDRESS_PRETTY_BUFFER_SIZE];
  net["mac"] = get_mac_address_pretty_into_buffer(mac);
  net["syslog_server"] = this->syslog_->get_server();
  net["syslog_port"] = this->syslog_->get_port();
  net["ntp"] = this->ntp_;
  net["wifi_changing"] = this->wifi_changing_;

  // Security
  JsonObject sec = doc["security"].to<JsonObject>();
  sec["user"] = this->admin_->username();
  if (this->admin_->last_changed() != 0) {
    sec["changed"] = time_string(this->admin_->last_changed(), "%Y-%m-%d");
  }
  if (this->token_text_ != nullptr) {
    const std::string &token = this->token_text_->state;
    sec["token_set"] = !token.empty();
    if (token.size() >= 8) {
      sec["token_end"] = token.substr(token.size() - 4);
    }
  }
  const int window = this->admin_->setup_window_state();
  if (window >= 0) {
    sec["window_open"] = window == 1;
    sec["window_min"] = this->admin_->setup_window_minutes();
  }

  // System
  JsonObject sys = doc["system"].to<JsonObject>();
  char build[Application::BUILD_TIME_STR_SIZE];
  App.get_build_time_string(build);
  sys["built"] = build;
  sys["heap"] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  sys["psram"] = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  sys["reset"] = reset_reason();
  sys["events"] = this->log_->event_count();

  this->send_doc_(request, doc);
}

static uint8_t kinds_mask(const std::string &kind) {
  using access_log::EventKind;
  if (kind == "granted") {
    return 1u << static_cast<uint8_t>(EventKind::GRANTED);
  }
  if (kind == "denied") {
    return 1u << static_cast<uint8_t>(EventKind::DENIED);
  }
  if (kind == "system") {
    return (1u << static_cast<uint8_t>(EventKind::SYSTEM)) | (1u << static_cast<uint8_t>(EventKind::DOOR));
  }
  return 0;
}

void AdminPanel::get_log_(web_server_idf::AsyncWebServerRequest *request, bool csv) {
  const uint8_t mask = kinds_mask(query_arg(request, "kind"));
  if (csv) {
    auto *stream = request->beginResponseStream("text/csv");
    stream->addHeader("Content-Disposition", "attachment; filename=\"access-log.csv\"");
    stream->addHeader("Cache-Control", "no-store");
    stream->print("time,kind,reader,card,who,text\r\n");
    size_t offset = 0;
    while (true) {
      auto events = this->log_->get_events(offset, LOG_PAGE, mask);
      for (auto &e : events) {
        stream->print(access_log::csv_field(access_log::AccessLog::format_time(e, true).c_str()));
        stream->print(",");
        stream->print(access_log::kind_name(e.kind));
        stream->print(",");
        stream->print(access_log::csv_field(e.reader));
        stream->print(",");
        if (e.flags & access_log::FLAG_HAS_CARD) {
          stream->print(std::to_string(static_cast<unsigned long long>(e.card)));
        }
        stream->print(",");
        stream->print(access_log::csv_field(e.who));
        stream->print(",");
        stream->print(access_log::csv_field(e.text));
        stream->print("\r\n");
      }
      if (events.size() < LOG_PAGE) {
        break;
      }
      offset += events.size();
    }
    request->send(stream);
    return;
  }
  const std::string off = query_arg(request, "offset");
  const size_t offset = off.empty() ? 0 : strtoul(off.c_str(), nullptr, 10);
  JsonDocument doc;
  doc["ok"] = true;
  JsonArray arr = doc["events"].to<JsonArray>();
  auto events = this->log_->get_events(offset, LOG_PAGE, mask);
  for (auto &e : events) {
    add_event(arr, e, true);
  }
  doc["more"] = events.size() == LOG_PAGE;
  this->send_doc_(request, doc);
}

void AdminPanel::get_learn_(web_server_idf::AsyncWebServerRequest *request) {
  const auto l = this->log_->get_learn();
  JsonDocument doc;
  doc["ok"] = true;
  doc["active"] = l.active;
  doc["remaining"] = l.remaining_s;
  doc["done"] = l.done;
  if (l.done) {
    doc["reader"] = l.reader;
    doc["type"] = l.type;
    doc["bits"] = l.bits;
    doc["hex"] = l.hex;
    doc["key"] = l.key;
    doc["h10301"] = l.h10301;
    doc["in_list"] = l.in_list;
    doc["who"] = l.who;
  }
  this->send_doc_(request, doc);
}

static bool parse_hhmm(const char *s, uint16_t &out) {
  unsigned h = 0, m = 0;
  if (s == nullptr || sscanf(s, "%u:%u", &h, &m) != 2 || h > 23 || m > 59) {
    return false;
  }
  out = static_cast<uint16_t>(h * 60 + m);
  return true;
}

void AdminPanel::post_(web_server_idf::AsyncWebServerRequest *request, const std::string &what, JsonObject body) {
  const std::string who = this->who_();

  if (what == "door/unlock") {
    const uint32_t seconds = body["seconds"] | 0u;
    if (seconds > 600) {
      this->send_error_(request, 400, "At most 600 seconds.");
      return;
    }
    this->defer([this, seconds, who]() { this->door_->unlock_timed(seconds, who); });
    this->send_ok_(request);
  } else if (what == "door/hold") {
    if (this->door_->get_settings().lock_type == static_cast<uint8_t>(door_lock::LockType::PULSE)) {
      this->send_error_(request, 400, "A pulse-only lock can't be held open.");
      return;
    }
    this->defer([this, who]() { this->door_->hold(who); });
    this->send_ok_(request);
  } else if (what == "door/lock") {
    this->defer([this, who]() { this->door_->lock_now(who); });
    this->send_ok_(request);
  } else if (what == "door") {
    door_lock::DoorSettings s = this->door_->get_settings();
    s.lock_type = body["lock_type"] | s.lock_type;
    s.sensor_mode = body["sensor_mode"] | s.sensor_mode;
    s.relock_on_close = (body["relock"] | (s.relock_on_close != 0)) ? 1 : 0;
    s.exit_unlocks = (body["exit_unlocks"] | (s.exit_unlocks != 0)) ? 1 : 0;
    const uint32_t unlock_s = body["unlock_s"] | static_cast<uint32_t>(s.unlock_s);
    const uint32_t held_s = body["held_open_s"] | static_cast<uint32_t>(s.held_open_s);
    if (unlock_s < 1 || unlock_s > 600) {
      this->send_error_(request, 400, "Unlock time: 1 to 600 seconds.");
      return;
    }
    if (held_s > 3600) {
      this->send_error_(request, 400, "Held-open alarm: up to 3600 seconds.");
      return;
    }
    s.unlock_s = unlock_s;
    s.held_open_s = held_s;
    this->defer([this, s, who]() {
      if (const char *err = this->door_->set_settings(s)) {
        ESP_LOGW(TAG, "Door settings refused: %s", err);
      } else {
        this->log_->log(access_log::EventKind::SYSTEM, "door settings saved", who);
      }
    });
    this->send_ok_(request);
  } else if (what == "schedule") {
    JsonArray entries = body["entries"].as<JsonArray>();
    if (entries.isNull() || entries.size() > door_lock::SCHEDULE_MAX) {
      this->send_error_(request, 400, "Up to 8 times.");
      return;
    }
    door_lock::DoorSettings s = this->door_->get_settings();
    s.schedule_count = 0;
    for (JsonObject e : entries) {
      door_lock::ScheduleEntry entry{};
      entry.days = e["days"] | 0;
      if (!parse_hhmm(e["from"].as<const char *>(), entry.from_min) ||
          !parse_hhmm(e["to"].as<const char *>(), entry.to_min) || !door_lock::entry_valid(entry)) {
        this->send_error_(request, 400, "Pick at least one day, and times as HH:MM.");
        return;
      }
      s.schedule[s.schedule_count++] = entry;
    }
    this->defer([this, s, who]() {
      if (this->door_->set_settings(s) == nullptr) {
        this->log_->log(access_log::EventKind::SYSTEM, "schedule saved", who);
      }
    });
    this->send_ok_(request);
  } else if (what == "learn") {
    this->log_->start_learn();
    this->send_ok_(request);
  } else if (what == "test") {
    const size_t index = body["index"] | 0u;
    const std::string kind = body["what"] | "beep";
    this->defer([this, index, kind]() {
      if (kind == "led") {
        this->log_->test_led(index);
      } else {
        this->log_->test_beep(index);
      }
    });
    this->send_ok_(request);
  } else if (what == "cards/lookup") {
    const std::string card = body["card"] | "";
    const std::string uid = body["uid"] | "";
    if (card.empty() && uid.empty()) {
      this->send_error_(request, 400, "Enter a card or a user id.");
      return;
    }
    auto r = card.empty() ? this->db_->lookup_by_uid(uid, false) : this->db_->lookup(card, false);
    JsonDocument doc;
    doc["ok"] = true;
    doc["found"] = r.found;
    if (r.found) {
      doc["key"] = std::to_string(static_cast<unsigned long long>(r.key));
      doc["uid"] = r.uid;
      doc["name"] = r.name;
      doc["nickname"] = r.nickname;
    }
    this->send_doc_(request, doc);
  } else if (what == "network") {
    const std::string name = body["name"] | this->site_->get_name();
    const std::string server = body["syslog_server"] | this->syslog_->get_server();
    const uint32_t port = body["syslog_port"] | static_cast<uint32_t>(this->syslog_->get_port());
    const std::string ntp = body["ntp"] | std::string(this->ntp_);
    if (name.empty() || name.size() > 32) {
      this->send_error_(request, 400, "Name: 1 to 32 characters.");
      return;
    }
    if (port < 1 || port > 65535) {
      this->send_error_(request, 400, "Port: 1 to 65535.");
      return;
    }
    if (server.size() > 253 || ntp.size() > NTP_MAX) {
      this->send_error_(request, 400, "Server name too long.");
      return;
    }
    this->defer([this, name, server, port, ntp, who]() {
      bool ok = this->site_->set_runtime_name(name);
      ok = this->syslog_->set_runtime_port(static_cast<uint16_t>(port)) && ok;
      if (this->syslog_text_ != nullptr && server != this->syslog_->get_server()) {
        auto call = this->syslog_text_->make_call();
        call.set_value(server);
        call.perform();
      }
      if (ntp != this->ntp_) {
        StoredNtp stored{};
        strncpy(stored.server, ntp.c_str(), NTP_MAX);
        this->ntp_pref_.save(&stored);
        global_preferences->sync();
        strncpy(this->ntp_, ntp.empty() ? this->default_ntp_.c_str() : ntp.c_str(), NTP_MAX);
        this->ntp_[NTP_MAX] = '\0';
        this->apply_ntp_();
      }
      this->log_->log(access_log::EventKind::SYSTEM, ok ? "network settings saved" : "some settings refused", who);
    });
    this->send_ok_(request);
  } else if (what == "wifi") {
    const std::string ssid = body["ssid"] | "";
    const std::string password = body["password"] | "";
    if (ssid.empty() || ssid.size() > 32 || password.size() > 64) {
      this->send_error_(request, 400, "Network: 1 to 32 characters; password up to 64.");
      return;
    }
    if (this->wifi_changing_) {
      this->send_error_(request, 409, "Already changing networks.");
      return;
    }
    this->wifi_changing_ = true;
    this->send_ok_(request);
    // Let the answer go out before Wi-Fi drops.
    this->set_timeout("wifi_change", 500, [this, ssid, password, who]() {
      this->log_->log(access_log::EventKind::SYSTEM, "wifi change to " + ssid, who);
      this->change_wifi_(ssid, password);
    });
  } else if (what == "security/token") {
    if (this->token_text_ == nullptr) {
      this->send_error_(request, 404, "No push token entity.");
      return;
    }
    uint8_t raw[16];
    esp_fill_random(raw, sizeof(raw));
    char hex[sizeof(raw) * 2 + 1];
    const std::string token = format_hex_to(hex, raw, sizeof(raw));
    JsonDocument doc;
    doc["ok"] = true;
    doc["token"] = token;
    this->send_doc_(request, doc);
    this->defer([this, token, who]() {
      auto call = this->token_text_->make_call();
      call.set_value(token);
      call.perform();
      this->log_->log(access_log::EventKind::SYSTEM, "new push token", who);
    });
  } else if (what == "system") {
    const std::string action = body["action"] | "";
    if (action == "restart") {
      this->log_->log(access_log::EventKind::SYSTEM, "restart from web", who);
      this->send_ok_(request);
      this->set_timeout("restart", 1000, []() { App.safe_reboot(); });
    } else if (action == "safe_mode" && this->safe_mode_button_ != nullptr) {
      this->log_->log(access_log::EventKind::SYSTEM, "safe mode from web", who);
      this->send_ok_(request);
      this->set_timeout("restart", 1000, [this]() { this->safe_mode_button_->press(); });
    } else if (action == "factory_reset" && this->factory_reset_button_ != nullptr) {
      this->send_ok_(request);
      this->set_timeout("restart", 1000, [this]() {
        ESP_LOGW(TAG, "Factory reset from the admin panel");
        this->db_->erase();
        this->log_->erase();
        this->factory_reset_button_->press();
      });
    } else {
      this->send_error_(request, 400, "Unknown action.");
    }
  } else {
    this->send_error_(request, 404, "Not found.");
  }
}

void AdminPanel::change_wifi_(const std::string &ssid, const std::string &password) {
  auto *wifi = wifi::global_wifi_component;
  if (wifi == nullptr) {
    this->wifi_changing_ = false;
    return;
  }
  const wifi::WiFiAP old = wifi->get_sta();
  const std::string old_ssid(old.get_ssid().c_str(), old.get_ssid().size());
  const std::string old_password(old.get_password().c_str(), old.get_password().size());
  ESP_LOGI(TAG, "Changing Wi-Fi to '%s'", ssid.c_str());
  wifi->save_wifi_sta(ssid, password);
  this->set_timeout("wifi_fallback", WIFI_FALLBACK_MS, [this, ssid, old_ssid, old_password]() {
    auto *wifi = wifi::global_wifi_component;
    char buf[wifi::SSID_BUFFER_SIZE];
    const bool on_new = wifi->is_connected() && ssid == wifi->wifi_ssid_to(buf);
    if (!on_new && !old_ssid.empty()) {
      ESP_LOGW(TAG, "Couldn't join '%s'; going back to '%s'", ssid.c_str(), old_ssid.c_str());
      wifi->save_wifi_sta(old_ssid, old_password);
      this->log_->log(access_log::EventKind::SYSTEM, "wifi change failed, back to " + old_ssid);
    } else if (on_new) {
      this->log_->log(access_log::EventKind::SYSTEM, "wifi now " + ssid);
    }
    this->wifi_changing_ = false;
  });
}

}  // namespace admin_panel
}  // namespace esphome
