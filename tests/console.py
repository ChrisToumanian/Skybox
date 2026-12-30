"""Exercise the native tray callback and command controls of a temporary server."""
import contextlib
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import Client

u = c.windll.user32
u.FindWindowExW.argtypes = w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR
u.FindWindowExW.restype = w.HWND
u.GetWindowThreadProcessId.argtypes = w.HWND, c.POINTER(w.DWORD)
kernel = c.windll.kernel32
kernel.CreateFileW.restype = w.HANDLE
kernel.GetConsoleWindow.restype = w.HWND
u.GetPropW.argtypes = w.HWND, w.LPCWSTR
u.GetPropW.restype = w.HANDLE


class Key(c.Structure):
    _fields_ = [("kind", w.WORD), ("down", w.BOOL), ("repeat", w.WORD),
                ("virtual", w.WORD), ("scan", w.WORD), ("char", w.WCHAR), ("state", w.DWORD)]


def command(pid, text):
    kernel.FreeConsole()
    for _ in range(60):
        if kernel.AttachConsole(pid):
            break
        time.sleep(.025)
    else:
        raise c.WinError()
    if text == "close-window":
        hwnd = kernel.GetConsoleWindow()
        kernel.FreeConsole()
        assert hwnd and u.PostMessageW(w.HWND(hwnd), 0x10, 0, 0)
        return
    try:
        handle = kernel.CreateFileW("CONIN$", 0xc0000000, 3, None, 3, 0, None)
        keys = [Key(1, 1, 1, ord(ch.upper()), 0, ch, 0) for ch in text+"\r"]
        sent = w.DWORD()
        assert kernel.WriteConsoleInputW(w.HANDLE(handle), (Key*len(keys))(*keys), len(keys), c.byref(sent))
        assert sent.value == len(keys)
        kernel.CloseHandle(w.HANDLE(handle))
    finally:
        kernel.FreeConsole()


def console(pid):
    owner = w.DWORD()
    h = None
    while h := u.FindWindowExW(None, h, "SkyboxServerTray", None):
        u.GetWindowThreadProcessId(h, c.byref(owner))
        if owner.value == pid:
            return h


def check(folder):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    config = folder / "world.yaml"
    config.write_text(f"seed: 732\nradius_m: 16000\nmax_players: 4\nwalk_mps: 4\nsprint_mps: 6\nport: {port}\nbind: 127.0.0.1\n")
    process = subprocess.Popen([folder/"SkyboxServer.exe"], cwd=folder)

    def lines():
        return "".join(path.read_text(encoding="utf8") for path in (folder/"engine/logs").glob("*.log"))

    def issue(text):
        viewer = wait(lambda: u.GetPropW(h,"SkyboxViewer"))
        assert viewer != process.pid
        subprocess.run([sys.executable, __file__, "--write", str(viewer), text], check=True,
                       creationflags=subprocess.CREATE_NO_WINDOW, stdout=subprocess.PIPE, stderr=sys.stderr)

    def wait(fn):
        for _ in range(200):
            if result := fn():
                return result
            if process.poll() is not None:
                break
            time.sleep(.05)
        raise RuntimeError(f"Console timeout {process.poll()} {lines()}")

    def popup():
        # Locate only the temporary host's native context menu.
        hwnd = None
        owner = w.DWORD()
        while hwnd := u.FindWindowExW(None, hwnd, "#32768", None):
            thread = u.GetWindowThreadProcessId(hwnd, c.byref(owner))
            if owner.value == process.pid:
                return hwnd, thread

    def tray_select(index, player=None):
        assert u.PostMessageW(w.HWND(h), 0x8001, 1, 0x205)
        hwnd, thread = wait(popup)
        u.SendMessageW.restype = w.LPARAM
        menu = w.HMENU(u.SendMessageW(w.HWND(hwnd),0x1e1,0,0))
        for i, label in ((0, "Open console"), (2, "Restart"), (3, "Quit")):
            buf = c.create_unicode_buffer(64)
            assert u.GetMenuStringW(menu,i,buf,len(buf),0x400) and buf.value==label
        if player:
            player.send("PING")
            player.read("PONG")  # simulation remains live with the popup open
        assert u.PostMessageW(w.HWND(hwnd),0x102,ord("r" if index==2 else "q"),1)

    try:
        h = wait(lambda: console(process.pid))
        wait(lambda: "name your world" in lines())
        issue("Copper Sands")
        wait(lambda: "is listening" in lines())
        assert 'world_name: "Copper Sands"' in config.read_text()
        assert (folder / "worlds/Copper Sands/data").is_dir()
        issue("hide")
        wait(lambda: "> hide" in lines())
        u.PostMessageW(w.HWND(h), 0x8001, 1, 0x202)
        issue("help")
        wait(lambda: "players" in lines())
        with contextlib.closing(Client(port, "Scout")) as player:
            assert player.welcome[2] == "732"
            assert player.world[-5] == "1"
            issue("/admin list")
            wait(lambda: "Admins: everyone" in lines())
            issue("admin unset Scout")
            assert player.read("FLIGHT")[1] == "0"
            wait(lambda: "Removed admin Scout." in lines())
            issue("/admin set Scout")
            assert player.read("FLIGHT")[1] == "1"
            issue("clock pause")
            paused = player.read("ENV")
            assert float(paused[2]) == 0
            issue("clock resume")
            resumed = player.read("ENV")
            assert float(resumed[2]) == float(player.world[3]) > 0
            old = u.GetPropW(h,"SkyboxViewer")
            issue("close-window")
            wait(lambda: not u.GetPropW(h,"SkyboxViewer"))
            assert process.poll() is None
            player.send("CHAT Hello world")
            player.read("CHAT")
            wait(lambda: "<Scout> Hello world" in lines())
            u.PostMessageW(w.HWND(h), 0x8001, 1, 0x202)
            assert wait(lambda: u.GetPropW(h,"SkyboxViewer")) != old
            issue("status")
            wait(lambda: "Seed 732" in lines() and "Online: Scout" in lines())
            config.write_text(config.read_text().replace("732", "733"))
            tray_select(2,player)
            player.read("RESTART")
        assert "<Scout> Hello world" in lines() and "Scout joined." in lines()
        wait(lambda: lines().count("is listening") == 2)
        with contextlib.closing(Client(port, "Scout")) as player:
            assert player.welcome[2] == "733"
        wait(lambda: "Scout left." in lines())
        assert all(re.match(r"^\[\d\d:\d\d:\d\d\] ", line) for line in lines().splitlines())
        issue("close-window")
        wait(lambda: not u.GetPropW(h,"SkyboxViewer"))
        tray_select(3)
        assert process.wait(8) == 0
        print("PASS: window close with player connected, tray reopen, timestamps, join, chat, leave, tray callback, hide, help, status, restart, config reload, reconnect and clean quit")
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(5)


if __name__ == "__main__":
    if sys.argv[1] == "--write":
        command(int(sys.argv[2]), sys.argv[3])
        sys.exit(0)
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        folder = Path(tmp) / "test console"
        shutil.copytree(stage, folder, ignore=shutil.ignore_patterns("data", "cache", "profile*", "*.log"))
        check(folder)
