"""Framing y transacciones seriales v1."""

import hmac
import re
import secrets
import time
from dataclasses import dataclass
from typing import Callable, Iterator, Protocol


BAUD = 115200
MAX_LINE_BYTES = 224
REQUEST_TIMEOUT_S = 20.0
BOOT_TIMEOUT_S = 6.0
HELLO_ATTEMPT_S = 1.0
RTC_MIN_EPOCH_S = 946684800
RTC_MAX_EPOCH_S = 4102444799
KEY_SIZE = 20
AUTH_PREFIX = b"TOKEN-HSM:v1:"
MAC_HEX = re.compile(r"[0-9a-f]{40}")
ERROR_REASONS = frozenset({
    "BAD_FRAME", "BAD_ARG", "UNKNOWN_CMD", "LOCKED", "BLOCKED", "BUSY", "DENIED",
    "TIMEOUT", "CANCELLED", "NOT_CONFIG", "ALREADY_PROVISIONED", "RTC",
    "STORAGE", "CRYPTO", "INTERNAL",
})
STATES = frozenset({
    "BOOT", "UNPROVISIONED", "LOCKED", "PIN_ENTRY", "UNLOCKED", "SHOW_TOTP",
    "WAIT_CONFIRMATION", "HMAC_PROCESSING", "BLOCKED", "CONFIG", "ERROR",
})


class ClientError(Exception):
    """Error apto para mostrar en el terminal."""


class ResponseTimeout(ClientError):
    """El plazo de la solicitud venció."""


class DeviceError(ClientError):
    """Respuesta ERR del token."""

    def __init__(self, reason: str) -> None:
        self.reason = reason
        super().__init__(f"El token rechazó la solicitud ({reason}).")


class Transport(Protocol):
    def read(self, size: int) -> bytes: ...
    def write(self, data: bytes) -> int: ...


@dataclass(frozen=True)
class Status:
    state: str
    rtc_valid: bool


@dataclass(frozen=True, repr=False)
class ProvisionMaterial:
    totp_key: bytes
    hmac_key: bytes
    salt: bytes
    verifier: bytes

    def __post_init__(self) -> None:
        if not (_usable_key(self.totp_key) and _usable_key(self.hmac_key)):
            raise ClientError("Las claves deben tener 20 bytes y ser no triviales.")
        if self.totp_key == self.hmac_key:
            raise ClientError("Las claves TOTP y HMAC deben ser distintas.")
        if len(self.salt) != 16 or len(self.verifier) != 32:
            raise ClientError("El salt o el verificador tienen un tamaño inválido.")

    def wire_fields(self) -> tuple[str, ...]:
        return (
            self.totp_key.hex(), self.hmac_key.hex(),
            self.salt.hex(), self.verifier.hex(),
        )


def _usable_key(key: bytes) -> bool:
    return len(key) == KEY_SIZE and len(set(key)) > 1


def auth_mac(key: bytes, request_id: str, nonce: str) -> bytes:
    return hmac.digest(key, AUTH_PREFIX + bytes.fromhex(request_id + nonce), "sha1")


