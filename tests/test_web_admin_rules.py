"""Tests for components/web_admin/web_admin_rules.h, compiled on the host."""

import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).parent
CXX = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")


@pytest.fixture(scope="module")
def check(tmp_path_factory):
    if CXX is None:
        pytest.skip("no C++ compiler")
    exe = tmp_path_factory.mktemp("rules") / "web_admin_rules_driver"
    subprocess.run(
        [
            CXX,
            "-std=c++17",
            "-Wall",
            "-Werror",
            "-o",
            str(exe),
            str(HERE / "web_admin_rules_driver.cpp"),
        ],
        check=True,
    )

    def run(*args):
        out = subprocess.run(
            [str(exe), *args], check=True, capture_output=True, text=True
        )
        return out.stdout.strip()

    return run


@pytest.mark.parametrize("name", ["admin", "front-door", "a", "M.Bogo_2", "x" * 32])
def test_good_usernames(check, name):
    assert check("user", name) == "ok"


@pytest.mark.parametrize("name", ["", "x" * 33, "a b", "a:b", "é", "<script>", "a'b"])
def test_bad_usernames(check, name):
    assert check("user", name) != "ok"


@pytest.mark.parametrize(
    "password",
    ["correct horse", "Tr0ub4dor&3", "eight888", "x" * 63 + "y", "d00r-c0ntroller!"],
)
def test_good_passwords(check, password):
    assert check("pass", password, "admin", "admin") == "ok"


@pytest.mark.parametrize(
    "password,reason",
    [
        ("short7!", "at least 8"),
        ("x" * 64 + "y", "at most 64"),
        ("tab\there!", "printable"),
        ("Password", "too common"),
        ("12345678", "too common"),
        ("CHANGEME", "too common"),
        ("aaaaaaaaaa", "too common"),
    ],
)
def test_bad_passwords(check, password, reason):
    assert reason in check("pass", password, "admin", "admin")


def test_not_username_or_default(check):
    assert "username" in check("pass", "frontdoor", "FrontDoor", "admin")
    assert "default" in check("pass", "setup-pass", "admin", "Setup-Pass")
