#pragma once

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/access_db/access_db.h"
#include "esphome/components/access_site/access_site.h"
#include "esphome/components/push_auth/push_auth.h"
#include "esphome/components/web_server_idf/web_server_idf.h"

#include <esp_http_server.h>
#include <lwip/sockets.h>
#include <deque>
#include <atomic>
#include <mutex>
#include <string>

namespace esphome {
namespace access_syslog {

class AccessSyslog : public web_server_idf::AsyncWebHandler, public Component {
 public:
  // The server from the config, if any; a run-time server replaces it.
  void set_server(const std::string &server) { this->server_ = server; }
  // Main loop (a settings entity). Empty falls back to the config's server;
  // with neither, syslog is off and messages are dropped. Returns false, and
  // changes nothing, for a value that isn't an IPv4 address or a hostname.
  bool set_runtime_server(const std::string &server);
  void set_port(uint16_t port) { this->port_ = port; }
  // Main loop. Kept in flash; 0 goes back to the config's port.
  bool set_runtime_port(uint16_t port);
  // Any thread: the server and port in use.
  std::string get_server() const;
  uint16_t get_port() const { return this->port_; }
  void set_hostname(const std::string &hostname) { this->hostname_ = hostname; }
  void set_facility(uint8_t facility) { this->facility_ = facility; }
  void set_site(access_site::AccessSite *site) { this->site_ = site; }
  void set_access_db(access_db::AccessDb *access_db) { this->access_db_ = access_db; }
  void set_auth(push_auth::PushAuth *auth) { this->auth_ = auth; }
  void set_unlock_path(const std::string &path) { this->unlock_path_ = path; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override;

  void send_message(const std::string &message);
  void send_online();
  void send_door_opened();
  void send_unlocked_by();
  void send_unlocked_by_uid(const std::string &uid);
  void send_access_denied(const std::string &detail = "");

  bool canHandle(web_server_idf::AsyncWebServerRequest *request) const override;
  void handleRequest(web_server_idf::AsyncWebServerRequest *request) override;
  void handleBody(web_server_idf::AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index,
                  size_t total) override;
  esp_err_t handle_put_(httpd_req_t *req);
  void handle_raw_request_(httpd_req_t *req);
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  std::string site_label_() const;
  std::string resolve_person_name_(const access_db::AccessDbLookupResult *match = nullptr) const;
  void send_door_opened_for_person_(const std::string &person_name);
  void send_unlocked_by_person_(const std::string &person_name);
  bool ensure_socket_();
  bool resolve_server_(struct sockaddr_in *out);
  void on_body_(uint8_t *data, size_t len, size_t index, size_t total);
  void invalidate_server_();
  void transmit_(const struct sockaddr_in &dest, const std::string &message);
  static void resolve_task_(void *arg);
  void close_socket_();

  std::string server_;
  std::atomic<uint16_t> port_{514};
  uint16_t config_port_{514};
  ESPPreferenceObject port_pref_;
  std::string hostname_{"access-control"};
  uint8_t facility_{16};
  std::string unlock_path_{"/access-unlock"};
  access_site::AccessSite *site_{nullptr};
  access_db::AccessDb *access_db_{nullptr};
  push_auth::PushAuth *auth_{nullptr};
  int socket_{-1};
  // Guarded by mutex_ (any thread): the queue, the server in use and its
  // generation (bumped on every change, so a lookup for an old server is
  // ignored), and the resolved address.
  mutable std::mutex mutex_;
  std::string runtime_server_;
  std::string host_;
  uint32_t host_gen_{0};
  std::deque<std::string> pending_;
  struct sockaddr_in dest_ {};
  bool dest_valid_{false};
  bool resolving_{false};
  // Main loop only: the socket and the resolve scheduling.
  bool was_connected_{false};
  bool resolve_attempted_{false};
  uint32_t last_resolve_ms_{0};
  // HTTP server task only: the unlock request body.
  std::string body_;
  bool body_ok_{false};
  bool body_complete_{false};
};

extern AccessSyslog *global_access_syslog;  // NOLINT

}  // namespace access_syslog
}  // namespace esphome
