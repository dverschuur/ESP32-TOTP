import base64
import hashlib
import json
import os
import stat
from collections import deque
from pathlib import Path
from typing import Callable

import pytest
import serial

from cliente_python import cli, client, provision, sync_rtc
from cliente_python.private_file import read_hmac_key, write_recovery
from cliente_python.protocol import (
    ClientError, DeviceError, ProtocolClient, ProvisionMaterial, ResponseTimeout,
    auth_mac,
)


# Vectores públicos y secuencias sintéticas para un token simulado.
TOTP = b"12345678901234567890"
HMAC = bytes(range(20))
SALT = bytes(range(16))
PIN = "0123"
BASE32 = base64.b32encode(TOTP).decode("ascii")
EPOCH = 1_700_000_000


class FakeSerial:
    def __init__(self, handler: Callable | None = None) -> None:
        self.now = 0.0
        self.writes: list[bytes] = []
        self.input: deque[tuple[float, int]] = deque()
        self.handler = handler
        self.step_s = 0.001
        self.port: str | None = None
        self.dtr = True
        self.rts = True

    def open(self) -> None:
        assert self.port == "TEST" and not self.dtr and not self.rts

    def clock(self) -> float:
        return self.now

    def feed(self, data: bytes | str, *, at_s: float | None = None) -> None:
        if isinstance(data, str):
            data = data.encode("ascii")
        delivery = self.now if at_s is None else at_s
        self.input.extend((delivery, value) for value in data)

    def read(self, size: int) -> bytes:
        assert size == 1
        self.now += self.step_s
        if self.input and self.input[0][0] <= self.now:
            return bytes([self.input.popleft()[1]])
        self.now += 0.049
        return b""

    def write(self, data: bytes) -> int:
        self.writes.append(data)
        verb, request_id, *body = data.decode("ascii").removesuffix("\n").split(",")
        if verb == "HELLO":
            self.feed(f"HELLO,{request_id},1\n")
        elif self.handler:
            self.handler(self, verb, request_id, body)
        return len(data)

    def __enter__(self) -> "FakeSerial":
        return self

    def __exit__(self, *exception: object) -> None:
        pass


def mount_serial(monkeypatch: pytest.MonkeyPatch, fake: FakeSerial) -> None:
    def open_serial(**kwargs: object) -> FakeSerial:
        assert kwargs["port"] is None
        assert kwargs["baudrate"] == 115200
        assert kwargs["bytesize"] == serial.EIGHTBITS
        assert kwargs["parity"] == serial.PARITY_NONE
        assert kwargs["stopbits"] == serial.STOPBITS_ONE
        return fake

    monkeypatch.setattr(cli.serial, "Serial", open_serial)
    monkeypatch.setattr(cli, "ProtocolClient", lambda transport: ProtocolClient(transport, fake.clock))


def test_status_ignores_boot_lines_oversize_and_wrong_id(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str],
) -> None:
    def handler(port: FakeSerial, verb: str, request_id: str, fields: list[str]) -> None:
        assert (verb, fields) == ("STATUS", [])
        port.feed(b"\xFF BOOT\r\n" + b"x" * 400 + b"\n")
        port.feed("STATUS,deadbeef00000000,LOCKED,0\n")
        port.feed(f"STATUS,{request_id},SHOW_TOTP,1\r\n")

    port = FakeSerial(handler)
    mount_serial(monkeypatch, port)
    assert client.main(["--port", "TEST", "status"]) == 0
    assert capsys.readouterr().out == "Estado SHOW_TOTP. RTC válido.\n"
    assert len(port.writes) == 2


def test_hello_retries_with_new_id_after_boot_delay(monkeypatch: pytest.MonkeyPatch) -> None:
    class BootingSerial(FakeSerial):
        def write(self, data: bytes) -> int:
            if not self.writes:
                self.writes.append(data)
                self.feed("rst:0x1 POWERON\r\n")
                return len(data)
            return super().write(data)

    ids = iter(["0123456789abcdef", "0123456789abcdef", "1234567890abcdef"])
    monkeypatch.setattr(provision.secrets, "token_hex", lambda _size: next(ids))
    port = BootingSerial()
    ProtocolClient(port, port.clock).hello()
    assert len(port.writes) == 2
    assert port.writes[0] != port.writes[1]


