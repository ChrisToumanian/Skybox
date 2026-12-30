"""Multiplayer map and cross-body travel on isolated copies of the server."""
import contextlib
import math
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import Client
from orbit import Traveler, host
from teleports import position


def note(peer, command):
    peer.send(command)
    return " ".join(peer.read("NOTE")[1:])


def batch(peer, header):
    players = header[0] == "ATLAS_PLAYERS"
    assert players or header[0] == "ATLAS_BEGIN", header
    entries = {}
    while True:
        row = peer.read()
        if row[0] == ("ATLAS_DONE" if players else "ATLAS_END"):
            return entries
        if players:
            assert row[0] == "ATLAS_PLAYER", row
        else:
            assert row[0] in ("ATLAS_PIN", "ATLAS_SPAWN"), row
        name = "Spawn" if row[0] == "ATLAS_SPAWN" else " ".join(row[4:])
        assert name and name not in entries, row
        entries[name] = position(row)


def watch(peer, slot):
    peer.send(f"WATCHMAP {slot}")
    return snapshot(peer, slot)


def snapshot(peer, slot):
    # A previous periodic snapshot may already be in flight on a switch.
    for _ in range(6):
        header = peer.read()
        if header[0] != "ATLAS_PLAYERS":
            break
        batch(peer, header)
    assert header == ["ATLAS_BEGIN", str(slot)], header
    pins = batch(peer, header)
    return pins, players(peer, slot)


def players(peer, slot):
    header = peer.read("ATLAS_PLAYERS")
    assert int(header[1]) == slot, header
    return batch(peer, header)


def close_map(peer):
    peer.send("WATCHMAP -1\nPING")
    while (header := peer.read())[0] != "PONG":
        batch(peer, header)


