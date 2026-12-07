// Host driver for tests/test_aba_track2.py: decodes each argument, a string of
// '0' and '1' characters, and prints "status|data|reversed" per line.
#include "../components/clock_data/aba_track2.h"

#include <cstdio>
#include <cstring>
#include <vector>

int main(int argc, char **argv) {
  using namespace esphome::clock_data;
  for (int i = 1; i < argc; i++) {
    std::vector<uint8_t> bits;
    for (const char *p = argv[i]; *p != '\0'; p++) {
      bits.push_back(*p == '1' ? 1 : 0);
    }
    const AbaResult r = aba_track2_decode(bits.data(), bits.size());
    std::printf("%s|%s|%d\n", aba_status_str(r.status), r.data.c_str(), r.reversed ? 1 : 0);
  }
  return 0;
}
