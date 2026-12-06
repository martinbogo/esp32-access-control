"""Tests for access_log_record.h, compiled on the host."""

import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CXX = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")


@pytest.fixture(scope="module")
def run(tmp_path_factory):
    if CXX is None:
        pytest.skip("no C++ compiler")
    exe = tmp_path_factory.mktemp("log") / "access_log_record_driver"
    subprocess.run(
        [CXX, "-std=c++17", "-Wall", "-Werror", "-o", str(exe)]
        + [str(HERE / "access_log_record_driver.cpp")],
        check=True,
    )

    def call(*args):
        out = subprocess.run(
            [str(exe), *map(str, args)], check=True, capture_output=True, text=True
        )
        return out.stdout.rstrip("\n")

    return call


def h10301_frame(facility, card):
    body = (facility << 16) | card  # 24 bits
    first, last = body >> 12, body & 0xFFF
    even = first.bit_count() % 2  # makes the first 13 bits even
    odd = 1 - last.bit_count() % 2  # makes the last 13 bits odd
    return (even << 25) | (body << 1) | odd


@pytest.mark.parametrize("facility,card", [(71, 16159), (0, 0), (255, 65535), (1, 2)])
def test_h10301(run, facility, card):
    assert run("h10301", h10301_frame(facility, card)) == f"{facility} {card} 1"


def test_h10301_bad_parity(run):
    assert run("h10301", h10301_frame(71, 16159) ^ 1).endswith(" 0")


@pytest.mark.parametrize(
    "text,expected",
    [
        ("plain", "plain"),
        ("a,b", '"a,b"'),
        ('say "hi"', '"say ""hi"""'),
        ("=1+1", "'=1+1"),
        ("+1", "'+1"),
        ("-x", "'-x"),
        ("@sum", "'@sum"),
        ("=a,b", '"\'=a,b"'),
        ("", ""),
    ],
)
def test_csv_field(run, text, expected):
    assert run("csv", text) == expected


def test_event_fields_truncate(run):
    out = run("event", "r" * 20, "w" * 40, "t" * 60).split("|")
    assert out[0] == "104"
    assert out[1] == "r" * 11
    assert out[2] == "w" * 27
    assert out[3] == "t" * 47
    assert out[4] == "1"  # has a card, epoch time