def test_auth_verifies_mac_and_prints_only_confirmation(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str],
) -> None:
    path = write_recovery(tmp_path / "token.json", ProvisionMaterial(TOTP, HMAC, SALT, bytes(32)))
    seen = []

    def handler(port: FakeSerial, verb: str, request_id: str, fields: list[str]) -> None:
        assert verb == "AUTH" and len(fields) == 1
        assert len(request_id) == 16 and len(fields[0]) == 32
        mac = auth_mac(HMAC, request_id, fields[0]).hex()
        seen.append(mac)
        port.feed("PENDING,deadbeef00000000\n")
        port.feed(f"PENDING,{request_id}\r\nPENDING,{request_id}\n")
        port.feed(f"MAC,{request_id},{mac}\n")

    port = FakeSerial(handler)
    mount_serial(monkeypatch, port)
    assert client.main(["--port", "TEST", "auth", "--key-file", str(path)]) == 0
    output = capsys.readouterr()
    assert output.out.count("Pulsa confirmar") == 1
    assert "Autenticación HMAC verificada." in output.out
    assert seen[0] not in output.out and HMAC.hex() not in output.out
    assert not output.err


@pytest.mark.parametrize("reason", ["LOCKED", "BLOCKED", "CANCELLED", "TIMEOUT", "BUSY"])
def test_auth_rejections(reason: str) -> None:
    def handler(port: FakeSerial, _verb: str, request_id: str, _fields: list[str]) -> None:
        if reason in {"CANCELLED", "TIMEOUT"}:
            port.feed(f"PENDING,{request_id}\n")
        port.feed(f"ERR,{request_id},{reason}\n")

    port = FakeSerial(handler)
    with pytest.raises(DeviceError) as error:
        ProtocolClient(port, port.clock).authenticate(HMAC, lambda: None)
    assert error.value.reason == reason


@pytest.mark.parametrize("kind", ["no_pending", "wrong_key", "wrong_size", "wrong_case"])
def test_auth_rejects_invalid_success(kind: str) -> None:
    def handler(port: FakeSerial, _verb: str, request_id: str, fields: list[str]) -> None:
        if kind != "no_pending":
            port.feed(f"PENDING,{request_id}\n")
        mac = auth_mac(TOTP if kind == "wrong_key" else HMAC, request_id, fields[0]).hex()
        if kind == "wrong_size":
            mac = mac[:-1]
        if kind == "wrong_case":
            mac = "A" + mac[1:]
        port.feed(f"MAC,{request_id},{mac}\n")

    port = FakeSerial(handler)
    with pytest.raises(ClientError):
        ProtocolClient(port, port.clock).authenticate(HMAC, lambda: None)


def test_auth_discards_old_mac_even_if_relabelled() -> None:
    sent: list[tuple[str, str, str]] = []

    def handler(port: FakeSerial, _verb: str, request_id: str, fields: list[str]) -> None:
        nonce = fields[0]
        mac = auth_mac(HMAC, request_id, nonce).hex()
        port.feed(f"PENDING,{request_id}\n")
        if sent:
            old_id, _, mac = sent[0]
            port.feed(f"MAC,{old_id},{mac}\n")
        sent.append((request_id, nonce, mac))
        port.feed(f"MAC,{request_id},{mac}\n")

    port = FakeSerial(handler)
    token = ProtocolClient(port, port.clock)
    token.authenticate(HMAC, lambda: None)
    with pytest.raises(ClientError, match="no coincide"):
        token.authenticate(HMAC, lambda: None)
    assert sent[0][0] != sent[1][0] and sent[0][1] != sent[1][1]


@pytest.mark.parametrize("mode", ["silent", "noise", "late"])
def test_auth_deadline_does_not_move(mode: str) -> None:
    def handler(port: FakeSerial, _verb: str, request_id: str, fields: list[str]) -> None:
        if mode == "silent":
            return
        port.feed(f"PENDING,{request_id}\n")
        if mode == "noise":
            port.feed("MAC,deadbeef00000000," + "0" * 40 + "\n")
            port.feed(f"PENDING,{request_id}\n" * 2000)
        else:
            mac = auth_mac(HMAC, request_id, fields[0]).hex()
            port.feed(f"MAC,{request_id},{mac}\n", at_s=20.001)

    port = FakeSerial(handler)
    with pytest.raises(ResponseTimeout):
        ProtocolClient(port, port.clock).authenticate(HMAC, lambda: None)
    assert 20 <= port.now <= 20.05
    assert len(port.writes) == 1


