// Host driver for runtime_gpio_rules.h; see test_runtime_gpio_rules.py.
//
//   check <pin> <allowed,...> [<used pin>=<owner>...]   -> refusal number and owner

#include "../components/runtime_gpio/runtime_gpio_rules.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace esphome::runtime_gpio;

int main(int argc, char **argv) {
  if (argc < 4 || strcmp(argv[1], "check") != 0) {
    return 2;
  }
  std::vector<uint8_t> allowed;
  for (char *p = strtok(argv[3], ","); p != nullptr; p = strtok(nullptr, ",")) {
    allowed.push_back(static_cast<uint8_t>(atoi(p)));
  }
  std::vector<std::string> owners;
  std::vector<PinUse> used;
  for (int i = 4; i < argc; i++) {
    const char *eq = strchr(argv[i], '=');
    if (eq == nullptr) {
      return 2;
    }
    owners.emplace_back(eq + 1);
  }
  for (int i = 4; i < argc; i++) {
    used.push_back({static_cast<uint8_t>(atoi(argv[i])), owners[i - 4].c_str()});
  }
  const char *owner = "";
  const Refusal r =
      check_pin(static_cast<uint8_t>(atoi(argv[2])), allowed.data(), allowed.size(), used.data(), used.size(), &owner);
  printf("%d %s\n", static_cast<int>(r), owner);
  return 0;
}
