"""Aprovisionamiento inicial v1 con respaldo de claves previo al envío."""

import base64
import hashlib
import re
import secrets
from pathlib import Path
from typing import Sequence

from .cli import connect, parser, run, secret_input
from .private_file import write_recovery
from .protocol import KEY_SIZE, ClientError, ProvisionMaterial


PIN_ITERATIONS = 10_000
PIN_SIZE = 4
SALT_SIZE = 16
VERIFIER_SIZE = 32
TOTP_BASE32 = re.compile(r"[A-Z2-7]{32}")


def decode_totp_seed(seed: str) -> bytes:
    if not seed.isascii():
        raise ClientError("La semilla debe usar el alfabeto Base32 ASCII A–Z y 2–7.")
    normalized = seed.replace(" ", "").upper()
    if TOTP_BASE32.fullmatch(normalized) is None:
        raise ClientError("La semilla Base32 v1 debe tener 32 caracteres de A–Z y 2–7.")
    key = base64.b32decode(normalized)
    if len(key) != KEY_SIZE or len(set(key)) < 2:
        raise ClientError("La semilla TOTP debe decodificar 20 bytes no triviales.")
    return key


def derive_pin_verifier(pin: str, salt: bytes) -> bytes:
    if len(pin) != PIN_SIZE or not pin.isascii() or not pin.isdecimal():
        raise ClientError(f"El PIN debe tener exactamente {PIN_SIZE} dígitos ASCII.")
    return hashlib.pbkdf2_hmac(
        "sha256", pin.encode("ascii"), salt, PIN_ITERATIONS, dklen=VERIFIER_SIZE,
    )


def _random_key(exclude: bytes | None = None) -> bytes:
    while True:
        key = secrets.token_bytes(KEY_SIZE)
        if key != exclude and len(set(key)) > 1:
            return key


def _provision(port: str, output: Path, source: str) -> None:
    if source == "import":
        totp_key = decode_totp_seed(secret_input("Semilla TOTP Base32: "))
    else:
        totp_key = _random_key()
    salt = secrets.token_bytes(SALT_SIZE)
    verifier = derive_pin_verifier(secret_input("PIN local de cuatro dígitos: "), salt)
    material = ProvisionMaterial(totp_key, _random_key(exclude=totp_key), salt, verifier)
    with connect(port) as token:
        recovery = write_recovery(output, material)
        print(f"Respaldo privado guardado en {recovery}.", flush=True)
        token.provision(
            material, lambda: print("Confirma físicamente el aprovisionamiento inicial.", flush=True),
        )
    print("Aprovisionamiento inicial confirmado.")


def main(argv: Sequence[str] | None = None) -> int:
    command_line = parser("Aprovisionamiento inicial en CONFIG físico.")
    command_line.add_argument(
        "--output", required=True, type=Path, help="Archivo privado nuevo, fuera de Git y Drive.",
    )
    command_line.add_argument(
        "--totp-source", choices=("generate", "import"), default="generate",
        help="Generar una semilla o introducir una existente sin eco.",
    )
    command_line.add_argument(
        "--totp-algorithm", type=str.upper, choices=("SHA1",), default="SHA1",
        help="Algoritmo TOTP del origen, si se conoce.",
    )
    command_line.add_argument(
        "--totp-digits", type=int, choices=(6,), default=6,
        help="Cantidad de dígitos TOTP del origen.",
    )
    command_line.add_argument(
        "--totp-period", type=int, choices=(30,), default=30,
        help="Período TOTP del origen, en segundos.",
    )
    args = command_line.parse_args(argv)
    return run(lambda: _provision(args.port, args.output, args.totp_source))


if __name__ == "__main__":
    raise SystemExit(main())
