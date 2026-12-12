"""Compila el harness con los módulos de dominio del firmware ESP32."""

import shutil
import subprocess
from pathlib import Path

import pytest


ROOT = Path(__file__).resolve().parents[1]


def run_checked(command: list[str]) -> str:
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=60)
    if result.returncode:
        pytest.fail(f"Falló {command} ({result.returncode})\n{result.stdout}{result.stderr}")
    return result.stdout


@pytest.fixture(scope="session")
def native_compiler() -> str:
    compiler = shutil.which("g++")
    if compiler is None:
        pytest.fail("Falta g++ con soporte C++17 en PATH")
    return compiler


@pytest.fixture(scope="session")
def phase1_harness(tmp_path_factory: pytest.TempPathFactory, native_compiler: str) -> Path:
    output = tmp_path_factory.mktemp("phase1") / "phase1.exe"
    run_checked([
        native_compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", "firmware_esp32", "-I", "tests/native/hal", "tests/native/phase1.cpp",
        "tests/native/phase1_backends.cpp", "firmware_esp32/crypto.cpp",
        "firmware_esp32/storage.cpp", "firmware_esp32/rtc.cpp", "firmware_esp32/rtc_wire.cpp",
        "-lcrypto", "-o", str(output),
    ])
    return output


@pytest.fixture(scope="session")
def phase2_harness(tmp_path_factory: pytest.TempPathFactory, native_compiler: str) -> Path:
    output = tmp_path_factory.mktemp("phase2") / "phase2.exe"
    run_checked([
        native_compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", "firmware_esp32", "-I", "tests/native/hal", "tests/native/phase2.cpp",
        "tests/native/phase1_backends.cpp", "firmware_esp32/crypto.cpp",
        "firmware_esp32/storage.cpp", "firmware_esp32/state_machine.cpp",
        "firmware_esp32/input.cpp", "-lcrypto", "-o", str(output),
    ])
    return output


@pytest.fixture(scope="session")
def phase3_harness(tmp_path_factory: pytest.TempPathFactory, native_compiler: str) -> Path:
    output = tmp_path_factory.mktemp("phase3") / "phase3.exe"
    run_checked([
        native_compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", "firmware_esp32", "tests/native/phase3.cpp",
        "tests/native/phase1_backends.cpp", "firmware_esp32/crypto.cpp",
        "firmware_esp32/storage.cpp", "firmware_esp32/state_machine.cpp",
        "firmware_esp32/protocol.cpp", "firmware_esp32/controller.cpp",
        "-lcrypto", "-o", str(output),
    ])
    return output


@pytest.fixture(scope="session")
def mega_harness(tmp_path_factory: pytest.TempPathFactory, native_compiler: str) -> Path:
    output = tmp_path_factory.mktemp("phase4") / "mega_lcd.exe"
    run_checked([
        native_compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", "tests/native/hal", "-I", "firmware_mega", "tests/native/mega_lcd.cpp",
        "firmware_mega/display_protocol.cpp", "firmware_mega/lcd_driver.cpp",
        "firmware_mega/matrix_driver.cpp", "-o", str(output),
    ])
    return output