@pytest.mark.parametrize("source", ["generate", "import"])
def test_provision_backs_up_both_keys_before_sending(
    source: str, tmp_path: Path, monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
) -> None:
    file = tmp_path / "token.private.json"
    values = ([TOTP] if source == "generate" else []) + [SALT, TOTP, HMAC]
    random_data = iter(values)

    def random_bytes(size: int) -> bytes:
        value = next(random_data)
        assert len(value) == size
        return value

    seed = " ".join(BASE32[i:i + 4].lower() for i in range(0, len(BASE32), 4))
    inputs = iter([seed, PIN] if source == "import" else [PIN])
    monkeypatch.setattr(provision.secrets, "token_bytes", random_bytes)
    monkeypatch.setattr(cli.getpass, "getpass", lambda _prompt: next(inputs))
    verifier = hashlib.pbkdf2_hmac("sha256", PIN.encode("ascii"), SALT, 10_000, 32)

    def handler(port: FakeSerial, verb: str, request_id: str, fields: list[str]) -> None:
        assert verb == "PROVISION"
        assert len(port.writes[-1]) == 207  # 206 bytes y LF.
        assert fields == [TOTP.hex(), HMAC.hex(), SALT.hex(), verifier.hex()]
        assert read_hmac_key(file) == HMAC
        contents = json.loads(file.read_text("ascii"))
        assert contents == {"version": 1, "totp_base32": BASE32, "hmac_hex": HMAC.hex()}
        port.feed(f"PENDING,{request_id}\nOK,{request_id},PROVISION\n")

    port = FakeSerial(handler)
    # token_hex usa token_bytes internamente. Los identificadores no son parte del fixture.
    monkeypatch.setattr(provision.secrets, "token_hex", lambda size: next(ids))
    ids = iter(["0123456789abcdef", "1234567890abcdef"])
    mount_serial(monkeypatch, port)
    assert provision.main([
        "--port", "TEST", "--output", str(file), "--totp-source", source,
    ]) == 0
    terminal = capsys.readouterr()
    assert "Aprovisionamiento inicial confirmado." in terminal.out
    assert not terminal.err
    assert all(value not in terminal.out for value in (BASE32, HMAC.hex(), verifier.hex()))


@pytest.mark.parametrize("seed", [
    BASE32[:-1], BASE32 + "A", "0" + BASE32[1:], BASE32 + "=",
    "ſ" + BASE32[1:], "A" * 32,
])
def test_bad_seed_refused_before_opening_serial(
    seed: str, tmp_path: Path, monkeypatch: pytest.MonkeyPatch,
) -> None:
    target = tmp_path / "bad.json"
    monkeypatch.setattr(cli.getpass, "getpass", lambda _prompt: seed)
    monkeypatch.setattr(cli.serial, "Serial", lambda **kwargs: pytest.fail("Puerto abierto"))
    assert provision.main([
        "--port", "TEST", "--output", str(target), "--totp-source", "import",
    ]) == 1
    assert not target.exists()


@pytest.mark.parametrize("option,value", [
    ("--totp-algorithm", "SHA256"), ("--totp-digits", "8"), ("--totp-period", "60"),
])
def test_incompatible_totp_parameters_fail_before_a_secret_prompt(
    option: str, value: str, tmp_path: Path, monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(cli.getpass, "getpass", lambda _prompt: pytest.fail("Pidió la semilla"))
    with pytest.raises(SystemExit) as result:
        provision.main([
            "--port", "TEST", "--output", str(tmp_path / "token.json"),
            "--totp-source", "import", option, value,
        ])
    assert result.value.code == 2


def test_existing_backup_never_overwritten_or_transmitted(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch,
) -> None:
    target = tmp_path / "exists.json"
    target.write_text("archivo de otra sesión", encoding="utf-8")
    monkeypatch.setattr(cli.getpass, "getpass", lambda _prompt: PIN)
    port = FakeSerial(lambda *_: pytest.fail("Envió PROVISION"))
    mount_serial(monkeypatch, port)
    assert provision.main(["--port", "TEST", "--output", str(target)]) == 1
    assert target.read_text("utf-8") == "archivo de otra sesión"
    assert len(port.writes) == 1


def test_provision_keeps_backup_if_response_is_lost(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch,
) -> None:
    target = tmp_path / "new.private.json"
    monkeypatch.setattr(cli.getpass, "getpass", lambda _prompt: PIN)
    port = FakeSerial()
    mount_serial(monkeypatch, port)
    assert provision.main(["--port", "TEST", "--output", str(target)]) == 1
    assert target.exists()
    assert len(port.writes) == 2


def test_recovery_has_os_permissions_and_guards_repo(tmp_path: Path) -> None:
    material = ProvisionMaterial(TOTP, HMAC, SALT, bytes(32))
    target = write_recovery(tmp_path / "new.private.json", material)
    if os.name == "nt":
        check_windows_acl(target)
    else:
        assert stat.S_IMODE(target.stat().st_mode) == 0o600
    repo_dir = Path(__file__).resolve().parents[1]
    with pytest.raises(ClientError, match="fuera"):
        write_recovery(repo_dir / "tmp.private.json", material)


def check_windows_acl(target: Path) -> None:
    import ctypes as c
    from ctypes import wintypes as w

    from cliente_python.windows_file import _user_sid, local_free

    security = c.WinDLL("advapi32", use_last_error=True)
    get_security = security.GetFileSecurityW
    get_security.argtypes = [
        w.LPCWSTR, w.DWORD, c.c_void_p, w.DWORD, c.POINTER(w.DWORD),
    ]
    get_security.restype = w.BOOL
    buffer = c.create_string_buffer(1024)
    size = w.DWORD()
    assert get_security(str(target), 4, buffer, len(buffer), c.byref(size))
    to_sddl = security.ConvertSecurityDescriptorToStringSecurityDescriptorW
    to_sddl.argtypes = [
        c.c_void_p, w.DWORD, w.DWORD, c.POINTER(w.LPWSTR), c.POINTER(w.DWORD),
    ]
    to_sddl.restype = w.BOOL
    text = w.LPWSTR()
    assert to_sddl(buffer, 1, 4, c.byref(text), None)
    try:
        sid = _user_sid()
        account = {"S-1-5-18": "SY", "S-1-5-19": "LS", "S-1-5-20": "NS"}.get(sid, sid)
        assert text.value == f"D:P(A;;FA;;;{account})"
    finally:
        local_free(c.cast(text, c.c_void_p))


def test_time_uses_pc_utc_and_requires_matching_ack(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str],
) -> None:
    monkeypatch.setattr(sync_rtc.time, "time", lambda: EPOCH + 0.95)

    def handler(port: FakeSerial, verb: str, request_id: str, fields: list[str]) -> None:
        assert verb == "TIME" and fields == [str(EPOCH)]
        port.feed(f"PENDING,{request_id}\r\nOK,{request_id},TIME\n")

    port = FakeSerial(handler)
    mount_serial(monkeypatch, port)
    assert sync_rtc.main(["--port", "TEST"]) == 0
    assert "lectura de verificación" in capsys.readouterr().out

    invalid = FakeSerial(lambda *_: pytest.fail("Envió TIME fuera de rango"))
    with pytest.raises(ClientError, match="fuera del rango"):
        ProtocolClient(invalid, invalid.clock).set_time(0, lambda: None)
    assert not invalid.writes


