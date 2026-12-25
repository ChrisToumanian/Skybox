"""Check live world controls, independent permissions and non-destructive planet changes."""
import contextlib
import math
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host, Client, edit_pack


def transition(client, seed):
    msg = client.read("PLANET")
    assert msg[2] == str(seed)
    result = []
    while True:
        row = client.read()
        if row[0] == "READY":
            break
        assert row[0] in ("BLOCK", "MARK"), row
        result.append(row)
    # A late input from the previous world must not create a block here.
    client.send(f"ACT 0 0 -0.7 0\nSYNC {msg[1]}\nPING")
    client.read("PONG")
    return result, tuple(map(float, msg[3:6]))


def check(stage, folder):
    shutil.copytree(stage, folder, ignore=shutil.ignore_patterns("data", "cache", "profile*", "*.log"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    yaml = folder / "world.yaml"
    defaults = yaml.read_text()
    assert "allow_flight: false" in defaults and "allow_teleport: false" in defaults
    yaml.write_text(f"# header\nseed: 4567  # keep\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
                    "max_players: 6\nwalk_mps: 4\nsprint_mps: 8\nocean: true\nday_minutes: 23\n"
                    "allow_flight: false\nallow_teleport: false\n")
    admins = folder / "admins.yaml"
    admins.write_text("admins: [Scout]\n")
    pack = folder / "assets" / "Blocks.skypack"
    edit_pack(pack, {"blocks.yaml": lambda text: text.replace("starter_pier: true", "starter_pier: false")})
    with host(folder, port, "Dune") as (a, b):
        assert a.world[-5:-2] == ["1","1","1"] and b.world[-5:-2] == ["0","0","0"]
        assert a.places == ["Dunes"] and not b.places
        a.send("CHAT Meet at the pier? 🌊")
        assert a.read("CHAT") == b.read("CHAT") == ["CHAT","Scout","Meet","at","the","pier?","🌊"]
        for message in ("again", "/quit", "x"*181, "bad\ttext"):
            a.send("CHAT "+message)
            a.read("NOTE")
        b.send("CHAT Yes")
        assert b.read("CHAT") == a.read("CHAT") == ["CHAT","Dune","Yes"]
        print("PASS: global chat, server names, Unicode, rate limit and command isolation")
        for cmd in ("ENV 0 1 1", "REGENERATE 4567 42", "SETSPAWN"):
            b.send(cmd)
            b.read("WORLD_ERROR")
        b.send("TELEPORT .9 .4")
        b.read("NOTE")
        a.send("ENV 1440 1 7")
        a.read("WORLD_ERROR")
        time.sleep(.3)
        a.send("ENV 1110 1 3")
        env = a.read("ENV")
        assert env == b.read("ENV") and env[2:5] == ["0","0","1"] and env[8:10] == ["3","START"] and float(env[10]) > 0
        lon = math.atan2(a.foot[2], a.foot[0])
        assert abs((float(env[1])-lon*12/math.pi)%24-18.5) < .001
        assert math.dist([x/math.hypot(*a.foot) for x in a.foot], list(map(float,env[5:8])))<.0001
        a.read("WORLD_OK")
        with contextlib.closing(Client(port, "Late")) as late:
            assert late.environment == env and late.world[2:5] == env[1:4]
        time.sleep(.3)
        a.send("ENV -1 1 2")
        rain=a.read("ENV")
        assert rain == b.read("ENV") and rain[1]==env[1] and rain[8]=="2" and float(rain[10]) > float(env[10])
        a.read("WORLD_OK")
        time.sleep(.3)
        a.send("ENV 840 1 -1")
        clock=a.read("ENV")
        assert clock==b.read("ENV") and clock[4:]==rain[4:]
        a.read("WORLD_OK")
        time.sleep(.3)
        a.send("ENV -1 0 0")
        assert a.read("ENV") == b.read("ENV")
        a.read("WORLD_OK")
        with contextlib.closing(Client(port, "Later")) as late:
            assert late.world[3:5] == ["23", "0"]
        print("PASS: non-admin denial, clock freeze, resume, original day length, weather and later joins")
        yaml.write_text(yaml.read_text().replace("allow_flight: false", "allow_flight: true"))
        assert b.read("FLIGHT")[1:] == ["0","0","1","0"]
        a.read("FLIGHT")
        b.send("FLY")
        assert b.read("FLIGHT")[2] == "1"
        b.read("POSE")
        b.send("TELEPORT .5 .5")
        b.read("NOTE")
        yaml.write_text(yaml.read_text().replace("flight: true", "flight: false").replace("teleport: false", "teleport: true"))
        assert b.read("FLIGHT")[1:] == ["0","0","0","1"]
        assert b.read("MARK") == ["MARK", "Dunes"]
        assert a.read("FLIGHT")[1:] == ["1","0","1","1"]
        b.send("TELEPORT -1 0.1")
        b.read("NOTE")
        b.send("TELEPORT 0.75 0.5")
        arrival = b.read("ARRIVE")
        assert abs(float(arrival[1])) < .01 and abs(float(arrival[2])) < .01 and float(arrival[3]) >= 16000
        print("PASS: independent flight and teleport permissions, live revocation and server-side coordinates")
        pack.rename(pack.with_suffix(".disabled"))
        for peer in (a, b):
            tools = peer.read()
            while peer is b and tools[0] == "POSE":  # Settling at the waterline.
                tools = peer.read()
            assert tools[0] == "TOOLS" and tools[4] == "0", tools
            peer.read("TOOLS_READY")
        a.send("ACT 0 0 -0.73 0\nPING")
        a.read("PONG")
        for yaw in (0, 1, -1, 2):
            time.sleep(.12)
            a.send(f"ACT 0 {yaw} -.73 7\nPING")
            block = a.read()
            if block[0] == "BLOCK":
                a.read("PONG")
                break
        assert block[0] == "BLOCK" and block[12] == "14"
        b.send("PING")
        b.read("PONG")  # The new table is on the other side of the planet.
        pack.with_suffix(".disabled").rename(pack)
        for peer in (a, b):
            assert peer.read("TOOLS")[4] == "1"
            for _ in range(1008):
                peer.read("TRI")
            peer.read("TOOLS_READY")
        print("PASS: live Blocks pack removal keeps other packs usable, hot installation refreshes tools")
        a.send("SAVE Lookout")
        assert a.read("MARK") == b.read("MARK")
        a.read("NOTE")
        assert a.spawn_capable and b.spawn_capable
        for peer in (a,b):
            peer.send("WATCHSPAWN\nPING")
            peer.read("PONG")
        a.send("SETSPAWN")
        home = a.read("SPAWN")
        assert home == b.read("SPAWN") and math.dist(tuple(map(float,home[1:])),a.foot)<.01
        a.read("SPAWN_OK")
        b.send("PING")
        b.read("PONG")  # No command or confirmation leaked to a second player.
        with contextlib.closing(Client(port,"Newcomer")) as newcomer:
            assert math.dist(newcomer.foot, a.foot) < .01
            assert newcomer.blocks == [block]
            newcomer.send("WATCHSPAWN")
            assert newcomer.read("SPAWN") == home
        assert a.read("PRESENCE")[1:] == ["Newcomer","joined"]
        assert a.read("PRESENCE")[1:] == ["Newcomer","left"]
        time.sleep(.3)
        original = yaml.read_bytes()
        a.send('REGENERATE 4567 18 "../elsewhere"')
        a.read("WORLD_ERROR")
        assert yaml.read_bytes() == original
        time.sleep(.3)
        broken = folder / "worlds/Skybox/data/98-16000-coast.owb"
        broken.write_text("broken save")
        a.send("REGENERATE 4567 98")
        a.read("WORLD_ERROR")
        assert original == yaml.read_bytes()
        time.sleep(2.1)
        a.send("REGENERATE 4567 4294967295")
        assert transition(a, 4294967295)[0] == transition(b, 4294967295)[0] == [["MARK", "Dunes"]]
        assert yaml.read_bytes() == original.replace(b"4567  #", b"4294967295  #")
        assert a.walk(False) > 0
        time.sleep(2.1)
        a.send("REGENERATE 4294967295 4567")
        snap, foot = transition(a, 4567)
        assert snap == [["MARK", "Dunes"], ["MARK", "Lookout"], block]
        assert transition(b, 4567)[0] == [["MARK", "Dunes"], ["MARK", "Lookout"]]
        assert math.dist(foot, tuple(map(float, a.welcome[6:9]))) < .01
        assert yaml.read_bytes() == original
        with contextlib.closing(Client(port,"NewTraveler")) as visitor:
            assert math.dist(visitor.foot, foot) < .01
            visitor.send("GO Dunes")
            assert visitor.read("ARRIVE")[-1] == "Dunes"
        admins.write_text("admins: []\n")
        assert a.read("FLIGHT")[1] == "0"
        a.send("REGENERATE 4567 42")
        a.read("WORLD_ERROR")
    with host(folder, port, "Dune") as (walker, bystander):
        for peer in (walker,bystander):
            peer.send("GO Meadow")
            peer.read("ARRIVE")
        def step(peer, seq):
            peer.send(f"MOVE {seq} 0 1 0 0 0 0")
            pose = peer.read("POSE")
            assert int(pose[1]) == seq
            time.sleep(.017)
            return tuple(map(float,pose[2:5]))
        for i in range(1,20):
            start = step(bystander,i)
        end = start
        closest = 5.
        for i in range(1,61):
            here = step(walker,i)
            bystander.send("PING")
            while True:
                msg = bystander.read()
                if msg[0] == "PONG":
                    break
                assert msg[:2] == ["POSE","19"]
                end = tuple(map(float,msg[2:5]))
            closest = min(closest, math.dist(here,end))
        assert .66 < closest < .73 and .005 < math.dist(start,end) < .2
        assert math.dist(here,end)>1.5
        print("PASS: two clients slide past each other and receive the small server-side shove")
    print("PASS: rejected corrupt world, two-client transition, stale command filtering, restored save and seed")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        check(stage, Path(tmp)/"admin test")
