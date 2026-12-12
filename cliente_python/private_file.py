"""Archivo local de recuperación TOTP y verificación HMAC."""

import base64
import json
import os
from pathlib import Path

from .protocol import ClientError, MAC_HEX, ProvisionMaterial


FORMAT_VERSION = 1
MAX_RECOVERY_BYTES = 1024


def _destination(path: Path) -> Path:
    path = path.expanduser()
    directory = path.parent.resolve(strict=True)
    project = Path(__file__).resolve().parents[1]
    if directory.is_relative_to(project) or any(
        (ancestor / ".git").exists() for ancestor in (directory, *directory.parents)
    ):
        raise ClientError("Guarda el archivo privado fuera de cualquier repositorio Git.")
    # Resolver solo el directorio mantiene el rechazo de enlaces en el destino.
    return directory / path.name


def write_recovery(path: Path, material: ProvisionMaterial) -> Path:
    payload = {
        "version": FORMAT_VERSION,
        "totp_base32": base64.b32encode(material.totp_key).decode("ascii"),
        "hmac_hex": material.hmac_key.hex(),
    }
    try:
        destination = _destination(path)
        if os.name == "nt":
            from .windows_file import create_private

            descriptor = create_private(destination)
        else:
            descriptor = os.open(
                destination, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600,
            )
        with os.fdopen(descriptor, "w", encoding="ascii") as stream:
            json.dump(payload, stream, indent=2)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
    except FileExistsError:
        raise ClientError("El archivo privado ya existe. Elige otro nombre.") from None
    except (OSError, RuntimeError, ValueError):
        raise ClientError(
            "No se pudo guardar el archivo privado. Usa una carpeta local existente "
            "con permisos de acceso; PROVISION requiere guardar primero el respaldo."
        ) from None
    return destination


def read_hmac_key(path: Path) -> bytes:
    try:
        with path.expanduser().open("rb") as stream:
            data = stream.read(MAX_RECOVERY_BYTES + 1)
        if len(data) > MAX_RECOVERY_BYTES:
            raise ValueError
        payload = json.loads(data)
        if not isinstance(payload, dict) or payload.get("version") != FORMAT_VERSION:
            raise ValueError
        key = payload.get("hmac_hex")
        if not isinstance(key, str) or not MAC_HEX.fullmatch(key):
            raise ValueError
        return bytes.fromhex(key)
    except (OSError, ValueError, RecursionError):
        raise ClientError("No se pudo leer una clave HMAC v1 del archivo privado.") from None
