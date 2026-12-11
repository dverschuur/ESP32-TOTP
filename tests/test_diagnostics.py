"""Verifica que los respaldos conserven el contenido del laboratorio previo."""

from hashlib import sha256
from pathlib import Path

import pytest


DIAGNOSTICS = Path(__file__).parent / "diagnostics"


@pytest.mark.parametrize(
    ("sketch", "expected"),
    [
        ("esp32/totp_uart/totp_uart.ino",
         "63f4b26db2779cfb1e8aa20f37d5018a3d63dfd578c6f5ad85a7c1eb5e875172"),
        ("mega/lcd_uart/lcd_uart.ino",
         "a21bdec7b4c2e671b273daf772352d3e31eb98f2bb4c17678c5db9ceff4b3462"),
    ],
)
def test_laboratory_backup(sketch: str, expected: str) -> None:
    # Git puede convertir finales de línea entre Windows y Linux.
    content = (DIAGNOSTICS / sketch).read_bytes().replace(b"\r\n", b"\n")
    assert sha256(content).hexdigest() == expected
