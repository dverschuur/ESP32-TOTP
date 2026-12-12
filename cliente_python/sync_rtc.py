"""Sincroniza el RTC en CONFIG con confirmación física."""

import time
from typing import Sequence

from .cli import connect, parser, run


def _synchronize(port: str) -> None:
    with connect(port) as token:
        print("Se usará la hora UTC de la PC al enviar la solicitud.", flush=True)
        token.set_time(
            int(time.time()),
            lambda: print("Pulsa confirmar en el token para ajustar el RTC.", flush=True),
        )
    print("El token confirmó el ajuste y su lectura de verificación.")


def main(argv: Sequence[str] | None = None) -> int:
    args = parser("Ajuste UTC del RTC en CONFIG autenticado.").parse_args(argv)
    return run(lambda: _synchronize(args.port))


if __name__ == "__main__":
    raise SystemExit(main())
