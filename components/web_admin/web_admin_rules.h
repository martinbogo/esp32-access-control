#pragma once

// Rules for the web admin's username and password. Pure C++ with no ESPHome
// dependencies, so tests/test_web_admin_rules.py can compile it on the host.
//
// Passwords follow NIST SP 800-63B section 5.1.1.2 (memorized secrets): at
// least 8 characters, long ones allowed, no composition rules, and checked
// against a list of commonly used passwords. Characters are limited to
// printable ASCII so they survive HTTP digest auth and a fixed-size record.

#include <cctype>
#include <cstddef>
#include <string>

namespace esphome {
namespace web_admin {

static constexpr size_t USERNAME_MAX = 32;
static constexpr size_t PASSWORD_MIN = 8;
static constexpr size_t PASSWORD_MAX = 64;

inline std::string ascii_lower(const std::string &s) {
  std::string out(s);
  for (auto &c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

// Returns nullptr when the username is acceptable, else the reason.
inline const char *check_username(const std::string &username) {
  if (username.empty() || username.size() > USERNAME_MAX) {
    return "Username: 1 to 32 characters.";
  }
  for (char c : username) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '-') {
      return "Username: letters, numbers, . _ and - only.";
    }
  }
  return nullptr;
}

// Returns nullptr when the password is acceptable, else the reason.
// `default_password` is the factory default, which is never accepted.
inline const char *check_password(const std::string &password, const std::string &username,
                                  const std::string &default_password) {
  if (password.size() < PASSWORD_MIN) {
    return "Password is too short (8 minimum).";
  }
  if (password.size() > PASSWORD_MAX) {
    return "Password is too long (64 maximum).";
  }
  for (char c : password) {
    if (c < 0x20 || c > 0x7e) {
      return "Password has characters that aren't allowed.";
    }
  }
  const std::string lower = ascii_lower(password);
  if (lower == ascii_lower(username) || lower == ascii_lower(default_password)) {
    return ascii_lower(default_password) == "admin" ? "Pick a password that isn't the username or \"admin\"."
                                                    : "Pick a password that isn't the username or the default.";
  }
  static const char *const COMMON[] = {
      "password",      "password1", "password123", "12345678", "123456789", "1234567890", "87654321", "11111111",
      "00000000",      "qwertyui",  "qwerty123",   "1q2w3e4r", "iloveyou",  "letmein1",   "changeme", "admin123",
      "administrator", "welcome1",  "abcd1234",    "abc12345", "trustno1",  "passw0rd",   "sunshine", "football",
  };
  for (const char *common : COMMON) {
    if (lower == common) {
      return "Too easy to guess. Pick another.";
    }
  }
  bool all_same = true;
  for (char c : password) {
    if (c != password[0]) {
      all_same = false;
      break;
    }
  }
  if (all_same) {
    return "Too easy to guess. Pick another.";
  }
  return nullptr;
}

}  // namespace web_admin
}  // namespace esphome
