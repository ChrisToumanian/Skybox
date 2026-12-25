"""Two real hidden client windows share one Skybox.exe and one local server."""
from contextlib import contextmanager
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host

user = c.WinDLL("user32", use_last_error=True)
user.FindWindowExW.argtypes = (w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR)
user.FindWindowExW.restype = w.HWND
user.GetWindowThreadProcessId.argtypes = (w.HWND, c.POINTER(w.DWORD))
user.PostMessageW.argtypes = (w.HWND, w.UINT, w.WPARAM, w.LPARAM)
user.GetWindowTextW.argtypes = (w.HWND, w.LPWSTR, c.c_int)


def until(condition):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        value = condition()
        if value:
            return value
        time.sleep(.08)
    raise TimeoutError("Skybox window did not reach the expected state")


def title(hwnd):
    text = c.create_unicode_buffer(128)
    user.GetWindowTextW(hwnd, text, len(text))
    return text.value


@contextmanager
def window(folder, port, profile):
    previous = profile.stat().st_mtime_ns if profile.exists() else None
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    process = subprocess.Popen([folder/"Skybox.exe", f"127.0.0.1:{port}"], cwd=folder, startupinfo=startup)
    hwnd = None

    def find():
        assert process.poll() is None
        item = None
        while item := user.FindWindowExW(None, item, "Skybox", None):
            pid = w.DWORD()
            user.GetWindowThreadProcessId(item, c.byref(pid))
            if pid.value == process.pid:
                assert title(item) == "Skybox"
                # READY writes the profile once the server has accepted this name.
                if (profile.exists() and profile.stat().st_mtime_ns != previous
                        and len(profile.read_bytes().splitlines()) >= 3):
                    return item

    try:
        hwnd = until(find)
        yield hwnd
    finally:
        if hwnd and process.poll() is None:
            user.PostMessageW(hwnd, 0x10, 0, 0)
        try:
            process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            process.terminate()
            process.wait(timeout=5)


def test(source, folder):
    shutil.copytree(source, folder, ignore=shutil.ignore_patterns("data", "cache", "*.log", "profile*"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (folder/"world.yaml").write_text(f"seed: 4567\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
                                     "max_players: 8\nwalk_mps: 4\nsprint_mps: 8\nocean: true\n")
    one, two = folder / "engine/profile.txt", folder / "engine/profile-2.txt"
    one.write_text("Harbor\n")
    with host(folder, port), window(folder, port, one) as first:
        assert one.read_text().startswith("Harbor\n")
        primary = one.read_bytes()
        with window(folder, port, two) as second:
            assert two.read_text().startswith("Walker")
            # Background clients stay in Play. Pause the second one before opening Settings.
            user.PostMessageW(second, 0x100, 0x1B, 0)
            user.PostMessageW(second, 0x100, 0x72, 0)
            for letter in "MesaTwo":
                user.PostMessageW(second, 0x102, ord(letter), 0)
            user.PostMessageW(second, 0x100, 13, 0)
            until(lambda: two.read_text().startswith("MesaTwo\n"))
            assert title(second) == "Skybox"
            assert title(first) == "Skybox" and one.read_bytes() == primary
            for name in ("Harbor", "MesaTwo"):
                with socket.create_connection(("127.0.0.1", port), timeout=4) as check:
                    check.sendall(f"HELLO 13 {name}\n".encode())
                    assert check.recv(256).strip() == b"BUSY"
        with window(folder, port, two) as again:
            assert title(again) == "Skybox" and two.read_text().startswith("MesaTwo\n")
            assert one.read_bytes() == primary
    assert not list((folder / "engine").glob("profile*.lock"))
    print("PASS: Skybox-only titles, simultaneous clients, separate server names, rename and rejoin, profile reuse, lock cleanup")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        test(stage, Path(tmp)/"two windows")
