from pathlib import Path

import pytest

from conftest import run_checked


@pytest.mark.parametrize("module", ["storage", "rtc", "wire"])
def test_phase1_firmware(phase1_harness: Path, module: str) -> None:
    run_checked([str(phase1_harness), module])


@pytest.mark.parametrize("scenario", ["penalties", "pin", "auth", "config", "input"])
def test_phase2_security(phase2_harness: Path, scenario: str) -> None:
    run_checked([str(phase2_harness), scenario])


@pytest.mark.parametrize("scenario", ["parser", "auth", "late", "config", "display", "saturated"])
def test_phase3_serial(phase3_harness: Path, scenario: str) -> None:
    run_checked([str(phase3_harness), scenario])


def test_mega_lcd_recovery(native_compiler: str, tmp_path: Path) -> None:
    output = tmp_path / "mega_lcd.exe"
    run_checked([
        native_compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
        "-I", "tests/native/hal", "-I", "firmware_mega", "tests/native/mega_lcd.cpp",
        "-o", str(output),
    ])
    run_checked([str(output)])
