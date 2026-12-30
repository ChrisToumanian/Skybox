"""Exercise public destinations and live travel permissions on private server copies."""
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
from integration import Client, host


def position(row):
    return tuple(map(float, row[1:4]))


def check(folder, port):
    config = folder / "world.yaml"
    original = config.read_text()
    assert "allow_teleport" not in original

    def watch(peer):
        assert peer.tp_capable and peer.tp_policy and peer.camera_capable
        peer.send("WATCHSPAWN\nWATCHTP\nPING")

    def travel(peer, label, display, point):
        peer.send("TP " + label)
        event = peer.read("ARRIVE")
        assert " ".join(event[7:]) == display and math.dist(position(event), point) < .01, event

    def note(peer, command):
        peer.send(command)
        return " ".join(peer.read("NOTE")[1:])

    def policy(admin, guest, enabled, *, change=False):
        time.sleep(.27)  # Per-peer administrative command cooldown.
        command = "ADMIN teleport"
        if change:
            command += " on" if enabled else " off"
        admin.send(command)
        if change:
            assert admin.read("FLIGHT")[1:] == ["1", "0", "1", "1"]
            assert guest.read("FLIGHT")[1:] == ["0", "0", "0", str(int(enabled))]
            if enabled and "Dunes" not in guest.places:
                assert guest.read("MARK") == ["MARK", "Dunes"]
        status = "everyone." if enabled else "admins only."
        assert " ".join(admin.read("NOTE")[1:]) == "Teleportation: " + status
        # Only the caller receives the management reply.
        guest.send("PING")
        guest.read("PONG")

    def restricted(guest):
        for cmd in ("TP Spawn", "TP Desert Lookout", "GO Meadow", "GO Cabin",
                    "TELEPORT .2 .1", "SAVE Denied"):
            assert note(guest, cmd) == "Teleportation is disabled.", cmd

    with host(folder, port, "Hiker") as (admin, guest):
        for peer in (admin, guest):
            watch(peer)
            initial = position(peer.read("SPAWN"))
            assert math.dist(initial, admin.foot) < .05 and math.dist(initial, guest.foot) < .05
            peer.read("PONG")
        assert guest.world[-5:-2] == ["0", "0", "1"]
        assert note(guest, "ADMIN teleport off") == "Administrator access required."
        policy(admin, guest, True)
        assert config.read_text() == original
        assert "Administrator" in note(guest,"SETTP Desert Lookout")
        assert note(guest, "SAVE Cabin") == "Administrator access required."
        # The denied save must neither reserve the name nor announce a MARK.
        admin.send("SAVE Cabin")
        assert admin.read("MARK") == guest.read("MARK") == ["MARK", "Cabin"]
        admin.read("NOTE")
        assert "Unknown" in note(guest,"TP Cabin")
        travel(guest, "sPaWn", "Spawn", initial)
        assert "Unknown" in note(guest,"TP Meadow")
        time.sleep(.27)
        admin.send("SETSPAWN")
        home = admin.read("SPAWN")
        assert home == guest.read("SPAWN")
        admin.read("SPAWN_OK")
        time.sleep(.3)
        assert "/setspawn" in note(admin,"SETTP spAwn")
        for invalid in ("", "a"*33, '../?', '"new"'):
            time.sleep(.27)
            assert "valid" in note(admin,"SETTP "+invalid)
        admin.send("GO Meadow")
        origin=position(admin.read("ARRIVE"))
        time.sleep(.3)
        admin.send("SETTP    Desert   Lookout")
        first=admin.read("TPPIN")
        assert first==guest.read("TPPIN") and first[4:]==["Desert","Lookout"]
        assert math.dist(origin,position(first))<.05
        assert admin.read("NOTE")[1:]==["Saved","teleport","Desert","Lookout"]
        # No private replies leak into another player's stream.
        guest.send("PING")
        guest.read("PONG")
        travel(guest,"deSErt    LOOKOUT","Desert Lookout",position(first))
        assert "wait" in note(guest,"TP Spawn")
        time.sleep(.55)
        travel(guest,"spawn","Spawn",position(home))
        admin.send("GO Cove")
        changed=position(admin.read("ARRIVE"))
        assert math.dist(changed,origin)>5
        assert note(admin, "SETTP DESERT Lookout") == "Name is taken."
        guest.send("PING")
        guest.read("PONG")  # Duplicate did not broadcast a move.
        with contextlib.closing(Client(port,"Late")) as late:
            watch(late)
            assert late.read("SPAWN")==home and late.read("TPPIN")==first
            late.read("PONG")
        print("PASS: public pin and spawn, command isolation, admin validation, duplicate and late join")
        policy(admin, guest, False, change=True)
        assert "allow_teleport: false" in config.read_text().splitlines()
        restricted(guest)
        policy(admin, guest, False)
        # Administrators retain both public and unrestricted routes.
        travel(admin, "Spawn", "Spawn", position(home))
        time.sleep(.55)
        travel(admin, "Desert Lookout", "Desert Lookout", position(first))
        time.sleep(.55)
        admin.send("GO Meadow")
        assert math.dist(position(admin.read("ARRIVE")), origin) < .05
        time.sleep(.55)
        admin.send("SAVE Denied")
        assert admin.read("MARK") == guest.read("MARK") == ["MARK", "Denied"]
        admin.read("NOTE")
        time.sleep(.55)
        admin.send("TELEPORT .75 .5")
        assert admin.read("ARRIVE")[-1] == "Teleported"
        print("PASS: live guest revocation across every route, full administrator travel and landmark creation")
    with host(folder, port, "Second") as (admin, guest):
        assert guest.world[-5:-2] == ["0", "0", "0"]
        assert admin.world[-5:-2] == ["1", "1", "1"]
        policy(admin, guest, False)
        restricted(guest)
        assert note(guest, "ADMIN teleport on") == "Administrator access required."
        policy(admin, guest, True, change=True)
        assert "allow_teleport: true" in config.read_text().splitlines()
        assert note(guest, "SAVE Guest") == "Administrator access required."
        watch(guest)
        assert guest.read("SPAWN")==home and guest.read("TPPIN")==first
        guest.read("PONG")
        travel(guest,"Desert Lookout","Desert Lookout",position(first))
        time.sleep(.55)
        guest.send("GO Meadow")
        assert math.dist(position(guest.read("ARRIVE")), origin) < .05
        time.sleep(.55)
        guest.send("TELEPORT .75 .5")
        assert guest.read("ARRIVE")[-1] == "Teleported"
        print("PASS: restriction survived restart and live re-enabling restored guest travel")
    with host(folder, port, "Returning") as (admin, guest):
        assert guest.world[-5:-2] == ["0", "0", "1"]
        policy(admin, guest, True)
        travel(guest, "Spawn", "Spawn", position(home))
        print("PASS: enabled guest policy and saved Spawn persisted across restart")


