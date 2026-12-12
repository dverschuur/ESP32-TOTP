import hashlib
import hmac
import struct
import zlib
from pathlib import Path

from cliente_python.protocol import auth_mac
from cliente_python.provision import derive_pin_verifier
from conftest import run_checked


def test_rfc_vectors_and_python_interoperability(phase1_harness: Path) -> None:
    lines = run_checked([str(phase1_harness), "crypto"]).splitlines()
    assert lines[0] == "b617318655057264e28bc0b6fb378c8ef146be00"
    assert lines[1] == hmac.new(bytes(range(20)), b"TOKEN-HSM:v1:" + bytes(range(24)),
                                "sha1").hexdigest()
    assert lines[1] == auth_mac(bytes(range(20)), bytes(range(8)).hex(),
                               bytes(range(8, 24)).hex()).hex()
    assert lines[2] == hashlib.pbkdf2_hmac("sha256", b"0123", bytes(range(16)),
                                           10_000, 32).hex()
    assert lines[2] == derive_pin_verifier("0123", bytes(range(16))).hex()

    known = {
        59: "287082",
        1111111109: "081804",
        1111111111: "050471",
        1234567890: "005924",
        2000000000: "279037",
        20000000000: "353130",
    }
    cases = [*known, 0, 60, 2**64 - 1]
    assert len(lines[3:]) == len(cases)
    for row, epoch_s in zip(lines[3:], cases):
        code, step, remaining = row.split()
        counter, elapsed = divmod(epoch_s, 30)
        mac = hmac.new(b"12345678901234567890", counter.to_bytes(8, "big"), "sha1").digest()
        offset = mac[-1] & 0x0F
        number = int.from_bytes(mac[offset:offset + 4], "big") & 0x7FFFFFFF
        assert code == f"{number % 1_000_000:06d}"
        if epoch_s in known:
            assert code == known[epoch_s]
        assert (int(step), int(remaining)) == (counter, 30 - elapsed)


def test_storage_layout_and_crc_against_python(phase1_harness: Path) -> None:
    actual = bytes.fromhex(run_checked([str(phase1_harness), "storage_fixture"]))
    expected = (
        struct.pack("<IHH", 0x544F4B4E, 1, 1)
        + bytes(range(20)) + bytes(range(20, 40)) + bytes(range(16))
        + bytes(range(32)) + struct.pack("<HHI", 0, 3, 120)
    )
    expected += struct.pack("<I", zlib.crc32(expected))
    assert len(actual) == len(expected) == 108
    assert actual == expected
