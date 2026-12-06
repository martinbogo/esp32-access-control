#pragma once

#include "esphome/components/access_db/access_db.h"
#include "esphome/components/access_log/access_log.h"
#include "esphome/components/access_site/access_site.h"
#include "esphome/components/access_syslog/access_syslog.h"
#include "esphome/components/button/button.h"
#include "esphome/components/door_lock/door_lock.h"
#include "esphome/components/text/text.h"
#include "esphome/components/web_admin/web_admin.h"
#include "esphome/components/web_server_idf/web_server_idf.h"
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"

#include <ArduinoJson.h>

#include <string>

namespace esphome {
namespace admin_panel {

static constexpr size_t NTP_MAX = 63;

// The admin panel at /admin: a page and a JSON API under /admin/api/,
// behind the web server's digest login. web_admin keeps /admin until the
// default password has been changed. Changes are applied on the main loop.
class AdminPanel : public web_server_idf::AsyncWebHandler, public Component {
 public:
  void set_web_admin(web_admin::WebAdmin *w) { this->admin_ = w; }
  void set_access_log(access_log::AccessLog *l) { this->log_ = l; }
  void set_door(door_lock::DoorLock *d) { this->door_ = d; }
  void set_access_db(access_db::AccessDb *db) { this->db_ = db; }
  void set_site(access_site::AccessSite *s) { this->site_ = s; }
  void set_syslog(access_syslog::AccessSyslog *s) { this->syslog_ = s; }
  void set_push_token_text(text::Text *t) { this->token_text_ = t; }
  void set_syslog_server_text(text::Text *t) { this->syslog_text_ = t; }
  void set_safe_mode_button(button::Button *b) { this->safe_mode_button_ = b; }
  void set_factory_reset_button(button::Button *b) { this->factory_reset_button_ = b; }
  void set_door_output_label(const std::string &s) { this->output_label_ = s; }
  void set_default_ntp(const std::string &s) { this->default_ntp_ = s; }

  void setup() override;
  void dump_config() override;
  // After web_admin, so its handler is asked first.
  float get_setup_priority() const override { return setup_priority::WIFI - 0.6f; }

  bool canHandle(web_server_idf::AsyncWebServerRequest *request) const override;
  void handleRequest(web_server_idf::AsyncWebServerRequest *request) override;
  void handleBody(web_server_idf::AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                  size_t total) override;
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  void send_page_(web_server_idf::AsyncWebServerRequest *request);
  void send_doc_(web_server_idf::AsyncWebServerRequest *request, JsonDocument &doc);
  void send_ok_(web_server_idf::AsyncWebServerRequest *request);
  void send_error_(web_server_idf::AsyncWebServerRequest *request, int code, const char *error);
  std::string who_() const;

  void get_status_(web_server_idf::AsyncWebServerRequest *request);
  void get_log_(web_server_idf::AsyncWebServerRequest *request, bool csv);
  void get_learn_(web_server_idf::AsyncWebServerRequest *request);
  void post_(web_server_idf::AsyncWebServerRequest *request, const std::string &what, JsonObject body);

  void apply_ntp_();
  void change_wifi_(const std::string &ssid, const std::string &password);

  web_admin::WebAdmin *admin_{nullptr};
  access_log::AccessLog *log_{nullptr};
  door_lock::DoorLock *door_{nullptr};
  access_db::AccessDb *db_{nullptr};
  access_site::AccessSite *site_{nullptr};
  access_syslog::AccessSyslog *syslog_{nullptr};
  text::Text *token_text_{nullptr};
  text::Text *syslog_text_{nullptr};
  button::Button *safe_mode_button_{nullptr};
  button::Button *factory_reset_button_{nullptr};
  std::string output_label_;
  std::string default_ntp_{"pool.ntp.org"};

  ESPPreferenceObject ntp_pref_;
  // esp_sntp_setservername keeps the pointer: this buffer must stay put.
  char ntp_[NTP_MAX + 1]{};
  bool wifi_changing_{false};

  // POST body, collected by handleBody() before handleRequest() runs.
  std::string body_;
  bool body_too_big_{false};
};

}  // namespace admin_panel
}  // namespace esphome
