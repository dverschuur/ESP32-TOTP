"""Consulta el estado y verifica retos HMAC en la terminal."""

from pathlib import Path
from typing import Sequence

from .cli import connect, parser, run
from .private_file import read_hmac_key


def _status(port: str) -> None:
    with connect(port) as token:
        status = token.status()
    print(f"Estado {status.state}. RTC {'válido' if status.rtc_valid else 'inválido'}.")


def _authenticate(port: str, key_file: Path) -> None:
    key = read_hmac_key(key_file)
    with connect(port) as token:
        token.authenticate(
            key, lambda: print("Pulsa confirmar en el token para autorizar el reto.", flush=True),
        )
    print("Autenticación HMAC verificada.")


def main(argv: Sequence[str] | None = None) -> int:
    command_line = parser("Estado y autenticación HMAC del token v1.")
    commands = command_line.add_subparsers(dest="command", required=True)
    commands.add_parser("status", help="Consultar estado del token y validez del RTC.")
    auth = commands.add_parser("auth", help="Autenticar un reto con confirmación física.")
    auth.add_argument("--key-file", required=True, type=Path, help="Archivo privado del token.")
    args = command_line.parse_args(argv)
    if args.command == "status":
        return run(lambda: _status(args.port))
    return run(lambda: _authenticate(args.port, args.key_file))


if __name__ == "__main__":
    raise SystemExit(main())
