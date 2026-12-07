"""Tests for runtime_gpio_rules.h, compiled on the host."""

import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CXX = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")

NONE, NOT_ALLOWED, IN_USE = 0, 1, 2


@pytest.fixture(scope="module")
def check(tmp_path_factory):
    if CXX is None:
        pytest.skip("no C++ compiler")
    exe = tmp_path_factory.mktemp("rgpio") / "runtime_gpio_rules_driver"
    subprocess.run(
        [CXX, "-std=c++17", "-Wall", "-Werror", "-o", str(exe)]
        + [str(HERE / "runtime_gpio_rules_driver.cpp")],
        check=True,
    )

    def call(pin, allowed, used=()):
        args = [str(exe), "check", str(pin), ",".join(map(str, allowed))]
        args += [f"{p}={owner}" for p, owner in used]
        out = subprocess.run(args, check=True, capture_output=True, text=True)
        code, _, owner = out.stdout.rstrip("\n").partition(" ")
        return int(code), owner

    return call


J1 = (38, 39, 40, 41, 42)
DOOR_INPUTS = ((40, "binary_sensor Door Contact"), (41, "binary_sensor Exit Button"))


def test_free_allowed_pin(check):
    assert check(42, J1, DOOR_INPUTS) == (NONE, "")


def test_pin_not_allowed(check):
    assert check(21, J1, DOOR_INPUTS)[0] == NOT_ALLOWED


def test_pin_used_elsewhere_names_the_owner(check):
    assert check(40, J1, DOOR_INPUTS) == (IN_USE, "binary_sensor Door Contact")


def test_not_allowed_wins_over_in_use(check):
    # A pin outside the list is refused as such, even if something uses it.
    assert check(18, J1, ((18, "wiegand reader"),))[0] == NOT_ALLOWED


def test_no_used_pins(check):
    assert check(38, J1) == (NONE, "")


def test_single_allowed_pin(check):
    assert check(38, (38,)) == (NONE, "")
    assert check(39, (38,))[0] == NOT_ALLOWED
