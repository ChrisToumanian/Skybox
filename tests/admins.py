"""Exercise private administrator commands on a disposable loopback server."""
from contextlib import closing
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import sync
from integration import Client, host


def changes(peer):
    # PING bounds the reply, including any notes leaked to the other player.
    return [row for row in sync(peer) if row[0] in ("NOTE", "CHAT", "FLIGHT")]


def check(folder, port):
    next_request = {}

    def command(peer, text):
        # Respect each connection's 250 ms management cooldown.
        if peer in next_request:
            time.sleep(max(0., next_request[peer] - time.monotonic()))
        peer.send("ADMIN " + text)
        rows = changes(peer)
        next_request[peer] = time.monotonic() + .27
        assert rows and all(row[0] == "NOTE" for row in rows), (text, rows)
        return [" ".join(row[1:]) for row in rows]

    admins = folder / "admins.yaml"
    denied = ["Administrator access required."]
    everyone = ["Admins: everyone"]
    assert not admins.exists()
    with host(folder, port) as (scout, guest):
        assert scout.world[-5:-2] == guest.world[-5:-2] == ["1", "1", "1"]
        assert command(guest, "list") == everyone
        label = guest.world[-1]
        assert command(scout, "unset " + label) == [f"Removed admin {label}."]
        assert changes(guest) == [["FLIGHT", "0", "0", "0", "0"]]
        assert command(guest, "set " + label) == denied
        assert command(scout, "set " + label) == [f"Added admin {label}."]
        assert changes(guest) == [["FLIGHT", "1", "0", "1", "1"]]
        with closing(Client(port, "Juniper")) as juniper:
            assert juniper.world[-5:-2] == ["1", "1", "1"]
            juniper.send("FLY")
            assert changes(juniper) == [["FLIGHT", "1", "1", "1", "1"]]
            assert command(scout, "unset Juniper") == ["Removed admin Juniper."]
            assert changes(juniper) == [["FLIGHT", "0", "0", "0", "0"]]
            assert command(juniper, "set Juniper") == denied
            assert not changes(guest)
        # Wait for the name to become available before reconnecting with new casing.
        deadline = time.monotonic() + 4
        while "Juniper left" not in scout.presence:
            assert time.monotonic() < deadline, scout.presence
            sync(scout)
            time.sleep(.02)
        with closing(Client(port, "JUNIPER")) as returning:
            assert returning.world[-5:-2] == ["0", "0", "0"]
            assert command(returning, "list") == denied
        assert command(scout, "unset Birch") == ["Removed admin Birch."]
        assert command(scout, "list") == ["Admins: everyone except Birch, Juniper"]
    with host(folder, port, "Juniper") as (scout, juniper):
        assert scout.world[-5:-2] == ["1", "1", "1"] and juniper.world[-5:-2] == ["0", "0", "0"]
        assert command(juniper, "unset Scout") == denied
        assert command(scout, "set Juniper") == ["Added admin Juniper."]
        assert changes(juniper) == [["FLIGHT", "1", "0", "1", "1"]]
        assert command(juniper, "list") == ["Admins: everyone except Birch"]
        assert command(juniper, "set Birch") == ["Added admin Birch."]
        assert command(scout, "list") == everyone
        print("PASS: default admins, guest labels, live unset, reconnect, offline exclusions and restart")

    # An explicit legacy allowlist still restricts access to exact usernames.
    admins.write_text("admins: [Scout, Chris]\n")
    initial = admins.read_bytes()
    with host(folder, port, "Juniper") as (scout, juniper):
        assert scout.admin_capable and juniper.admin_capable
        assert scout.world[-5:-2] == ["1", "1", "1"] and juniper.world[-5:-2] == ["0", "0", "0"]
        for request in ("list", "set Juniper", "remove Scout"):
            assert command(juniper, request) == denied
        assert not changes(scout)
        assert command(scout, "list") == ["Admins: Chris, Scout"]
        for request in ("set", "set Bad!", "set " + "x"*17, "unset", "unset Bad!", "remove Chris extra", "list extra"):
            reply, = command(scout, request)
            assert "/admin" in reply, (request, reply)
        assert admins.read_bytes() == initial
        assert not changes(juniper)
        print("PASS: administrator-only commands, private replies and malformed requests")

        # A distinct offline spelling must not promote the connected Juniper.
        assert command(scout, "set juniper") == ["Names are case-sensitive. Use Juniper."]
        assert command(scout, "set chris") == ["Added admin chris."]
        assert not changes(juniper)
        assert command(juniper, "list") == denied
        assert command(scout, "set Juniper") == ["Added admin Juniper."]
        assert changes(juniper) == [["FLIGHT", "1", "0", "1", "1"]]
        assert command(scout, "set Juniper") == ["Juniper is already an admin."]
        assert not changes(juniper)
        assert command(juniper, "list") == ["Admins: Chris, Juniper, Scout, chris"]
        scout.send("FLY")
        assert changes(scout) == [["FLIGHT", "1", "1", "1", "1"]]
        assert command(juniper, "remove Scout") == ["Removed admin Scout."]
        assert changes(scout) == [["FLIGHT", "0", "0", "0", "0"]]
        assert command(scout, "set Scout") == denied
        assert not changes(juniper)
        print("PASS: case-sensitive names, duplicate grants and live revocation while flying")

    with host(folder, port, "Juniper") as (scout, juniper):
        assert scout.world[-5:-2] == ["0", "0", "0"] and juniper.world[-5:-2] == ["1", "1", "1"]
        assert command(scout, "list") == denied
        assert command(juniper, "list") == ["Admins: Chris, Juniper, chris"]
        assert command(juniper, "remove chris") == ["Removed admin chris."]
        assert command(juniper, "list") == ["Admins: Chris, Juniper"]
        assert not changes(scout)
        print("PASS: grants and removals survived restart, offline removal preserved the online admin")

    # Exercise the block form and force a split between complete 16-character names.
    guides = [f"Trail-Guide_{i:04}" for i in range(9)]
    admins.write_text("admins:\n  - Scout\n  - Juniper  # Seasonal guide\n" +
                      "".join(f"  - {name}\n" for name in reversed(guides)))
    with host(folder, port, "Juniper") as (scout, juniper):
        lines = command(scout, "list")
        assert len(lines) > 1 and all(s.startswith("Admins: ") and len(s) <= 78 for s in lines), lines
        names = [name for line in lines for name in line.removeprefix("Admins: ").split(", ")]
        assert names == ["Juniper", "Scout", *guides], names
        assert not changes(juniper)
        juniper.send("ADMIN remove Juniper")
        assert sorted(changes(juniper)) == [["FLIGHT", "0", "0", "0", "0"],
                                            ["NOTE", "Removed", "admin", "Juniper."]]
        assert not changes(scout)
        saved = admins.read_text()
        assert "# Seasonal guide" in saved and "Juniper" not in saved
        print("PASS: private multi-line list, self-removal and preserved YAML comment")


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        folder = Path(tmp)
        shutil.copy2(stage / "SkyboxServer.exe", folder)
        shutil.copytree(stage / "engine/runtime", folder / "engine/runtime")
        (folder / "assets").mkdir()
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        (folder / "world.yaml").write_text(
            f"seed: 4567\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
            "max_players: 4\nwalk_mps: 4\nsprint_mps: 8\nocean: true\n"
            "allow_flight: false\nallow_teleport: false\n")
        check(folder, port)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
