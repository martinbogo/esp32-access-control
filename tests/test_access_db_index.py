"""Tests for components/access_db/access_db_index.h, compiled on the host.

The database files are written here byte for byte in the layouts the header
documents (v1: u32 keys, v2: u64 keys); record offsets stand in for records.
"""

import shutil
import struct
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CXX = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")

MAGIC_V1 = 0x42444341  # 'ACDB'
MAGIC_V2 = 0x32444341  # 'ACD2'
HEADER = struct.Struct("<IIII")  # magic, version, entry_count, index_offset

# Two 37-bit tags (ESPHome reports 35-bit numbers for them); the old firmware
# gave both the key 4294967295.
TAG_37_A = 34359738367
TAG_37_B = 4294967296 + 12345


def write_db(path, magic, keys):
    entry = struct.Struct("<II" if magic == MAGIC_V1 else "<QI")
    keys = sorted(keys)
    index = b"".join(entry.pack(key, 1000 + i) for i, key in enumerate(keys))
    path.write_bytes(HEADER.pack(magic, 7, len(keys), HEADER.size) + index)
    return {key: str(1000 + i) for i, key in enumerate(keys)}


@pytest.fixture(scope="module")
def driver(tmp_path_factory):
    if CXX is None:
        pytest.skip("no C++ compiler")
    exe = tmp_path_factory.mktemp("acdb") / "access_db_index_driver"
    subprocess.run(
        [
            CXX,
            "-std=c++17",
            "-Wall",
            "-Werror",
            "-o",
            str(exe),
            str(HERE / "access_db_index_driver.cpp"),
        ],
        check=True,
    )

    def run(*args):
        out = subprocess.run(
            [str(exe), *map(str, args)], check=True, capture_output=True, text=True
        )
        return out.stdout.splitlines()

    return run


def test_parse(driver):
    assert driver(
        "parse",
        "123",
        "123=45",
        str(TAG_37_A),
        "18446744073709551615",
        "18446744073709551616",
        "",
        "abc",
        "-1",
        " 5",
    ) == [
        "ok 123",
        "ok 123",
        f"ok {TAG_37_A}",
        "ok 18446744073709551615",
        "bad",
        "bad",
        "bad",
        "bad",
        "bad",
    ]


def test_v2_keeps_37_bit_tags_apart(driver, tmp_path):
    db = tmp_path / "v2.db"
    offsets = write_db(db, MAGIC_V2, [5, 4294967295, TAG_37_A, TAG_37_B, 900])
    assert driver("find", db, 5, 4294967295, TAG_37_A, TAG_37_B, 900) == [
        offsets[5],
        offsets[4294967295],
        offsets[TAG_37_A],
        offsets[TAG_37_B],
        offsets[900],
    ]
    assert driver("find", db, 6, TAG_37_A - 1, 0, "abc") == ["none"] * 4


def test_v2_many_entries(driver, tmp_path):
    db = tmp_path / "many.db"
    keys = [k * 7919 + (1 << 33) for k in range(500)]
    offsets = write_db(db, MAGIC_V2, keys)
    assert driver("find", db, *keys) == [offsets[k] for k in keys]
    assert driver("find", db, keys[0] - 1, keys[-1] + 1, keys[10] + 1) == ["none"] * 3


def test_v1_still_read(driver, tmp_path):
    db = tmp_path / "v1.db"
    offsets = write_db(db, MAGIC_V1, [0, 5, 4000000000, 4294967295])
    assert driver("find", db, 0, 5, 4000000000) == [
        offsets[0],
        offsets[5],
        offsets[4000000000],
    ]
    # The saturated key never matches, and wider tags don't wrap onto key 0.
    assert driver("find", db, 4294967295, TAG_37_A, 4294967296) == ["none"] * 3


def test_empty_and_unknown(driver, tmp_path):
    empty = tmp_path / "empty.db"
    write_db(empty, MAGIC_V2, [])
    assert driver("find", empty, 5) == ["none"]
    bad = tmp_path / "bad.db"
    bad.write_bytes(
        HEADER.pack(0x12345678, 1, 1, HEADER.size) + struct.pack("<QI", 5, 1000)
    )
    assert driver("find", bad, 5) == ["none"]
