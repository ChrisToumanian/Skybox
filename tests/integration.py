"""Exercise a private, temporary server with two independent TCP connections."""
import contextlib
import json
import math
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import zipfile


class Client:
    def __init__(self, port, player='', *, greeting="WELCOME"):
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=4)
        self.stream = self.sock.makefile("rb")
        self.events = []
        self.send("HELLO 14 " + player)
        self.welcome = self.read(greeting)
        self.foot = tuple(map(float, self.welcome[6:9]))
        self.east = tuple(map(float, self.welcome[9:12]))
        self.icons = {}
        self.presence = []
        self.world = self.read("WORLD")
        self.atlas_capable = self.world[-1] == "ATLAS"
        if self.atlas_capable:
            self.world.pop()
        self.clear_capable = self.world[-1] == "CLEAR"
        if self.clear_capable:
            self.world.pop()
        self.tp_policy = self.world[-1] == "TPPOLICY"
        if self.tp_policy:
            self.world.pop()
        self.camera_capable = self.world[-1] == "CAMERA"
        if self.camera_capable:
            self.world.pop()
        self.styling = self.world[-1] == "STYLE"
        if self.styling:
            self.world.pop()
        self.climate = self.world[-2:] == ["CLIMATE", "1"]
        if self.world[-2] == "CLIMATE":
            del self.world[-2:]
        self.motion_capable = self.world[-1] == "XRPOSE"
        if self.motion_capable:
            self.world.pop()
        self.snap_capable = self.world[-1] == "SNAP"
        if self.snap_capable:
            self.world.pop()
        self.voice_capable = self.world[-1] == "VOICE"
        if self.voice_capable:
            self.world.pop()
        self.terrain_capable = self.world[-1] == "TERRAIN"
        if self.terrain_capable:
            self.world.pop()
        self.admin_capable = self.world[-1] == "ADMIN"
        if self.admin_capable:
            self.world.pop()
        self.analog_capable = self.world[-1] == "ANALOG"
        if self.analog_capable:
            self.world.pop()
        self.wild_capable = self.world[-1] == "WILD"
        if self.wild_capable:
            self.world.pop()
        self.undo_capable = self.world[-1] == "UNDO_DELETE"
        if self.undo_capable:
            self.world.pop()
        self.turn_capable = self.world[-1] == "TURN"
        if self.turn_capable:
            self.world.pop()
        self.target_capable = self.world[-1] == "TARGET"
        if self.target_capable:
            self.world.pop()
        self.tp_capable = self.world[-1] == "TP"
        if self.tp_capable:
            self.world.pop()
        self.flash_capable = self.world[-1] == "FLASH"
        if self.flash_capable:
            self.world.pop()
        self.spawn_capable = self.world[-1] == "SPAWN"
        if self.spawn_capable:
            self.world.pop()
        self.blocks = []
        self.triangles = 0
        self.places = []
        self.environment = None
        self.assets = {}
        self.cleared = set()
        while True:
            line = self.read()
            if line[0] == "READY":
                break
            if line[0] == "CLEARED":
                assert 1 <= len(line) - 1 <= 48
                self.cleared.update(line[1:])
                continue
            if line[0] == "ASSET":
                self.assets[int(line[1])] = line
                continue
            if line[0] == "TRI":
                assert len(line) == 10 and all(abs(float(x)) <= .501 for x in line[1:])
                self.triangles += 1
                continue
            if line[0] == "ENV":
                self.environment = line
                continue
            if line[0] == "MARK":
                self.places.append(line[1])
                continue
            assert line[0] == "BLOCK", line
            self.blocks.append(line)
        self.seq = 0
        self.drain_region()
        if self.undo_capable:
            self.send("WATCHPLANTS")
        self.send("PREVIEWS")
        while (row := self.packet())[0] != "PREVIEWS_OK":
            self.events.append(row)

    def drain_region(self):
        while True:
            row = self.packet()
            if row[0] == "STREAMED":
                self.blocks.sort(key=lambda b: int(b[1]))
                break
            if row[0] == "LOAD":
                self.blocks.append(["BLOCK", *row[1:]])
            else:
                self.events.append(row)

    def read(self, kind=None):
        while True:
            row = self.events.pop(0) if self.events else self.packet(kind)
            if row[0] == "REGION":
                self.blocks = []
                row = self.packet()
                while row[0] == "BLOCK":
                    self.blocks.append(row)
                    row = self.packet()
                assert row[0] == "ARRIVE", row
                self.foot = tuple(map(float, row[1:4]))
                self.east = tuple(map(float, row[4:7]))
                self.drain_region()
            elif row[0] == "LOAD":
                self.blocks.append(["BLOCK", *row[1:]])
                continue
            elif row[0] == "DROP":
                self.blocks = [b for b in self.blocks if b[1]!=row[1]]
                continue
            elif row[0] == "STREAMED":
                continue
            assert kind is None or row[0] == kind, (kind, row)
            return row

    def packet(self, kind=None):
        line = self.stream.readline().decode().strip().split()
        while line and (line[0] == "ICON" or (line[0] in ("VISITOR","PRESENCE") and line[0] != kind)):
            if line[0] == "PRESENCE":
                self.presence.append(" ".join(line[1:]))
            if line[0] == "ICON":
                slot, count = map(int, line[1:3])
                assert slot in range(256) and 0 <= count <= 16384
                png = self.stream.read(count)
                assert not count or png.startswith(b"\x89PNG\r\n\x1a\n")
                self.icons[slot] = png
                if kind == "ICON":
                    return line
            line = self.stream.readline().decode().strip().split()
        assert line, ("Connection closed", kind)
        return line

    def send(self, message):
        self.sock.sendall((message + "\n").encode())

    def walk(self, sprint):
        self.seq += 1
        self.send(f"MOVE {self.seq} 0 1 0 {int(sprint)} 0 0")
        answer = self.read("POSE")
        assert int(answer[1]) == self.seq
        before = self.foot
        self.foot = tuple(map(float, answer[2:5]))
        self.east = tuple(map(float, answer[5:8]))
        return math.dist(self.foot, before)

    def aim_at(self, block):
        up = [v / math.hypot(*self.foot) for v in self.foot]
        delta = [float(block[2+i]) - self.foot[i] - 1.68*up[i] for i in range(3)]
        def dot(a):
            return sum(u*v for u, v in zip(a, delta))
        z = [self.east[i-2]*up[i-1] - self.east[i-1]*up[i-2] for i in range(3)]
        return f"{math.atan2(dot(self.east), -dot(z))} {math.asin(dot(up)/math.hypot(*delta))}"

    def close(self):
        self.stream.close()
        self.sock.close()


