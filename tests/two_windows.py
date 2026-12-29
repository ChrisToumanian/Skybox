"""Two real hidden client windows share one Skybox.exe and one local server."""
from contextlib import contextmanager
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import os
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
def window(folder, port, profile, *, welcome=False, refused=False):
    previous = profile.stat().st_mtime_ns if profile.exists() else None
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    args = [folder/"Skybox.exe"]
    if not welcome:
        args.append(f"127.0.0.1:{port}")
    env = dict(os.environ, LOCALAPPDATA=str(folder.parent / "test-user"))
    process = subprocess.Popen(args, cwd=folder, startupinfo=startup, env=env)
    hwnd = None
    submitted = False

    def find():
        nonlocal submitted
        assert process.poll() is None
        item = None
        while item := user.FindWindowExW(None, item, "Skybox", None):
            pid = w.DWORD()
            user.GetWindowThreadProcessId(item, c.byref(pid))
            if pid.value == process.pid:
                assert title(item) == "Skybox"
                # A command-line endpoint also waits at Continue.
                if not submitted:
                    assert user.PostMessageW(item, 0x100, 13, 0)
                    submitted = True
                if refused:
                    return item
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
    assert "bind: 0.0.0.0" in (source/"world.yaml").read_text().splitlines()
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
        assert f"server 127.0.0.1:{port}" in one.read_text().splitlines()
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
                    check.sendall(f"HELLO 14 {name}\n".encode())
                    assert check.recv(256).strip() == b"BUSY"
        with window(folder, port, two) as again:
            assert title(again) == "Skybox" and two.read_text().startswith("MesaTwo\n")
            assert one.read_bytes() == primary
    assert not list((folder / "engine").glob("profile*.lock"))
    # A custom endpoint and settings from another installation should survive
    # a relaunch, even if that PC currently lacks the saved audio devices.
    shared = folder.parent / "test-user" / "Skybox" / "Profiles"
    assert (shared/one.name).read_bytes() == primary
    assert (shared/two.name).read_text().startswith("MesaTwo\n")
    audio = r'audio "Desk \"Mic\"" "Speakers (unplugged)"'
    view = "view2 0 1 1 7 12"
    settings = one.read_text().splitlines()
    settings[1] = "hide_names"
    settings[2] = "2" + settings[2][1:]
    for record in ("openxr 0 1 45 2", audio, view):
        key = record.split()[0] + " "
        index = next(i for i, line in enumerate(settings) if line.startswith(key))
        settings[index] = record
    expected = "\n".join(settings) + "\n"
    # Import an old profile that hid avatars and remapped that shortcut.
    # Never convert an unrelated saved key into a live mic toggle.
    legacy = expected.replace(view,"view 0 0 1 1 7 12").replace(" keys4 ", " keys3 ")
    legacy = legacy.replace(" 86 87 ", " 71 87 ")
    assert legacy != expected and " 71 87 " in legacy
    one.write_text(legacy)
    with host(folder, port):
        with window(folder, port, one):
            assert one.read_text() == expected
        assert (shared/one.name).read_text() == expected
        fresh = folder.parent / "new package"
        shutil.copytree(source, fresh, ignore=shutil.ignore_patterns("data", "cache", "*.log", "profile*"))
        profile = fresh / "engine" / one.name
        # Deliberately point the bundled server configuration elsewhere.
        (fresh/"world.yaml").write_text("port: 1\nbind: 0.0.0.0\n")
        with window(fresh, port, profile, welcome=True) as current:
            assert profile.read_text() == expected
            # A pasted V must not open the mic or change a player setting.
            assert user.PostMessageW(current, 0x100, 0x11, 0)
            assert user.PostMessageW(current, 0x100, ord('V'), 0)
            assert user.PostMessageW(current, 0x101, ord('V'), 0)
            assert user.PostMessageW(current, 0x101, 0x11, 0)
            time.sleep(.65)
            assert profile.read_text() == expected
        with window(fresh, port, profile, welcome=True):
            assert audio in profile.read_text().splitlines()
            assert view in profile.read_text().splitlines()
        # A successful TCP handshake alone must not replace the saved server.
        saved = profile.read_bytes()
        with socket.socket() as busy:
            busy.bind(("127.0.0.1", 0))
            busy.listen(1)
            busy.settimeout(12)
            with window(fresh, busy.getsockname()[1], profile, refused=True):
                with busy.accept()[0] as peer:
                    peer.settimeout(8)
                    assert peer.recv(256).startswith(b"HELLO ")
                    peer.sendall(b"BUSY\n")
                    assert peer.recv(256) == b""
        assert profile.read_bytes() == (shared/profile.name).read_bytes() == saved
    print("PASS: saved address, custom port, new installation, unplugged audio, VR, display and build preferences")
    print("PASS: Skybox-only titles, simultaneous clients, separate server names, rename and rejoin, profile reuse, lock cleanup")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        test(stage, Path(tmp)/"two windows")
