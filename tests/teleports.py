"""Exercise public map destinations on private server copies, with coordinate travel off."""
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
    def watch(peer):
        assert peer.tp_capable
        peer.send("WATCHSPAWN\nWATCHTP\nPING")

    def travel(peer, label, display, point):
        peer.send("TP " + label)
        event = peer.read("ARRIVE")
        assert " ".join(event[7:]) == display and math.dist(position(event), point) < .01, event

    def deny(peer, command):
        peer.send(command)
        return " ".join(peer.read("NOTE")[1:])

    with host(folder, port, "Hiker") as (admin, guest):
        for peer in (admin, guest):
            watch(peer)
            peer.read("PONG")
        assert "Administrator" in deny(guest,"SETTP Desert Lookout")
        assert "disabled" in deny(guest,"TELEPORT .2 .1")
        assert "disabled" in deny(guest,"GO Meadow")
        assert "disabled" in deny(guest,"SAVE Cabin")
        # The denied save must neither reserve the name nor announce a MARK.
        admin.send("SAVE Cabin")
        assert admin.read("MARK") == guest.read("MARK") == ["MARK", "Cabin"]
        admin.read("NOTE")
        assert "disabled" in deny(guest,"GO Cabin")
        assert "Unknown" in deny(guest,"TP Cabin")
        assert "not been set" in deny(guest,"TP Spawn")
        assert "Unknown" in deny(guest,"TP Meadow")
        admin.send("SETSPAWN")
        home = admin.read("SPAWN")
        assert home == guest.read("SPAWN")
        admin.read("SPAWN_OK")
        time.sleep(.3)
        assert "/setspawn" in deny(admin,"SETTP spAwn")
        for invalid in ("", "a"*33, '../?', '"new"'):
            time.sleep(.27)
            assert "valid" in deny(admin,"SETTP "+invalid)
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
        assert "wait" in deny(guest,"TP Spawn")
        time.sleep(.55)
        travel(guest,"spawn","Spawn",position(home))
        admin.send("GO Cove")
        changed=position(admin.read("ARRIVE"))
        admin.send("SETTP DESERT Lookout")
        moved=admin.read("TPPIN")
        assert moved==guest.read("TPPIN") and moved[4:]==["DESERT","Lookout"]
        assert math.dist(position(moved),changed)<.05 and math.dist(changed,origin)>5
        admin.read("NOTE")
        with contextlib.closing(Client(port,"Late")) as late:
            watch(late)
            assert late.read("SPAWN")==home and late.read("TPPIN")==moved
            late.read("PONG")
        print("PASS: public pin and spawn, command isolation, admin validation, live move and late join")
    with host(folder, port, "Second") as (_, guest):
        watch(guest)
        assert guest.read("SPAWN")==home and guest.read("TPPIN")==moved
        guest.read("PONG")
        travel(guest,"Desert Lookout","DESERT Lookout",position(moved))
        assert "disabled" in deny(guest,"TELEPORT .9 .4")
        print("PASS: named travel after restart with arbitrary teleportation disabled")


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
                          'start_hour: 7.8\nweather: 1\nallow_teleport: false\n')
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