def test_hello_rejects_incompatible_version() -> None:
    class OlderSerial(FakeSerial):
        def write(self, data: bytes) -> int:
            request_id = data.decode("ascii").strip().split(",")[1]
            self.writes.append(data)
            self.feed(f"HELLO,{request_id},0\n")
            return len(data)

    port = OlderSerial()
    with pytest.raises(ClientError, match="protocolo v1"):
        ProtocolClient(port, port.clock).hello()


@pytest.mark.parametrize("status", ["LOCKED,2", "UNRECOGNIZED,1"])
def test_status_rejects_invalid_fields(status: str) -> None:
    def handler(port: FakeSerial, _verb: str, request_id: str, _fields: list[str]) -> None:
        port.feed(f"STATUS,{request_id},{status}\n")

    port = FakeSerial(handler)
    with pytest.raises(ClientError, match="STATUS inválida"):
        ProtocolClient(port, port.clock).status()


@pytest.mark.parametrize("command", ["PROVISION", "TIME"])
@pytest.mark.parametrize("reply_error", ["no_pending", "wrong_verb"])
def test_config_commands_reject_unconfirmed_or_mismatched_ack(
    command: str, reply_error: str,
) -> None:
    other = "TIME" if command == "PROVISION" else "PROVISION"

    def handler(port: FakeSerial, verb: str, request_id: str, _fields: list[str]) -> None:
        assert verb == command
        if reply_error == "wrong_verb":
            port.feed(f"PENDING,{request_id}\nOK,{request_id},{other}\n")
        else:
            port.feed(f"OK,{request_id},{command}\n")

    port = FakeSerial(handler)
    token = ProtocolClient(port, port.clock)
    with pytest.raises(ClientError, match="PENDING|respuesta inválida"):
        if command == "PROVISION":
            token.provision(ProvisionMaterial(TOTP, HMAC, SALT, bytes(32)), lambda: None)
        else:
            token.set_time(EPOCH, lambda: None)


def test_busy_port_and_short_write_exit_nonzero(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str],
) -> None:
    def busy_port(**kwargs: object) -> FakeSerial:
        raise serial.SerialException("port busy")

    monkeypatch.setattr(cli.serial, "Serial", busy_port)
    assert client.main(["--port", "TEST", "status"]) == 1
    assert "cierra el monitor serie" in capsys.readouterr().err
    port = FakeSerial()
    monkeypatch.setattr(port, "write", lambda _data: 1)
    with pytest.raises(ClientError, match="incompleta"):
        ProtocolClient(port, port.clock).status()


@pytest.mark.parametrize("module", [client, provision, sync_rtc])
def test_cli_help(module: object, capsys: pytest.CaptureFixture[str]) -> None:
    with pytest.raises(SystemExit) as result:
        module.main(["--help"])
    assert result.value.code == 0
    assert "--port" in capsys.readouterr().out