class ProtocolClient:
    def __init__(
        self, transport: Transport, clock: Callable[[], float] = time.monotonic,
    ) -> None:
        self._transport = transport
        self._clock = clock
        self._line = bytearray()
        self._discard = False
        self._used_ids: set[str] = set()

    def _send(
        self, command: str, fields: tuple[str, ...], deadline: float,
    ) -> str:
        request_id = secrets.token_hex(8)
        while request_id in self._used_ids:
            request_id = secrets.token_hex(8)
        self._used_ids.add(request_id)
        frame = ",".join((command, request_id, *fields)).encode("ascii") + b"\n"
        if len(frame) - 1 > MAX_LINE_BYTES:
            raise ClientError("La solicitud supera el límite del protocolo v1.")
        if self._clock() >= deadline:
            raise ResponseTimeout("Venció el plazo de la solicitud.")
        try:
            count = self._transport.write(frame)
        except OSError:
            raise ClientError("Falló el envío por el puerto serie.") from None
        if count != len(frame):
            raise ClientError("El puerto serie envió una trama incompleta.")
        return request_id

    def _reply(self, request_id: str, deadline: float) -> Iterator[list[str]]:
        while self._clock() < deadline:
            try:
                byte = self._transport.read(1)
            except OSError:
                raise ClientError("Falló la lectura del puerto serie.") from None
            if self._clock() >= deadline:
                break
            if not byte:
                continue
            if byte != b"\n":
                if len(self._line) >= MAX_LINE_BYTES + 1:
                    self._discard = True
                if not self._discard:
                    self._line.extend(byte)
                continue

            line = bytes(self._line).removesuffix(b"\r")
            self._line.clear()
            discarded, self._discard = self._discard, False
            if discarded or len(line) > MAX_LINE_BYTES:
                continue
            if any(value < 33 or value > 126 for value in line):
                continue
            fields = line.decode("ascii").split(",")
            if len(fields) < 2 or fields[1] != request_id:
                continue
            if fields[0] == "ERR":
                if len(fields) != 3 or fields[2] not in ERROR_REASONS:
                    raise ClientError("El token devolvió una trama ERR inválida.")
                raise DeviceError(fields[2])
            yield fields
        raise ResponseTimeout("El token no respondió dentro del plazo.")

    def hello(self) -> None:
        deadline = self._clock() + BOOT_TIMEOUT_S
        while self._clock() < deadline:
            attempt_deadline = min(deadline, self._clock() + HELLO_ATTEMPT_S)
            try:
                request_id = self._send("HELLO", (), attempt_deadline)
                reply = next(self._reply(request_id, attempt_deadline))
            except ResponseTimeout:
                continue
            if reply != ["HELLO", request_id, "1"]:
                raise ClientError("El token no confirmó el protocolo v1.")
            return
        raise ResponseTimeout("El token no completó HELLO v1 dentro del plazo.")

    def status(self) -> Status:
        deadline = self._clock() + REQUEST_TIMEOUT_S
        request_id = self._send("STATUS", (), deadline)
        reply = next(self._reply(request_id, deadline))
        if (
            len(reply) != 4 or reply[0] != "STATUS"
            or reply[2] not in STATES or reply[3] not in {"0", "1"}
        ):
            raise ClientError("El token devolvió una trama STATUS inválida.")
        return Status(reply[2], reply[3] == "1")

    def _confirmed_reply(
        self, request_id: str, deadline: float, on_pending: Callable[[], None],
    ) -> list[str]:
        pending = False
        for reply in self._reply(request_id, deadline):
            if reply == ["PENDING", request_id]:
                if not pending:
                    pending = True
                    on_pending()
            else:
                if not pending:
                    raise ClientError("Faltó PENDING antes de la respuesta final.")
                return reply
        raise ResponseTimeout("La solicitud quedó sin respuesta final.")

    def authenticate(self, key: bytes, on_pending: Callable[[], None]) -> None:
        if not _usable_key(key):
            raise ClientError("La clave HMAC del archivo es inválida.")
        nonce = secrets.token_hex(16)
        deadline = self._clock() + REQUEST_TIMEOUT_S
        request_id = self._send("AUTH", (nonce,), deadline)
        reply = self._confirmed_reply(request_id, deadline, on_pending)
        if len(reply) != 3 or reply[0] != "MAC" or not MAC_HEX.fullmatch(reply[2]):
            raise ClientError("El token devolvió un MAC con formato inválido.")
        if not hmac.compare_digest(bytes.fromhex(reply[2]), auth_mac(key, request_id, nonce)):
            raise ClientError("El MAC recibido no coincide con el reto actual.")

    def _command_ok(
        self, command: str, fields: tuple[str, ...], on_pending: Callable[[], None],
    ) -> None:
        deadline = self._clock() + REQUEST_TIMEOUT_S
        request_id = self._send(command, fields, deadline)
        reply = self._confirmed_reply(request_id, deadline, on_pending)
        if reply != ["OK", request_id, command]:
            raise ClientError(f"El token devolvió una respuesta inválida para {command}.")

    def set_time(self, epoch_s: int, on_pending: Callable[[], None]) -> None:
        if not RTC_MIN_EPOCH_S <= epoch_s <= RTC_MAX_EPOCH_S:
            raise ClientError("La hora de la PC está fuera del rango UTC 2000–2099.")
        self._command_ok("TIME", (str(epoch_s),), on_pending)

    def provision(
        self, material: ProvisionMaterial, on_pending: Callable[[], None],
    ) -> None:
        self._command_ok("PROVISION", material.wire_fields(), on_pending)
