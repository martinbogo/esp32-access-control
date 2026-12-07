#include "web_admin.h"
#include "web_admin_rules.h"

#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif

#include <ArduinoJson.h>

#include <cstring>

namespace esphome {
namespace web_admin {

static const char *const TAG = "web_admin";
extern const char PAGE_HEAD_EXPIRED[];
static const char *const PAGE_PATH = "/admin";
static const char *const CHANGE_PATH = "/admin/password";
static constexpr size_t BODY_MAX = 512;
static constexpr uint32_t STORED_MAGIC = 0x4E494D41;  // 'AMIN'
static constexpr uint32_t REMINDER_INTERVAL_MS = 5 * 60 * 1000;

struct StoredCredentials {
  uint32_t magic;
  char username[USERNAME_MAX + 1];
  char password[PASSWORD_MAX + 1];
};

static bool equal_constant_time(const std::string &a, const std::string &b) {
  uint8_t diff = a.size() == b.size() ? 0 : 1;
  const size_t n = a.size() < b.size() ? a.size() : b.size();
  for (size_t i = 0; i < n; i++) {
    diff |= static_cast<uint8_t>(a[i] ^ b[i]);
  }
  return diff == 0;
}

void WebAdmin::setup() {
  this->pref_ = global_preferences->make_preference<StoredCredentials>(fnv1_hash("web_admin_credentials"), true);
  StoredCredentials stored{};
  if (this->pref_.load(&stored) && stored.magic == STORED_MAGIC) {
    stored.username[USERNAME_MAX] = '\0';
    stored.password[PASSWORD_MAX] = '\0';
    this->username_ = stored.username;
    this->password_ = stored.password;
    this->using_default_ = false;
  } else {
    this->username_ = this->default_username_;
    this->password_ = this->default_password_;
    this->using_default_ = true;
  }
  this->changed_pref_ = global_preferences->make_preference<uint32_t>(fnv1_hash("web_admin_changed"), true);
  if (this->using_default_ || !this->changed_pref_.load(&this->last_changed_)) {
    this->last_changed_ = 0;
  }
  this->apply_credentials_();
  web_server_base::global_web_server_base->add_handler(this);
  this->publish_state_();
  this->set_interval("reminder", REMINDER_INTERVAL_MS, [this]() {
    if (this->default_expired_()) {
      ESP_LOGW(TAG, "Default web password still in use. Power-cycle, then change it at %s", PAGE_PATH);
    } else if (this->using_default_) {
      ESP_LOGW(TAG, "Default web password still in use. Change it at %s", PAGE_PATH);
    }
  });
}

bool WebAdmin::default_expired_() const {
#ifdef USE_SETUP_WINDOW
  return this->using_default_ && this->setup_window_ != nullptr && !this->setup_window_->is_open();
#else
  return false;
#endif
}

void WebAdmin::dump_config() {
  ESP_LOGCONFIG(TAG, "Web admin:");
  ESP_LOGCONFIG(TAG, "  Username: %s", this->username_.c_str());
  ESP_LOGCONFIG(TAG, "  Password: %s", this->using_default_ ? "DEFAULT, must be changed" : "set");
#ifdef USE_SETUP_WINDOW
  ESP_LOGCONFIG(TAG, "  Default login: %s", this->setup_window_ != nullptr ? "only in the setup window" : "always");
#endif
  LOG_BINARY_SENSOR("  ", "Default password", this->default_password_sensor_);
}

void WebAdmin::apply_credentials_() {
  auto *base = web_server_base::global_web_server_base;
  base->set_auth_username(this->username_.c_str());
  base->set_auth_password(this->password_.c_str());
}

void WebAdmin::publish_state_() {
  if (this->using_default_) {
    this->status_set_warning();
  } else {
    this->status_clear_warning();
  }
  if (this->default_password_sensor_ != nullptr) {
    this->default_password_sensor_->publish_state(this->using_default_);
  }
}

bool WebAdmin::canHandle(web_server_idf::AsyncWebServerRequest *request) const {
  char url_buf[web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
  const StringRef url_ref = request->url_to(url_buf);
  const std::string url(url_ref.c_str(), url_ref.size());
  if (url == PAGE_PATH) {
    return request->method() == HTTP_GET && (this->using_default_ || !this->panel_present_);
  }
  if (url == CHANGE_PATH) {
    return request->method() == HTTP_POST || request->method() == HTTP_GET;
  }
  if (!this->using_default_) {
    return false;
  }
  // The web firmware upload, which the captive portal enables while it runs:
  // not on the default login, which anyone on the open setup hotspot knows.
  if (url == "/update") {
    return true;
  }
#ifdef USE_CAPTIVE_PORTAL
  // The setup hotspot's Wi-Fi page stays reachable, so a new board can be
  // put on a network before its password is set.
  if (captive_portal::global_captive_portal != nullptr && captive_portal::global_captive_portal->is_active() &&
      captive_portal::global_captive_portal->canHandle(request)) {
    return false;
  }
#endif
  // Everything the web UI would serve, so the device's own token-authorized
  // endpoints (access database push, unlock) are left alone.
  return url == "/events" || (this->web_server_ != nullptr && this->web_server_->canHandle(request));
}

void WebAdmin::handleBody(web_server_idf::AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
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

void WebAdmin::handleRequest(web_server_idf::AsyncWebServerRequest *request) {
  char url_buf[web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
  const StringRef url_ref = request->url_to(url_buf);
  const std::string url(url_ref.c_str(), url_ref.size());

  if (this->default_expired_()) {
    // Nothing is served on the default login once its window has closed.
    this->body_.clear();
    this->body_too_big_ = false;
    if (request->method() == HTTP_GET) {
      std::string page = PAGE_HEAD_EXPIRED;
      unsigned minutes = 15;
#ifdef USE_SETUP_WINDOW
      if (this->setup_window_ != nullptr) {
        minutes = this->setup_window_->timeout_ms() / 60000;
      }
#endif
      page.replace(page.find("%MIN%"), strlen("%MIN%"), std::to_string(minutes));
      auto *response = request->beginResponse(403, "text/html", page);
      response->addHeader("Cache-Control", "no-store");
      request->send(response);
    } else {
      this->send_json_(request, 403, "Power-cycle the device, then set a password.");
    }
    return;
  }
  if (url == CHANGE_PATH && request->method() == HTTP_POST) {
    this->handle_change_(request);
    this->body_.clear();
    this->body_too_big_ = false;
    return;
  }
  if (request->method() == HTTP_GET && (url == PAGE_PATH || url == CHANGE_PATH || url == "/")) {
    this->send_page_(request);
    return;
  }
  request->send(403, "text/plain", "Set a password at /admin first.");
}

void WebAdmin::send_json_(web_server_idf::AsyncWebServerRequest *request, int code, const char *error) {
  std::string body = error == nullptr ? "{\"ok\":true}" : std::string("{\"ok\":false,\"error\":\"") + error + "\"}";
  auto *response = request->beginResponse(code, "application/json", body);
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void WebAdmin::handle_change_(web_server_idf::AsyncWebServerRequest *request) {
  if (this->body_too_big_ || this->body_.empty()) {
    this->send_json_(request, 400, "Bad request.");
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, this->body_)) {
    this->send_json_(request, 400, "Bad request.");
    return;
  }
  const char *current = doc["current"].as<const char *>();
  const char *username = doc["username"].as<const char *>();
  const char *password = doc["password"].as<const char *>();

  // The request has already passed digest auth. Outside first-time setup the
  // current password is asked for again, as a change-password form should.
  if (!this->using_default_ && (current == nullptr || !equal_constant_time(current, this->password_))) {
    this->send_json_(request, 403, "Wrong current password.");
    return;
  }
  const std::string new_username = (username != nullptr && username[0] != '\0') ? username : this->username_;
  const std::string new_password = password != nullptr ? password : "";
  if (const char *error = check_username(new_username)) {
    this->send_json_(request, 400, error);
    return;
  }
  if (const char *error = check_password(new_password, new_username, this->default_password_)) {
    this->send_json_(request, 400, error);
    return;
  }

  StoredCredentials stored{};
  stored.magic = STORED_MAGIC;
  strncpy(stored.username, new_username.c_str(), USERNAME_MAX);
  strncpy(stored.password, new_password.c_str(), PASSWORD_MAX);
  this->username_ = new_username;
  this->password_ = new_password;
  this->using_default_ = false;
  this->apply_credentials_();
  ESP_LOGI(TAG, "Web login changed (username %s)", this->username_.c_str());
  this->send_json_(request, 200, nullptr);

  // Flash writes and entity updates belong on the main loop.
  const std::string who = new_username;
  this->defer([this, stored, who]() {
    StoredCredentials copy = stored;
    const time_t now = ::time(nullptr);
    // 0 when the clock isn't set yet (before 2020).
    this->last_changed_ = now >= 1600000000 ? static_cast<uint32_t>(now) : 0;
    this->changed_pref_.save(&this->last_changed_);
    if (!this->pref_.save(&copy) || !global_preferences->sync()) {
      ESP_LOGE(TAG, "Couldn't save the login. It'll reset on restart.");
    }
    this->publish_state_();
    this->change_callbacks_.call(who);
  });
}

// Small enough to inline; no external assets, so it works on the setup
// hotspot with no internet.
static const char PAGE_HEAD[] =
    "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width'>"
    "<title>Admin</title><style>"
    "body{font:16px system-ui,sans-serif;max-width:22em;margin:2em auto;padding:0 1em;color:#222}"
    "label{display:block;margin:.8em 0 .2em}input{width:100%;box-sizing:border-box;padding:.5em;font:inherit}"
    "button{margin-top:1.2em;padding:.6em 1.2em;font:inherit}.note{background:#fff3cd;padding:.6em;"
    "border-radius:4px}#msg{margin-top:1em;min-height:1.2em}"
    "</style></head><body><h2>Admin</h2>";

static const char PAGE_FORM[] =
    "<form id=f><label>Username</label><input name=username autocomplete=username required maxlength=32>"
    "%CURRENT%"
    "<label>New password</label><input name=password type=password autocomplete=new-password required "
    "minlength=8 maxlength=64>"
    "<label>Confirm new password</label><input name=confirm type=password autocomplete=new-password required>"
    "<button>Save</button><div id=msg></div></form><script>"
    "const f=document.getElementById('f'),m=document.getElementById('msg');f.username.value='%USER%';"
    "f.onsubmit=async e=>{e.preventDefault();if(f.password.value!==f.confirm.value){m.textContent="
    "'Passwords don\\'t match.';return}const b={username:f.username.value,password:f.password.value};"
    "if(f.current)b.current=f.current.value;const r=await fetch('/admin/password',{method:'POST',"
    "headers:{'Content-Type':'application/json'},body:JSON.stringify(b)});const j=await r.json();"
    "if(j.ok){m.textContent='Saved. Log in again.';setTimeout(()=>location.href='/',1500)}"
    "else m.textContent=j.error}</script></body></html>";

const char PAGE_HEAD_EXPIRED[] =
    "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width'>"
    "<title>Admin</title><style>body{font:16px system-ui,sans-serif;max-width:22em;margin:2em auto;"
    "padding:0 1em;color:#222}</style></head><body><h2>Admin</h2><p>The default password only works for "
    "%MIN% minutes after power-up. Unplug the device, plug it back in, then set a password.</p></body></html>";

static const char CURRENT_FIELD[] =
    "<label>Current password</label><input name=current type=password autocomplete=current-password required>";

void WebAdmin::send_page_(web_server_idf::AsyncWebServerRequest *request) {
  std::string page = PAGE_HEAD;
  if (this->panel_present_ && !this->using_default_) {
    page += "<p><a href=/admin>Admin panel</a></p>";
  }
  if (this->using_default_) {
    page += "<p class=note>You're using the default password. Set a new one.</p>";
  }
#ifdef USE_DEVICE_KEY
  // Only after the default login has been replaced: the key opens the API
  // and OTA. Base64 characters need no HTML escaping.
  if (!this->using_default_ && this->device_key_ != nullptr) {
    const std::string key = this->device_key_->key_base64();
    if (!key.empty()) {
      page += "<h3>API key</h3><p><code style='word-break:break-all'>";
      page += key;
      page += "</code></p><p>Use this key when you add the device to Home Assistant, and for OTA updates "
              "(<code>esphome upload --prompt-ota-key</code>). It changes if you factory reset.</p>"
              "<h3>Login</h3>";
    }
  }
#endif
  std::string form = PAGE_FORM;
  const std::string current = this->using_default_ ? "" : CURRENT_FIELD;
  form.replace(form.find("%CURRENT%"), strlen("%CURRENT%"), current);
  // The username's characters are limited to [A-Za-z0-9._-], so it is safe
  // inside the quoted script string.
  form.replace(form.find("%USER%"), strlen("%USER%"), this->username_);
  page += form;
  auto *response = request->beginResponse(200, "text/html", page);
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

}  // namespace web_admin
}  // namespace esphome
