"""A private loopback peer exercises a test-only executable with a fake USB bridge."""
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time

EXE = Path(sys.argv[1]).resolve()
if EXE.stem != "phone_fixture":
    raise SystemExit("Only the test fixture may be run")
OFFER = bytes.fromhex("00 03 00 06 00 01 00 01 00 06")
ADDRESS = ("127.0.0.1", 5277)
CLEAN = {key: value for key, value in os.environ.items() if key.upper() not in {
    "ADB_SERVER_SOCKET", "ANDROID_ADB_SERVER_ADDRESS", "ANDROID_ADB_SERVER_PORT",
    "ANDROID_SERIAL", "EV_FAKE_ADB"}}


def reply(major=1, minor=7, status=0, extra=b""):
    return struct.pack(">BBHHHHH", 0, 3, 8 + len(extra), 2, major, minor, status) + extra


def start(folder, line="CHECK", **env):
    p = subprocess.Popen([str(EXE)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, cwd=folder, env={**CLEAN, **env})
    p.stdin.write((line + "\n\n").encode())
    p.stdin.close()
    return p


def finish(p, folder, expected, code=0, actions="open\nclose\n"):
    p.wait(timeout=12)
    out = p.stdout.read().decode()
    p.stdout.close()
    events = Path(folder) / "bridge-events.txt"
    actual = events.read_text() if events.exists() else ""
    assert actual == actions, (actual, actions, out)
    assert "FAKE_ADB" not in out and "TEST_SECRET" not in out, out
    assert "USE AT YOUR OWN RISK" in out, out
    assert expected in out and p.returncode == code, (out, code, p.returncode)


def test_no_forward():
    for line in ["", "Y", "check", "CHECK extra", "CHECK" * 30]:
        with tempfile.TemporaryDirectory() as d:
            finish(start(d, line), d, "Cancelled", actions="")
    for key in ("ADB_SERVER_SOCKET", "ANDROID_ADB_SERVER_ADDRESS",
                "ANDROID_ADB_SERVER_PORT", "ANDROID_SERIAL"):
        with tempfile.TemporaryDirectory() as d:
            finish(start(d, **{key: "TEST_SECRET"}), d, "RESULT=FORWARD_FAILED", 2, "")
    with tempfile.TemporaryDirectory() as d:
        finish(start(d, EV_FAKE_ADB="refuse"), d, "RESULT=FORWARD_FAILED", 2, "open\n")


def test_server(listener, data, expected, code=3, split=False, cleanup_error=False):
    with tempfile.TemporaryDirectory() as d:
        p = start(d, EV_FAKE_ADB="close-failure" if cleanup_error else "")
        try:
            with listener.accept()[0] as connection:
                connection.settimeout(8)
                request = b""
                while len(request) < len(OFFER):
                    received = connection.recv(32)
                    assert received
                    request += received
                assert request == OFFER
                if split:
                    for byte in data:
                        connection.sendall(bytes([byte]))
                        time.sleep(.004)
                elif data is not None:
                    connection.sendall(data)
                if data is not None:
                    connection.shutdown(socket.SHUT_WR)
                # No second message, even after a successful reply. A silent
                # peer must hit the single deadline then go through cleanup.
                assert not connection.recv(16)
            cleanup = "CHECK" if cleanup_error else "OK"
            finish(p, d, f"EV1 RESULT={expected} CLEANUP={cleanup}", code)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()


test_no_forward()
with socket.socket() as listener:
    if os.name == "nt":
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
    else:
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    # Failure to own this port is a failed test. Never try another service.
    listener.bind(ADDRESS)
    listener.settimeout(8)
    listener.listen(1)
    test_server(listener, reply(minor=6), "VERSION_REPLY VERSION=1.6 STATUS=0 EXTRA=0", 0)
    test_server(listener, reply(), "VERSION_REPLY VERSION=1.7 STATUS=0 EXTRA=0", 0, split=True)
    test_server(listener, reply(extra=b"TEST_SECRET"), "EXTENSION VERSION=1.7 STATUS=0 EXTRA=11")
    test_server(listener, reply(status=2), "REFUSED VERSION=1.7 STATUS=2 EXTRA=0")
    test_server(listener, reply(minor=8), "OTHER_VERSION VERSION=1.8 STATUS=0 EXTRA=0")
    test_server(listener, reply(major=6, minor=1), "OTHER_VERSION VERSION=6.1 STATUS=0 EXTRA=0")
    test_server(listener, b"", "NO_REPLY")
    test_server(listener, reply()[:9], "INVALID_FRAME")
    test_server(listener, bytes.fromhex("00 03 ff ff"), "INVALID_FRAME")
    test_server(listener, bytes.fromhex("00 03 00 08 00 04"), "INVALID_FRAME")
    test_server(listener, reply(), "VERSION_REPLY VERSION=1.7 STATUS=0 EXTRA=0",
                4, cleanup_error=True)
    test_server(listener, None, "TIMEOUT")
print("Phone check passed 22 cases including cancellation, forwarding, replies, timeout and cleanup.")