def run(stage, tour):
    with tempfile.TemporaryDirectory(dir=stage.parent) as temp:
        folder = Path(temp)/"teleport test"
        shutil.copytree(stage,folder,ignore=shutil.ignore_patterns("worlds","cache","profile*","*.log"))
        with socket.socket() as sock:
            sock.bind(("127.0.0.1",0))
            port=sock.getsockname()[1]
        config=folder/"world.yaml"
        config.write_text(f'world_name: "Tour"\nseed: 3081991\nradius_m: 45000\nport: {port}\nbind: 127.0.0.1\n'
                          'max_players: 6\nwalk_mps: 4\nsprint_mps: 8\nocean: true\nday_minutes: 0\n'
                          'start_hour: 7.8\nweather: 1\n')
        (folder/"admins.yaml").write_text("admins: [Scout]\n")
        if not tour:
            check(folder,port)
            return
        shutil.copytree(tour/"data",folder/"worlds"/"Tour"/"data")
        out=tour/"probe"
        out.mkdir(exist_ok=True)
        (out/"tour.probe").touch()
        with host(folder,port,"Walker") as (admin,guest):
            for name in ("Chalet","Villa","Desert Lookout","Manhattan","Spawn"):
                guest.send("TP "+name)
                event=guest.read()
                while event[0]=="POSE":  # Floor correction at the previous stop.
                    event=guest.read()
                assert event[0]=="ARRIVE" and " ".join(event[7:])==name,event
                time.sleep(.54)
            # Let the probe visit the shared spawn without collision shoves.
            guest.close()
            admin.close()
            result=subprocess.run([folder/"Skybox.exe","--probe",str(port),out],cwd=folder,timeout=160)
            print((out/"probe.txt").read_text())
            if result.returncode:
                print((folder/"engine/client.log").read_text()[-500:])
                result.check_returncode()
            assert "PASS: tour markers" in (out/"probe.txt").read_text()


if __name__=="__main__":
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve() if len(sys.argv)>2 else None)
