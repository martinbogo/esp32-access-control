"""Tests for components/clock_data/aba_track2.h, compiled on the host.

The reference frame is MagTek's worked example for the message "123" in
"I/O Interface for TTL Magnetic Stripe Readers" (99875148), section 1: each
character as sent, least significant bit first, then odd parity.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CXX = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")

ZEROS = "0" * 22
START = "11010"  # 0xB
ONE = "10000"
TWO = "01000"
THREE = "11001"
END = "11111"  # 0xF
LRC_123 = "00100"  # 0x4
FRAME_123 = ZEROS + START + ONE + TWO + THREE + END + LRC_123 + ZEROS


@pytest.fixture(scope="module")
def decode(tmp_path_factory):
    if CXX is None:
        pytest.skip("no C++ compiler")
    exe = tmp_path_factory.mktemp("aba") / "aba_driver"
    subprocess.run(
        [
            CXX,
            "-std=c++17",
            "-Wall",
            "-Werror",
            "-o",
            str(exe),
            str(HERE / "aba_track2_driver.cpp"),
        ],
        check=True,
    )

    def run(*frames):
        out = subprocess.run(
            [str(exe), *frames], check=True, capture_output=True, text=True
        )
        rows = [line.split("|") for line in out.stdout.splitlines()]
        return [(status, data, reversed_ == "1") for status, data, reversed_ in rows]

    return run


def test_magtek_example(decode):
    assert decode(FRAME_123) == [("ok", "123", False)]


def test_reversed_swipe(decode):
    assert decode(FRAME_123[::-1]) == [("ok", "123", True)]


def test_no_leading_zeros(decode):
    assert decode(START + ONE + TWO + THREE + END + LRC_123) == [("ok", "123", False)]


def test_field_separator_prints_as_equals(decode):
    # 0xD with odd parity: bits 1,0,1,1 then parity 0. LRC = B ^ 1 ^ D ^ F = 8.
    frame = START + ONE + "10110" + END + "00010"
    assert decode(frame) == [("ok", "1=", False)]


def test_bad_lrc(decode):
    assert (
        decode(ZEROS + START + ONE + TWO + THREE + END + "10000")[0][0]
        == "LRC mismatch"
    )


def test_parity_error(decode):
    # "2" with its parity bit flipped.
    assert decode(ZEROS + START + ONE + "01001" + THREE + END + LRC_123)[0][0] == (
        "character parity error"
    )


def test_missing_end(decode):
    assert decode(ZEROS + START + ONE + TWO + THREE)[0][0] == "no end sentinel"


def test_no_start(decode):
    assert decode(ZEROS + ONE + TWO + ZEROS)[0][0] == "no start sentinel"
    assert decode("0" * 40)[0][0] == "no start sentinel"


def test_missing_lrc(decode):
    assert decode(START + ONE + END)[0][0] == "LRC mismatch"