@contextlib.contextmanager
def host(path, port, second="", *, greeting="WELCOME"):
    process = subprocess.Popen([path / "SkyboxServer.exe", "--headless"], cwd=path,
                               creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        for _ in range(80):
            if process.poll() is not None:
                raise RuntimeError("server failed to start")
            try:
                a = Client(port, "Scout", greeting=greeting)
                break
            except ConnectionRefusedError:
                time.sleep(.05)
        else:
            raise RuntimeError("server did not listen")
        with contextlib.closing(a), contextlib.closing(Client(port, second, greeting=greeting)) as b:
            yield a, b
    finally:
        process.terminate()
        process.wait(timeout=5)


def edit_pack(path, files):
    temp = path.with_suffix(".tmp")
    with zipfile.ZipFile(path) as src, zipfile.ZipFile(temp, "w") as dst:
        for item in src.namelist():
            data = src.read(item)
            dst.writestr(item, files[item](data if item.endswith('.png') else data.decode()) if item in files else data)
    temp.replace(path)


def check_motion(a, b):
    assert a.motion_capable and b.motion_capable
    hand = "80007ec07e40ff808080ff8082c40f"
    pose = "03800080008000ff808080ff80ff8080" + hand * 2
    def opt_in(peer, extra=""):
        peer.send("XRPOSE ON\n"+extra+"PING")
        row = peer.read()
        tools = []
        if row[0] == "XRGRAB":
            tools = [int(slot) for slot in row[1:]]
            assert all(slot in peer.assets for slot in tools)
            row = peer.read()
        assert row[0] == "PONG", row
        names = {" ".join(peer.assets[slot][9:]) for slot in tools}
        expected = {" ".join(item[9:]) for item in peer.assets.values()} & {"Fuel Drum", "Freight Crate"}
        assert names == expected
        return tools
    hands = opt_in(a, f"XRPOSE {pose}\n")
    assert opt_in(b) == hands  # No pose updates before opt-in.
    sender = b.read("VISITOR")
    assert sender[-1] == "Scout"
    for invalid in ("00", "03" + "00"*45, "01"+pose[2:], "x"+pose[1:], "99 "+pose):
        a.send("XRPOSE " + invalid)
    a.send(f"XRPOSE {pose}\nPING")
    a.read("PONG")
    b.send("PING")
    assert b.read("XRPOSE") == ["XRPOSE", sender[1], pose]
    b.read("PONG")
    print("PASS: bounded VR poses, server identity, legacy opt-in, no echo")


def check_voice(a, b):
    assert a.voice_capable and b.voice_capable and math.dist(a.foot, b.foot) < 2
    # A protocol 14 peer that hasn't opted in neither receives nor transmits.
    # Wait for PONG on the sender before checking the listener's queue.
    a.send("VOICE ON\nVOICE f8fffe\nPING")
    a.read("PONG")
    b.send("VOICE f8fffe\nVOICE ON\nPING")
    b.read("PONG")

    # Discard malformed, oversized and spoofed frames without affecting play.
    for invalid in ("", "f8fff", "f8XXfe", "ff" * 121, "Scout f8fffe", "f8fffe extra"):
        a.send("VOICE " + invalid)
    a.send("VOICE f8fffe\nPING")  # A 20 ms Opus silence packet.
    a.read("PONG")  # No echo.
    b.send("PING")
    frame = b.read("VOICE")
    assert len(frame) == 6 and frame[1] == "Scout" and frame[-1] == "f8fffe", frame
    assert math.dist(tuple(map(float, frame[2:5])), a.foot) < .001
    b.read("PONG")

    # Repeating ON must not refill the sender's burst budget.
    b.send("VOICE ON\nVOICE f8fffe\n" * 24 + "PING")
    b.read("PONG")
    a.send("PING")
    received = 0
    while (row := a.read())[0] != "PONG":
        assert row[:2] == ["VOICE", b.world[-1]] and row[-1] == "f8fffe", row
        received += 1
    assert 0 < received < 24, received


def check(source, path):
    shutil.copytree(source, path, ignore=shutil.ignore_patterns("data", "*.log", "__pycache__"))
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    yaml = path / "world.yaml"
    yaml.write_text(f"seed: 4567\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
                    "max_players: 4\nwalk_mps: 4\nsprint_mps: 8\nocean: true\nallow_teleport: true\n")
    # Exercise live promotions on a restricted server.
    (path / "admins.yaml").write_text("admins: []\n")
    pack = path / "assets" / "Blocks.skypack"
    with zipfile.ZipFile(pack) as blocks:
        assert "starter" not in json.loads(blocks.read("asset.json"))
        assert "pier.json" not in blocks.namelist()
        assert b"starter_pier" not in blocks.read("blocks.yaml")
    edit_pack(pack, {"blocks.yaml": lambda text: text.replace("cooldown_ms: 160", "cooldown_ms: 0"),
                     "ui.xml": lambda text: text.replace('name="Concrete"', 'name="Cast stone"')})
    with host(path, port) as (a, b):
        assert a.world[-6:]==["FLY","0","0","1","FURNITURE","Scout"] and a.world[7:10]==["255","255","255"], a.world
        b.send("FLY")
        assert b.read("FLIGHT")[1:3]==["0","0"]
        assert a.welcome[2:6] == ["4567", "16000", "4", "8"]
        assert "Cast stone|" in " ".join(a.welcome)
        assert math.dist(a.foot, b.foot) < .05  # Shared entry for named players and guests.
        assert not a.blocks and not b.blocks
        assert not list((path/"worlds"/"Skybox"/"data").glob("*.owb"))
        # Older clients cannot evict far objects or atomically swap neighbourhoods.
        with socket.create_connection(("127.0.0.1", port), timeout=4) as previous:
            previous.sendall(b"HELLO 12 OlderBuilder\n")
            assert previous.recv(1) == b""

        def refused(name):
            with socket.create_connection(("127.0.0.1", port), timeout=4) as duplicate:
                duplicate.sendall(f"HELLO 14 {name}\n".encode())
                with duplicate.makefile("rb") as incoming:
                    assert incoming.readline().strip() == b"BUSY"
                    assert incoming.read(1) == b""

        refused("Scout")
        refused("sCoUt")
        refused(b.world[-1])
        with contextlib.closing(Client(port)) as guest:
            assert guest.world[-1] != b.world[-1]
            assert guest.world[-1].startswith("Guest_")
        time.sleep(.08)
        with contextlib.closing(Client(port, guest.world[-1])) as replacement:
            assert replacement.world[-1] == guest.world[-1]
        a.send("PING")
        a.read("PONG")
        print("PASS: online name uniqueness, guest labels, original session and name release")
        assert 1.7 < a.walk(True) / a.walk(False) < 2.3
        # Test edit replication with both players
        # in the same neighbourhood, then leave it and return after a restart.
        for peer in a,b:
            peer.send("GO Meadow")
            peer.read("ARRIVE")
        check_motion(a, b)
        check_voice(a, b)
        a.send("ACT 0 0 1.25 0\nPING")
        a.read("PONG")  # Cannot place into the sky
        for yaw in (0, 1, -1, 2, -2, 3):
            time.sleep(.07)
            a.send(f"ACT 0 {yaw} -0.69 0\nPING")
            add = a.read()
            if add[0] == "BLOCK":
                a.read("PONG")
                break
        assert add[0] == "BLOCK" and b.read() == add
        look = a.aim_at(add)
        original = pack.read_bytes()
        edit_pack(pack, {"script.py": lambda _: "def interact(event):\n    return 'deny'\n"})
        time.sleep(1.2)
        a.send("ACT 2 " + look + " 0\nPING")
        a.read("PONG")
        pack.write_bytes(original)
        time.sleep(1.2)
        a.send("ACT 2 " + look + " 0")
        finish = a.read("BLOCK")
        assert finish[-1] == "1" and b.read() == finish
        time.sleep(.07)
        # A stale click must not delete a different object now under the pointer.
        assert a.target_capable and a.tp_capable
        a.send(f"ACT 1 {look} 0 TARGET {int(add[1])+1}\nPING")
        a.read("PONG")
        time.sleep(.07)
        a.send(f"ACT 1 {look} 0 TARGET {add[1]}")
        assert a.read("DELETE") == b.read() == ["DELETE", add[1]]
        print("PASS: stale delete ignored and matching delete replicated")
        for material, suffix in [(2, " 5"), (6, ""), (7, "")]:
            time.sleep(.08)
            a.send(f"ACT 0 {yaw} -0.69 {material}{suffix}")
            prop = a.read("BLOCK")
            assert b.read("BLOCK") == prop and int(prop[12]) == 2*material, prop
            if material == 2:
                assert prop[13] == "13", prop
            else:
                time.sleep(.08)
                a.send(f"ACT 2 {a.aim_at(prop)} {material}")
                dark = a.read("BLOCK")
                assert b.read("BLOCK") == dark and int(dark[12]) == 2*material + 1, dark
                time.sleep(.08)
                a.send(f"EDIT {prop[1]} {' '.join(prop[2:11])} 0 0 0 .2 .17 {a.aim_at(prop)} 0 1")
                lit = a.read("BLOCK")
                assert b.read("BLOCK") == lit and int(lit[12]) == 2*material, lit
            time.sleep(.08)
            a.send(f"ACT 1 {a.aim_at(prop)} {material}")
            assert a.read("DELETE") == b.read() == ["DELETE", prop[1]]
        time.sleep(.07)
        a.send(f"ACT 0 {yaw} -0.69 4")
        persistent = a.read("BLOCK")
        assert b.read() == persistent and persistent[-1] == "8"
        # Translate and rotate the ceramic vessel in its tangent frame. A
        # second client sees the new pose and the journal retains the object ID.
        assert "EDIT" in a.world and "WEAR" in a.world
        previous = persistent
        edit = f"EDIT {previous[1]} {' '.join(previous[2:11])} 0 .12 0 .55 .31 {a.aim_at(previous)} 6"
        time.sleep(.09)
        a.send(edit)
        persistent = a.read("BLOCK")
        assert persistent == b.read("BLOCK") and persistent[1] == previous[1]
        assert abs(math.dist(list(map(float, previous[2:5])),list(map(float,persistent[2:5])))-.12)<1e-5
        assert persistent[5:8] != previous[5:8]
        assert persistent[8:11] != previous[8:11]
        assert persistent[-1]=="6"
        time.sleep(.09)
        a.send(edit)
        a.read("NOTE") # stale original pose refused
        time.sleep(.09)
        a.send(f"EDIT {persistent[1]} {' '.join(persistent[2:8])} {' '.join(previous[8:11])} "
               f"0 0 0 0 .18 {a.aim_at(persistent)} 6")
        a.read("NOTE") # stale tilt alone refused
        # A scale-only edit leaves the transform unchanged. Even with the
        # correct frame a second edit based on the old size must fail.
        scale = (f"EDIT {persistent[1]} {' '.join(persistent[2:11])} "
                 f"0 0 0 0 0 {a.aim_at(persistent)} 6 -2 {persistent[11]} .8125 -1")
        time.sleep(.09)
        a.send(scale)
        persistent = a.read("BLOCK")
        assert persistent == b.read("BLOCK") and float(persistent[11]) == .8125
        assert persistent[12:] == ["8", "6"]
        time.sleep(.09)
        a.send(scale)
        a.read("NOTE")
        assert a.world[1]=="1" and a.triangles==1008
        # Weather, build and glow changes must remain independent of player files.
        saved = [persistent]
        for material, extra in [(2, " 5"), (6, ""), (7, "")]:
            for angle in (1, -1, 2, -2, 3, 0):
                time.sleep(.08)
                a.send(f"ACT 0 {angle} -0.69 {material}{extra}\nPING")
                obj = a.read()
                if obj[0] == "BLOCK":
                    a.read("PONG")
                    assert b.read("BLOCK") == obj
                    break
            assert obj[0] == "BLOCK", obj
            if material != 2:
                time.sleep(.08)
                a.send(f"ACT 2 {a.aim_at(obj)} {material}")
                obj = a.read("BLOCK")
                assert b.read("BLOCK") == obj and int(obj[12]) == 2*material+1
            if material == 2:
                # The three axes survive painting, replication and reload.
                edit = f"EDIT {obj[1]} {' '.join(obj[2:11])} 0 0 0 0 0 {a.aim_at(obj)} 13 -1 1 1 1 .12 1 .87"
                time.sleep(.08)
                a.send(edit)
                obj = a.read("BLOCK")
                assert b.read("BLOCK") == obj and obj[13]=="13"
                assert list(map(float,obj[14:])) == [.12,1.,.87]
                time.sleep(.08)
                a.send(edit)
                a.read("NOTE")  # stale dimensions even with the same frame
            saved.append(obj)
        (path/"admins.yaml").write_text("# No guest access\nadmins:\n  - 'Scout' # test player\n")
        assert a.read("FLIGHT")[1:3]==["1","0"]
        a.send("FLY")
        assert a.read("FLIGHT")[1:3]==["1","1"]
        a.read("POSE")
        (path/"admins.yaml").write_text("admins: [] # revoke\n")
        assert a.read("FLIGHT")[1:3]==["0","0"]
        a.send("GO Cove")
        arrival = a.read("ARRIVE")
        assert math.dist(a.foot, b.foot) > 42
        a.send("VOICE f8fffe\nPING")
        a.read("PONG")
        b.send("PING")
        b.read("PONG")  # No audio across the map, even with both peers opted in.
        print("PASS: proximity voice, legacy opt-in, no echo, validation and burst limit")
        b.send("GO Cove")
        assert b.read("ARRIVE") == arrival
        assert b.read("VISITOR")[-1] == "Scout"
        assert a.flash_capable and b.flash_capable
        def expect_visitor(peer, *gear):
            for _ in range(8):
                visitor = peer.read("VISITOR")
                if visitor[9:] == list(gear):
                    return
            raise AssertionError((visitor, gear))

        b.send("WEAR 63")
        a.send("WEAR 38")
        expect_visitor(b, "Scout", "38")
        a.send("FLASH 1")
        expect_visitor(a, b.world[-1], "127", "0", "0")  # Older jacket included the backpack.
        expect_visitor(b, "Scout", "38")  # Legacy receiver still sees just the outfit.
        b.send("FLASH 0")
        expect_visitor(b, "Scout", "102", "1", "0")
        a.send("WEAR 38")
        expect_visitor(b, "Scout", "38", "1", "0")
        a.send("FLASH 0")
        expect_visitor(b, "Scout", "38", "0", "0")
        for pose in (1,2,3,0):
            a.send(f"REST {pose}")
            expect_visitor(b, "Scout", "38", "0", str(pose))
        # Number each slot differently, including the high backpack bits.
        # A one-argument observer still receives only the visible garments.
        colors = sum((slot + 1) << (3 * slot) for slot in range(7))
        a.send(f"WEAR 126 {colors}")
        expect_visitor(b, "Scout", "126", "0", "0")
        b.send("WEAR 127 0")
        packed = str((colors << 7) | 126)
        expect_visitor(b, "Scout", packed, "0", "0")
        a.send("REST 2")
        expect_visitor(b, "Scout", packed, "0", "2")
        a.send("REST 0\nFLASH 1")
        expect_visitor(b, "Scout", packed, "1", "0")
        b.send("WEAR 127 2097151")  # all seven slots at index seven
        a.send("PING")
        a.read("PONG")
        expect_visitor(a, b.world[-1], str((1 << 28) - 1), "0", "0")
        assert a.styling and b.styling
        a.send(f"WEAR 126 {colors} 1 7 6")
        # Historical two-field receiver sees the exact same wardrobe.
        expect_visitor(b, "Scout", packed, "1", "0")
        b.send("WEAR 127 2097151 2 3 1")
        expect_visitor(b, "Scout", str((111 << 28) | int(packed)), "1", "0")
        expect_visitor(a, b.world[-1], str((22 << 28) | ((1 << 28)-1)), "0", "0")
        a.send("FLASH 0\nWEAR 38")
        expect_visitor(b, "Scout", "38", "0", "0")
        # Reject out-of-range visibility, reserved bits, signed indices
        # and trailing values without affecting the two connected players.
        for invalid in ("128 0", "38 2097152", "38 -1", "38 1 2", "38 0 0 0 0",
                        "38 0 3 0 2", "38 0 1 -1 2", "38 0 1 0 8", "38 0 1 0 0 0"):
            with contextlib.closing(Client(port)) as bad:
                bad.send(f"WEAR {invalid}\nPING")
                while line := bad.stream.readline():
                    assert line.split()[0] in (b"VISITOR", b"PRESENCE"), (invalid, line)
        print("PASS: visitor color slots, validation, flashlight, rest and legacy outfit fallback")
        time.sleep(.52)
        # Landmark creation is administrative even on an open travel server.
        (path/"admins.yaml").write_text("admins: [Scout]\n")
        assert a.read("FLIGHT")[1:] == ["1", "0", "1", "1"]
        a.send("SAVE Jetty")
        assert a.read("MARK") == b.read("MARK") == ["MARK", "Jetty"]
        a.read("NOTE")
    with host(path, port) as (a, b):
        assert a.places == ["Dunes", "Jetty"]
        assert math.dist(a.foot, tuple(map(float, arrival[1:4]))) < .001
        assert not a.blocks
        for peer in a,b:
            peer.send("GO Meadow")
            peer.read("ARRIVE")
        assert a.blocks == b.blocks == saved
        time.sleep(.52)
        b.send("GO Jetty")
        assert math.dist(tuple(map(float, b.read("ARRIVE")[1:7])), tuple(map(float, arrival[1:7]))) < .00001
    pack.unlink()
    with host(path, port) as (a, b):
        assert a.welcome[12] == "0" and a.blocks == saved
        a.send("ACT 0 0 -0.65 0\nPING")
        a.read("PONG")
    yaml.write_text(yaml.read_text().replace("4567", "5678").replace("ocean: true",""))
    with host(path, port) as (a, b):
        assert not a.blocks and not b.blocks and a.world[1] == "0" and not a.places
        # Exhaust the server's 30-tick burst allowance, then tap Space.
        # No early movement, and the next paid walking tick must launch.
        burst = "".join(f"MOVE {i} 0 0 0 0 0 0\n" for i in range(1, 40))
        a.send(burst + "MOVE 40 0 1 0 0 1 0")
        pose = a.read("POSE")
        while int(pose[1]) < 40:
            pose = a.read("POSE")
        assert int(pose[12]) > 0 and math.dist(a.foot, tuple(map(float, pose[2:5]))) < .001, pose
        time.sleep(.04)
        a.send("MOVE 41 0 1 0 0 0 0")
        pose = a.read("POSE")
        assert int(pose[12]) == 0 and math.hypot(*map(float, pose[2:5])) > math.hypot(*a.foot) + .08, pose
        print("PASS: walking jump survives a burst of movement packets")
    if "--graphics" in sys.argv:
        yaml.write_text((source/"world.yaml").read_text().replace("bind: 0.0.0.0","bind: 127.0.0.1").replace("25565",str(port)).replace("weather: 0","weather: 1").replace("start_hour: 6.75", "start_hour: 8.35"))
        shutil.copyfile(source/"assets"/"Blocks.skypack", pack)
        # Only the graphical swimming and deck collision probe needs a pier.
        # Reopen a saved deck at Cove rather than generating one on every seed.
        data = path/"worlds"/"Skybox"/"data"
        data.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(Path(__file__).with_name("fixtures")/"cove-deck.txt",
                        data/"3081991-45000-relief3.owb")

        (path/"admins.yaml").write_text('admins: ["Ranger_8", "Scout", "Juniper"]\n')
        dest = Path(__file__).resolve().parents[1] / "build" / "probe"
        with host(path, port, "Juniper", greeting="WELCOME_RELIEF3") as (a, b):
            # Two real visitors standing on opposite sides of the camera's
            # travel destination, in view of the graphical client's name tags.
            for player, yaw in [(a, 3.32), (b, 3.92)]:
                player.send("GO Meadow")
                player.read("ARRIVE")
                start = time.perf_counter()
                for step in range(1, 82):
                    player.send(f"MOVE {step} {yaw} 1 0 0 0 0")
                    player.read("POSE")
                    time.sleep(max(0, start + step / 60 - time.perf_counter()))
                player.send(f"LOOK {yaw - math.pi}")
            # The remote player has no local packs, scripts, runtime or cache.
            client = path.parent / "remote player"
            client.mkdir()
            exe = client / "Skybox.exe"
            shutil.copyfile(source / "Skybox.exe", exe)
            for resources in ("assets", "shaders", "audio"):
                shutil.copytree(source / "engine" / resources, client / "engine" / resources)
            assert not (client / "assets").exists()
            (client / "engine" / "test-live").touch()
            with subprocess.Popen([exe, "--probe", str(port), dest]) as result:
                try:
                    deadline = time.monotonic() + 70
                    keepalive = time.monotonic() + 8
                    chat_sent = False
                    while result.poll() is None and time.monotonic() < deadline:
                        # A cold shader cache can outlast the host's idle
                        # timeout. Keep both visitors online during startup.
                        if not chat_sent and time.monotonic() >= keepalive:
                            a.send("PING")
                            b.send("PING")
                            keepalive = time.monotonic() + 8
                        if not chat_sent and (client / "engine" / "ready-for-chat").exists():
                            opus = (client / "engine" / "ready-for-chat").read_text()
                            if not opus:
                                continue
                            # Exercise a short utterance at the real 20 ms cadence.
                            # The server deliberately skips individual frames when
                            # a nearby world update fills the recipient's queue.
                            a.send("VOICE ON")
                            for _ in range(3):
                                a.send("VOICE " + opus)
                                time.sleep(.02)
                            a.send("CHAT Heading up to the lookout?")
                            while (row := b.read())[0] != "CHAT":
                                pass
                            assert row[1] == "Scout"
                            b.send("CHAT Sure, let\u2019s take the forest trail.")
                            chat_sent = True
                        if (client / "engine" / "ready-for-pack").exists():
                            sample = Path(__file__).resolve().parents[1] / "examples" / "Celadon-Vase.skypack"
                            copy = path / sample.name
                            shutil.copyfile(sample, copy)
                            edit_pack(copy, {"asset.json": lambda s: json.dumps({**json.loads(s), "grabbable": True})})
                            copy.replace(path / "assets" / sample.name)
                            break
                        time.sleep(.05)
                    # The remaining travel checks can rebuild several full
                    # landscapes and reload graphics assets on a cold cache.
                    result.wait(timeout=100)
                finally:
                    if result.poll() is None:
                        result.terminate()
            print((dest/"probe.txt").read_text())
            if result.returncode:
                raise RuntimeError((exe.parent/"engine"/"client.log").read_text())
            for asset in (6, 7):
                digest = a.assets[asset][8]
                cached = client / "worlds" / "Skybox" / "cache" / (digest + ".bin")
                assert cached.stat().st_size == int(a.assets[asset][7])
                assert (client / "worlds" / "Emerald Coast" / "cache" / cached.name).exists()
            assert (path/"worlds"/"Emerald Coast"/"data").is_dir()
            assert 'world_name: "Emerald Coast"' in yaml.read_text()
            assert len(list((client/"worlds"/"Skybox"/"cache").glob("*.png"))) == len(a.icons) + 1
            assert (dest/"players.png").read_bytes() != (dest/"without-tags.png").read_bytes()
    print("PASS: two clients, spawn, movement, XML, Python hot reload, replication, "
          "OBJ, wood, TV, table, glow, visitors, travel, named saves, restart, block pack removal, legacy world separation")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as temp:
        check(stage, Path(temp) / "test-server")
