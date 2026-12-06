// Host driver for tests/test_web_admin_rules.py.
//   user <name>                        prints "ok" or the reason
//   pass <password> <username> <default>  prints "ok" or the reason
#include "../components/web_admin/web_admin_rules.h"

#include <cstdio>
#include <cstring>

using namespace esphome::web_admin;

int main(int argc, char **argv) {
  const char *reason = nullptr;
  if (argc == 3 && std::strcmp(argv[1], "user") == 0) {
    reason = check_username(argv[2]);
  } else if (argc == 5 && std::strcmp(argv[1], "pass") == 0) {
    reason = check_password(argv[2], argv[3], argv[4]);
  } else {
    return 1;
  }
  std::printf("%s\n", reason == nullptr ? "ok" : reason);
  return 0;
}
