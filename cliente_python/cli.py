"""Entrada privada, apertura del puerto y errores de terminal."""

import argparse
import getpass
import sys
import warnings
from contextlib import contextmanager
from typing import Callable, Iterator

import serial

from .protocol import BAUD, ClientError, ProtocolClient


def parser(description: str) -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(description=description, allow_abbrev=False)
    result.add_argument("--port", required=True, help="Puerto del token, por ejemplo COM12.")
    return result


def secret_input(prompt: str) -> str:
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("error", getpass.GetPassWarning)
            return getpass.getpass(prompt)
    except (EOFError, getpass.GetPassWarning):
        raise ClientError("Usa una terminal que permita introducir datos sin eco.") from None


@contextmanager
def connect(port: str) -> Iterator[ProtocolClient]:
    try:
        connection = serial.Serial(
            port=None, baudrate=BAUD, bytesize=serial.EIGHTBITS,
            parity=serial.PARITY_NONE, stopbits=serial.STOPBITS_ONE,
            timeout=0.05, write_timeout=1.0,
        )
        # Mantener inactivas las líneas de control usadas para auto-reset.
        connection.dtr = False
        connection.rts = False
        connection.port = port
        connection.open()
    except (OSError, ValueError):
        raise ClientError(
            "No se pudo abrir el puerto serie. Verifica el puerto y cierra el monitor serie."
        ) from None
    with connection:
        client = ProtocolClient(connection)
        client.hello()
        yield client


def run(action: Callable[[], None]) -> int:
    try:
        action()
    except ClientError as error:
        print(str(error), file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("Operación interrumpida en la PC.", file=sys.stderr)
        return 130
    return 0
