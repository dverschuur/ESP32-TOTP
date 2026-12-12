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


@pytest.mark.parametrize("scenario", ["parser", "timeout", "lcd", "matrix"])
def test_phase4_mega(mega_harness: Path, scenario: str) -> None:
    run_checked([str(mega_harness), scenario])