def setup(stage, folder, seed, radius, admins):
    shutil.copytree(stage, folder, ignore=shutil.ignore_patterns("worlds", "data", "cache", "profile*", "*.log"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (folder / "world.yaml").write_text(
        f"seed: {seed}\nradius_m: {radius}\nport: {port}\nbind: 127.0.0.1\n"
        "max_players: 6\nwalk_mps: 4\nsprint_mps: 8\nocean: true\nday_minutes: 23\n"
        "allow_flight: false\nallow_teleport: true\n")
    (folder / "admins.yaml").write_text(f"admins: [{admins}]\n")
    return port


def graphics(stage, folder):
    seed, radius = 4113505927, 45000
    port = setup(stage, folder, seed, radius, "Luna, Mesa-7")
    output = Path(__file__).resolve().parents[1] / "build" / "atlas-shots"
    output.mkdir(exist_ok=True, parents=True)
    marker = output / "atlas.probe"
    marker.touch()
    report = output / "probe.txt"
    log = folder / "engine" / "client.log"

    class MoonTraveler(Traveler):
        def system(self, index, all_biomes=True):
            assert Client.read(self, "SYSTEM")[1:] == [str(seed), str(radius), str(index), "1", "1"]

    with host(folder, port) as (a, b), contextlib.closing(MoonTraveler(port, "Luna")) as luna:
        a.close()
        b.close()
        luna.send(f"ORBIT {seed} 1 .41 .41")
        luna.transition(1)
        assert note(luna, "SETTP Lunar Base") == "Saved teleport Lunar Base"
        time.sleep(.55)
        luna.send("TELEPORT .58 .57")  # Leave the pin and the player separately clickable.
        luna.read("ARRIVE")
        print("Luna is on the Moon. Capturing to", output, flush=True)
        try:
            with subprocess.Popen([folder / "Skybox.exe", "--probe", str(port), output], cwd=folder) as client:
                try:
                    deadline = time.monotonic() + 180
                    while client.poll() is None:
                        if time.monotonic() >= deadline:
                            raise TimeoutError("Atlas probe timed out")
                        try:
                            client.wait(timeout=8)
                        except subprocess.TimeoutExpired:
                            luna.send("PING")
                            luna.read("PONG")
                finally:
                    if client.poll() is None:
                        client.terminate()
            if client.returncode:
                raise subprocess.CalledProcessError(client.returncode, client.args)
            assert report.is_file() and report.stat().st_mtime_ns >= marker.stat().st_mtime_ns, "Missing atlas probe report"
            result = report.read_text(errors="replace")
            assert "PASS: first join" in result and "PASS: M, selector, Moon" in result
        except Exception:
            if log.is_file():
                print(log.read_text(errors="replace")[-2000:])
            raise
        finally:
            if report.is_file():
                print(report.read_text(errors="replace"))


def check(stage, folder):
    port = setup(stage, folder, 4567, 16000, "Scout, Pilot")
    with host(folder, port, "Walker") as (scout, _), contextlib.closing(Traveler(port, "Nova")) as nova:
        assert nova.atlas_capable and nova.clear_capable
        # A planet must have a real Spawn before the first player visits it.
        untouched, visitors = watch(nova, 1)
        assert untouched.keys() == {"Spawn"} and not visitors
        moon_entry = untouched["Spawn"]
        other, visitors = watch(nova, 2)
        assert other.keys() == {"Spawn"} and not visitors
        close_map(nova)
        scout.send("gO meAdOw")
        marker = position(scout.read("ARRIVE"))
        time.sleep(.28)
        # A player can log in after a public pin was named.
        assert note(scout, "SETTP Pilot") == "Saved teleport Pilot"
        with contextlib.closing(Traveler(port, "Pilot")) as pilot:
            pilot.travel("1", 1)
            assert math.dist(pilot.foot, moon_entry) < .05
            pilot.send("WATCHSPAWN")
            assert math.dist(position(pilot.read("SPAWN")), moon_entry) < .05
            time.sleep(.55)
            pilot.send("TELEPORT .25 .5")
            pilot.read("ARRIVE")
            home, local = watch(nova, 0)
            assert home.keys() == {"Pilot", "Spawn"} and local.keys() == {"Scout", "Walker"}
            assert math.dist(home["Pilot"], marker) < .05
            assert math.dist(home["Spawn"], nova.foot) < .05
            defaults, visitors = watch(nova, 1)
            assert defaults == untouched and visitors.keys() == {"Pilot"}
            assert note(pilot, "SETTP Crater View") == "Saved teleport Crater View"
            moon, remote = snapshot(nova, 1)
            assert moon.keys() == {"Crater View", "Spawn"} and remote.keys() == {"Pilot"}
            assert moon["Spawn"] == moon_entry
            crater = moon["Crater View"]
            assert math.dist(crater, remote["Pilot"]) < .05
            time.sleep(.55)
            assert note(scout, "SETTP crATer   VIEW") == "Name is taken."
            assert "newer client" in note(scout, "TP crATEr View")  # Legacy HELLO without SYSTEM.
            assert note(pilot, "SETTP sCoUt") == "Name is taken."
            pilot.send("TELEPORT .75 .5")
            target = position(pilot.read("ARRIVE"))
            assert math.dist(target, crater) > 500
            for _ in range(5):
                latest = players(nova, 1)
                if math.dist(latest["Pilot"], target) < .05:
                    break
            else:
                raise AssertionError((latest, target))
            close_map(nova)
            time.sleep(.65)
            nova.send("PING")
            nova.read("PONG")  # No periodic updates after closing the map.
            assert note(nova, "TPPINTO 1 piLoT") == "Unknown destination."
            nova.send("TPPLAYER pILoT")
            nova.transition(1)
            assert .5 < math.dist(nova.foot, target) < 3
            time.sleep(.55)
            # The command stays on the current body. Only an explicit map
            # click can request the Spawn of another body.
            nova.send("tP sPaWn")
            arrival = nova.read("ARRIVE")
            assert arrival[7:] == ["Spawn"] and math.dist(nova.foot, moon_entry) < .05
            time.sleep(.55)
            nova.send("TPPINTO 0 Spawn")
            nova.transition(0)
            assert math.dist(nova.foot, home["Spawn"]) < .05
            time.sleep(.55)
            nova.send("Tp PiLoT")  # The live player wins over the pin.
            nova.transition(1)
            assert .5 < math.dist(nova.foot, target) < 3
            time.sleep(.55)
            nova.send("tp PILOT")
            assert nova.read("ARRIVE")[7:] == ["Pilot"]
            nova.send("WATCHSPAWN")
            assert math.dist(position(nova.read("SPAWN")), moon_entry) < .05
            pilot.send("SETSPAWN")
            updated = pilot.read("SPAWN")
            assert updated == nova.read("SPAWN") and math.dist(position(updated), target) < .05
            pilot.read("SPAWN_OK")
            time.sleep(.55)
            nova.send("TP spAWn")
            assert math.dist(position(nova.read("ARRIVE")), target) < .05
            time.sleep(.55)
            nova.send("TPPINTO 0 piLOT")  # Explicit map click still reaches the pin.
            nova.transition(0)
            assert math.dist(nova.foot, marker) < .05
            here, _ = watch(nova, 0)
            assert here["Spawn"] == home["Spawn"]  # Lunar admin changes are local.
            changed, online = watch(nova, 1)
            assert math.dist(changed["Spawn"], target) < .05 and online.keys() == {"Pilot"}
        for _ in range(5):
            if not players(nova, 1):
                break
        else:
            raise AssertionError("Disconnected player still on the Moon map")
        close_map(nova)
        assert note(nova, "TPPLAYER Pilot") == "Player is no longer online."
        assert note(nova, "TPPINTO 4 Pilot") == "Invalid map destination."
        print("PASS  Map switches, live player locations, disconnects, mixed case and pin conflicts")

    with host(folder, port, "Walker") as (scout, _), contextlib.closing(Traveler(port, "Luna")) as luna:
        # The Moon has no players since restart. Its pin must still be reserved.
        assert note(scout, "SETTP CRATER VIEW") == "Name is taken."
        here, _ = watch(luna, 0)
        assert here["Spawn"] == home["Spawn"]
        assert watch(luna, 2)[0] == other
        pins, online = watch(luna, 1)
        assert not online and math.dist(pins["Crater View"], crater) < .05
        assert math.dist(pins["Spawn"], target) < .05
        close_map(luna)
        # Clicking Spawn must also start a previously unvisited planet.
        luna.send("TPPINTO 2 sPaWn")
        luna.transition(2)
        assert math.dist(luna.foot, other["Spawn"]) < .05
        time.sleep(.55)
        luna.send("tP   crAter    ViEw")
        luna.transition(1)
        assert math.dist(luna.foot, crater) < .05
        time.sleep(.55)
        luna.send("TPPINTO 1 sPaWn")
        assert math.dist(position(luna.read("ARRIVE")), target) < .05
        print("PASS  Shared default entries, per-world Spawn commands, map clicks and persisted admin changes")
        time.sleep(.55)
        scout.send("ADMIN teleport off")
        scout.read("FLIGHT")
        scout.read("NOTE")
        assert luna.read("FLIGHT")[-1] == "0"
        for cmd in ("tp scOUT", "Tp sPaWn", "TPPLAYER Walker", "TPPINTO 0 Pilot", "TPPINTO 0 Spawn"):
            assert note(luna, cmd) == "Teleportation is disabled.", cmd
        print("PASS  Cross-body pin persistence and guest travel policy")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        run = graphics if "--graphics" in sys.argv else check
        run(stage, Path(tmp)/"system travel test")
