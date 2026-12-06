"""Tests for door_lock_logic.h and access_log_record.h, compiled on the host."""

import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CXX = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")

SUN, MON, TUE, SAT = 1, 2, 4, 64


def hm(text):
    h, m = text.split(":")
    return int(h) * 60 + int(m)


@pytest.fixture(scope="module")
def run(tmp_path_factory):
    if CXX is None:
        pytest.skip("no C++ compiler")
    exe = tmp_path_factory.mktemp("door") / "door_log_driver"
    subprocess.run(
        [CXX, "-std=c++17", "-Wall", "-Werror", "-o", str(exe)]
        + [str(HERE / "door_log_driver.cpp")],
        check=True,
    )

    def call(*args):
        out = subprocess.run(
            [str(exe), *map(str, args)], check=True, capture_output=True, text=True
        )
        return out.stdout.rstrip("\n")

    return call


def in_schedule(run, wday, time, *entries):
    spans = [f"{d},{hm(f)},{hm(t)}" for d, f, t in entries]
    return run("schedule", wday, hm(time), *spans) == "1"


@pytest.mark.parametrize(
    "wday,time,expected",
    [
        (2, "18:00", True),  # Tuesday, start is inside
        (2, "21:59", True),
        (2, "22:00", False),  # end is outside
        (2, "17:59", False),
        (3, "19:00", False),  # Wednesday
    ],
)
def test_same_day_span(run, wday, time, expected):
    assert in_schedule(run, wday, time, (TUE, "18:00", "22:00")) == expected


@pytest.mark.parametrize(
    "wday,time,expected",
    [
        (6, "23:00", True),  # Saturday evening
        (0, "01:59", True),  # Sunday morning, carried over from Saturday
        (0, "02:00", False),
        (0, "23:00", False),  # Sunday isn't in the days
        (1, "01:00", False),
    ],
)
def test_span_past_midnight(run, wday, time, expected):
    assert in_schedule(run, wday, time, (SAT, "22:00", "02:00")) == expected


def test_saturday_carries_into_sunday_across_week_wrap(run):
    assert in_schedule(run, 0, "00:30", (SAT, "23:00", "01:00"))


def test_several_entries(run):
    entries = ((TUE, "18:00", "22:00"), (SAT, "12:00", "18:00"))
    assert in_schedule(run, 6, "12:00", *entries)
    assert not in_schedule(run, 6, "11:59", *entries)


def test_no_entries(run):
    assert run("schedule", 2, 600) == "0"


@pytest.mark.parametrize(
    "days,start,end,ok",
    [
        (TUE, 0, 60, True),
        (0, 0, 60, False),  # no days
        (TUE, 60, 60, False),  # empty span
        (TUE, 0, 1440, False),  # past the end of the day
        (MON | 128, 0, 60, True),  # stray high bit with a real day
        (128, 0, 60, False),
    ],
)
def test_entry_valid(run, days, start, end, ok):
    assert run("valid", days, start, end) == ("1" if ok else "0")


def test_invalid_entry_never_matches(run):
    assert run("schedule", 2, hm("10:00"), f"0,{hm('00:00')},{hm('23:59')}") == "0"


@pytest.mark.parametrize(
    "lock_type,unlocked,energized",
    [
        (0, True, True),  # strike, fail-secure: power unlocks
        (0, False, False),
        (1, True, False),  # strike, fail-safe: power locks
        (1, False, True),
        (2, True, False),  # maglock: power locks
        (2, False, True),
        (3, True, True),  # pulse
        (3, False, False),
    ],
)
def test_output(run, lock_type, unlocked, energized):
    assert run("output", lock_type, int(unlocked)) == ("1" if energized else "0")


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
