"""Creación exclusiva con DACL protegida en el equipo Windows."""

import ctypes as c
import msvcrt
import os
from ctypes import wintypes as w
from pathlib import Path
from typing import Any, Callable


TOKEN_QUERY = 0x0008
TOKEN_USER = 1
DRIVE_REMOTE = 4
FILE_PERSISTENT_ACLS = 0x00000008
GENERIC_WRITE = 0x40000000
CREATE_NEW = 1
FILE_ATTRIBUTE_NORMAL = 0x80
SDDL_REVISION_1 = 1
ERROR_INSUFFICIENT_BUFFER = 122
INVALID_HANDLE_VALUE = c.c_void_p(-1).value

kernel = c.WinDLL("kernel32", use_last_error=True)
security = c.WinDLL("advapi32", use_last_error=True)


class SecurityAttributes(c.Structure):
    _fields_ = [
        ("length", w.DWORD),
        ("descriptor", c.c_void_p),
        ("inherit_handle", w.BOOL),
    ]


class SidAndAttributes(c.Structure):
    _fields_ = [("sid", c.c_void_p), ("attributes", w.DWORD)]


def _bind(
    library: c.WinDLL, name: str, result: type, *arguments: type,
) -> Callable[..., Any]:
    function = getattr(library, name)
    function.argtypes = arguments
    function.restype = result
    return function


get_current_process = _bind(kernel, "GetCurrentProcess", w.HANDLE)
close_handle = _bind(kernel, "CloseHandle", w.BOOL, w.HANDLE)
local_free = _bind(kernel, "LocalFree", c.c_void_p, c.c_void_p)
open_process_token = _bind(
    security, "OpenProcessToken", w.BOOL, w.HANDLE, w.DWORD, c.POINTER(w.HANDLE),
)
get_token_information = _bind(
    security, "GetTokenInformation", w.BOOL, w.HANDLE, c.c_int,
    c.c_void_p, w.DWORD, c.POINTER(w.DWORD),
)
sid_to_string = _bind(
    security, "ConvertSidToStringSidW", w.BOOL, c.c_void_p, c.POINTER(w.LPWSTR),
)
descriptor_from_text = _bind(
    security, "ConvertStringSecurityDescriptorToSecurityDescriptorW", w.BOOL,
    w.LPCWSTR, w.DWORD, c.POINTER(c.c_void_p), c.POINTER(w.DWORD),
)
get_volume_path = _bind(
    kernel, "GetVolumePathNameW", w.BOOL, w.LPCWSTR, w.LPWSTR, w.DWORD,
)
get_drive_type = _bind(kernel, "GetDriveTypeW", w.UINT, w.LPCWSTR)
get_volume_information = _bind(
    kernel, "GetVolumeInformationW", w.BOOL, w.LPCWSTR, w.LPWSTR, w.DWORD,
    c.POINTER(w.DWORD), c.POINTER(w.DWORD), c.POINTER(w.DWORD), w.LPWSTR, w.DWORD,
)
create_file = _bind(
    kernel, "CreateFileW", w.HANDLE, w.LPCWSTR, w.DWORD, w.DWORD,
    c.POINTER(SecurityAttributes), w.DWORD, w.DWORD, w.HANDLE,
)


def _user_sid() -> str:
    token = w.HANDLE()
    if not open_process_token(get_current_process(), TOKEN_QUERY, c.byref(token)):
        raise c.WinError(c.get_last_error())
    try:
        needed = w.DWORD()
        get_token_information(token, TOKEN_USER, None, 0, c.byref(needed))
        if c.get_last_error() != ERROR_INSUFFICIENT_BUFFER:
            raise c.WinError(c.get_last_error())
        buffer = c.create_string_buffer(needed.value)
        if not get_token_information(token, TOKEN_USER, buffer, needed, c.byref(needed)):
            raise c.WinError(c.get_last_error())
        sid = SidAndAttributes.from_buffer(buffer).sid
        text = w.LPWSTR()
        if not sid_to_string(sid, c.byref(text)):
            raise c.WinError(c.get_last_error())
        try:
            return text.value
        finally:
            local_free(c.cast(text, c.c_void_p))
    finally:
        close_handle(token)


def _require_local_acls(directory: Path) -> None:
    volume = c.create_unicode_buffer(32768)
    if not get_volume_path(str(directory), volume, len(volume)):
        raise c.WinError(c.get_last_error())
    flags = w.DWORD()
    if not get_volume_information(
        volume, None, 0, None, None, c.byref(flags), None, 0,
    ):
        raise c.WinError(c.get_last_error())
    if get_drive_type(volume) == DRIVE_REMOTE or not flags.value & FILE_PERSISTENT_ACLS:
        raise OSError("El volumen no ofrece ACL locales persistentes.")


def create_private(path: Path) -> int:
    _require_local_acls(path.parent)
    sid = _user_sid()
    descriptor = c.c_void_p()
    sddl = f"O:{sid}D:P(A;;FA;;;{sid})"
    if not descriptor_from_text(sddl, SDDL_REVISION_1, c.byref(descriptor), None):
        raise c.WinError(c.get_last_error())
    try:
        attributes = SecurityAttributes(c.sizeof(SecurityAttributes), descriptor, False)
        handle = create_file(
            str(path), GENERIC_WRITE, 0, c.byref(attributes), CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL, None,
        )
        if handle == INVALID_HANDLE_VALUE:
            raise c.WinError(c.get_last_error())
        try:
            return msvcrt.open_osfhandle(handle, os.O_WRONLY | os.O_BINARY)
        except OSError:
            close_handle(handle)
            raise
    finally:
        local_free(descriptor)
