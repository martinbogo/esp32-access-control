// Host driver for tests/test_access_db_index.py.
//   parse <code>...           prints "ok <key>" or "bad" per code
//   find <file> <code>...     prints the record offset or "none" per code
#include "../components/access_db/access_db_index.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>

using namespace esphome::access_db;

int main(int argc, char **argv) {
  if (argc >= 2 && std::strcmp(argv[1], "parse") == 0) {
    for (int i = 2; i < argc; i++) {
      uint64_t key = 0;
      if (access_db_parse_key(argv[i], key)) {
        std::printf("ok %" PRIu64 "\n", key);
      } else {
        std::printf("bad\n");
      }
    }
    return 0;
  }
  if (argc >= 3 && std::strcmp(argv[1], "find") == 0) {
    FILE *file = std::fopen(argv[2], "rb");
    if (file == nullptr) {
      return 2;
    }
    AccessDbFileHeader header{};
    if (std::fread(&header, sizeof(header), 1, file) != 1) {
      return 2;
    }
    for (int i = 3; i < argc; i++) {
      uint64_t key = 0;
      uint32_t offset = 0;
      if (access_db_parse_key(argv[i], key) && access_db_find(file, header, key, offset)) {
        std::printf("%" PRIu32 "\n", offset);
      } else {
        std::printf("none\n");
      }
    }
    std::fclose(file);
    return 0;
  }
  return 1;
}
