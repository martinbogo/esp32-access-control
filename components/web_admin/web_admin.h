#pragma once

#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/web_server/web_server.h"
#include "esphome/components/web_server_idf/web_server_idf.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"

#ifdef USE_SETUP_WINDOW
#include "esphome/components/setup_window/setup_window.h"
#endif
#ifdef USE_DEVICE_KEY
#include "esphome/components/device_key/device_key.h"
#endif

#include <ctime>
#include <functional>
#include <string>

namespace esphome {
namespace web_admin {

// The web server's login, changeable at run time. It starts as the default
// (admin/admin unless configured otherwise); until it is changed, every page
// of the web UI is replaced by a page that asks for a new password. With a
// setup_window, the default is accepted only while the window is open, so
// setting the first password on a set-up device needs a restart. The new
// login is kept in flash; a factory reset restores the default.
class WebAdmin : public web_server_idf::AsyncWebHandler, public Component {
 public:
  void set_web_server(web_server::WebServer *web_server) { this->web_server_ = web_server; }
  void set_default_username(const std::string &username) { this->default_username_ = username; }
  void set_default_password(const std::string &password) { this->default_password_ = password; }
  void set_default_password_sensor(binary_sensor::BinarySensor *sensor) { this->default_password_sensor_ = sensor; }
#ifdef USE_SETUP_WINDOW
  void set_setup_window(setup_window::SetupWindow *window) { this->setup_window_ = window; }
#endif
#ifdef USE_DEVICE_KEY
  void set_device_key(device_key::DeviceKey *key) { this->device_key_ = key; }
#endif

  void setup() override;
  void dump_config() override;
  // Before the web server (WIFI - 1), so this handler is asked first.
  float get_setup_priority() const override { return setup_priority::WIFI - 0.5f; }

  bool using_default() const { return this->using_default_; }
  const std::string &username() const { return this->username_; }
  // Epoch seconds of the last login change, 0 if unknown (clock not set then).
  uint32_t last_changed() const { return this->last_changed_; }
  // An admin panel serves GET /admin once the password is set; the login
  // page stays at /admin/password.
  // -1 without a setup window, else 0 closed, 1 open.
  int setup_window_state() const {
#ifdef USE_SETUP_WINDOW
    if (this->setup_window_ != nullptr) {
      return this->setup_window_->is_open() ? 1 : 0;
    }
#endif
    return -1;
  }
  uint32_t setup_window_minutes() const {
#ifdef USE_SETUP_WINDOW
    if (this->setup_window_ != nullptr) {
      return this->setup_window_->timeout_ms() / 60000;
    }
#endif
    return 0;
  }
  void set_panel_present(bool present) { this->panel_present_ = present; }
  void add_on_change_callback(std::function<void(const std::string &)> &&callback) {
    this->change_callbacks_.add(std::move(callback));
  }

  bool canHandle(web_server_idf::AsyncWebServerRequest *request) const override;
  void handleRequest(web_server_idf::AsyncWebServerRequest *request) override;
  void handleBody(web_server_idf::AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                  size_t total) override;
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  void apply_credentials_();
  void send_page_(web_server_idf::AsyncWebServerRequest *request);
  void send_json_(web_server_idf::AsyncWebServerRequest *request, int code, const char *error);
  void handle_change_(web_server_idf::AsyncWebServerRequest *request);
  void publish_state_();
  bool default_expired_() const;

  web_server::WebServer *web_server_{nullptr};
  std::string default_username_{"admin"};
  std::string default_password_{"admin"};
  binary_sensor::BinarySensor *default_password_sensor_{nullptr};
#ifdef USE_SETUP_WINDOW
  setup_window::SetupWindow *setup_window_{nullptr};
#endif
#ifdef USE_DEVICE_KEY
  device_key::DeviceKey *device_key_{nullptr};
#endif
  ESPPreferenceObject pref_;
  ESPPreferenceObject changed_pref_;
  uint32_t last_changed_{0};
  bool panel_present_{false};
  CallbackManager<void(const std::string &)> change_callbacks_;

  // The web server keeps pointers to these strings' characters; they are
  // only changed on the HTTP server task, which also does every auth check.
  std::string username_;
  std::string password_;
  bool using_default_{true};

  // POST body, collected by handleBody() before handleRequest() runs.
  std::string body_;
  bool body_too_big_{false};
};

}  // namespace web_admin
}  // namespace esphome
