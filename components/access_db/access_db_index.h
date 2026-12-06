#pragma once

// On-flash index of the access database: key parsing, the file header and
// index entries, and the binary search. Pure C++ with no ESPHome dependencies,
// so tests/test_access_db_index.py can compile it on the host.
//
// File layout: a header, the records (uid, name, nickname as u16-length
// strings), then the index sorted by key. All integers are little-endian.
//
//   v1, magic 'ACDB': 8-byte entries {u32 key, u32 record offset}. Written by
//       firmware before 64-bit keys; still read, so a firmware update doesn't
//       lock anyone out before the next database push. The key 4294967295 is
//       never matched in a v1 file: that firmware saturated every key above
//       32 bits (all 37-bit tags) to that value.
//   v2, magic 'ACD2': 12-byte entries {u64 key, u32 record offset}. Written now.

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace esphome {
namespace access_db {

static constexpr uint32_t ACCESS_DB_MAGIC_V1 = 0x42444341;  // 'ACDB'
static constexpr uint32_t ACCESS_DB_MAGIC_V2 = 0x32444341;  // 'ACD2'

struct __attribute__((packed)) AccessDbFileHeader {
  uint32_t magic;
  uint32_t version;  // the database version from the upload, not the format
  uint32_t entry_count;
  uint32_t index_offset;
};

struct __attribute__((packed)) IndexEntryV1 {
  uint32_t rfid;
  uint32_t record_offset;
};

struct __attribute__((packed)) IndexEntryV2 {
  uint64_t rfid;
  uint32_t record_offset;
};

inline bool access_db_magic_known(uint32_t magic) { return magic == ACCESS_DB_MAGIC_V1 || magic == ACCESS_DB_MAGIC_V2; }

inline size_t access_db_entry_size(uint32_t magic) {
  return magic == ACCESS_DB_MAGIC_V1 ? sizeof(IndexEntryV1) : sizeof(IndexEntryV2);
}

// A key is the decimal number a reader reports, e.g. ESPHome's Wiegand tag
// (up to 35 bits for a 37-bit frame). Parsing stops at the first non-digit.
// Returns false for anything that doesn't start with a digit or doesn't fit
// in 64 bits.
inline bool access_db_parse_key(const std::string &code, uint64_t &key) {
  key = 0;
  if (code.empty() || code[0] < '0' || code[0] > '9') {
    return false;
  }
  errno = 0;
  char *end = nullptr;
  const unsigned long long value = strtoull(code.c_str(), &end, 10);
  if (errno == ERANGE) {
    return false;
  }
  key = static_cast<uint64_t>(value);
  return true;
}

inline bool access_db_read_entry(FILE *file, uint32_t magic, uint32_t index_offset, size_t i, uint64_t &rfid,
                                 uint32_t &record_offset) {
  const long offset = static_cast<long>(index_offset + i * access_db_entry_size(magic));
  if (fseek(file, offset, SEEK_SET) != 0) {
    return false;
  }
  if (magic == ACCESS_DB_MAGIC_V1) {
    IndexEntryV1 entry{};
    if (fread(&entry, sizeof(entry), 1, file) != 1) {
      return false;
    }
    rfid = entry.rfid;
    record_offset = entry.record_offset;
    return true;
  }
  IndexEntryV2 entry{};
  if (fread(&entry, sizeof(entry), 1, file) != 1) {
    return false;
  }
  rfid = entry.rfid;
  record_offset = entry.record_offset;
  return true;
}

// Binary search of the sorted index. Returns true and the record's offset on
// a match.
inline bool access_db_find(FILE *file, const AccessDbFileHeader &header, uint64_t rfid, uint32_t &record_offset) {
  if (header.magic == ACCESS_DB_MAGIC_V1 && rfid >= UINT32_MAX) {
    return false;
  }
  if (!access_db_magic_known(header.magic) || header.entry_count == 0) {
    return false;
  }
  size_t left = 0;
  size_t right = header.entry_count - 1;
  while (left <= right) {
    const size_t mid = left + ((right - left) / 2);
    uint64_t key = 0;
    uint32_t offset = 0;
    if (!access_db_read_entry(file, header.magic, header.index_offset, mid, key, offset)) {
      return false;
    }
    if (key == rfid) {
      record_offset = offset;
      return true;
    }
    if (key < rfid) {
      left = mid + 1;
    } else {
      if (mid == 0) {
        break;
      }
      right = mid - 1;
    }
  }
  return false;
}

}  // namespace access_db
}  // namespace esphome
