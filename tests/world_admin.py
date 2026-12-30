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
from integration import host, Client


def local_hour(env, foot, elapsed):
    # ENV carries the reference hour at world time zero. A new weather
    # front's START timestamp is the exact world time of the same command.
    longitude = math.atan2(foot[2], foot[0])
    return (float(env[1]) + elapsed * .4 / float(env[2]) - longitude * 12 / math.pi) % 24


def transition(client, seed, *, event="PLANET", radius=None):
    msg = client.read(event)
    assert msg[2] == str(seed)
    if radius is not None:
        assert int(msg[-1]) == radius, msg
        assert abs(math.hypot(*map(float, msg[3:6])) - radius) < 500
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
    assert "allow_flight: false" in defaults and "allow_teleport: true" in defaults
    yaml.write_text(f"# header\nseed: 4567  # keep\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
                    "max_players: 6\nwalk_mps: 4\nsprint_mps: 8\nocean: true\nday_minutes: 23\n"
                    "allow_flight: false\nallow_teleport: false\n")
    admins = folder / "admins.yaml"
    admins.write_text("admins: [Scout]\n")
    pack = folder / "assets" / "Blocks.skypack"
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
        for cmd in ("ENV 0 1 1", "REGENERATE 4567 42", 'REGENERATE 4567 4567 "Skybox" 16000 45000', "SETSPAWN"):
            b.send(cmd)
            b.read("WORLD_ERROR")
        b.send("TELEPORT .9 .4")
        b.read("NOTE")
        for cmd in ("ENV 1440 1 7", "ENV 840 2 3"):
            a.send(cmd)
            a.read("WORLD_ERROR")
            time.sleep(.3)
        # Older clients send 1 in the legacy pause field. The configured
        # day length still applies when setting the clock or changing weather.
        a.send("ENV 1110 1 3")
        env = a.read("ENV")
        assert env == b.read("ENV") and env[2:5] == ["23", "0", "1"]
        assert env[8:10] == ["3", "START"] and float(env[10]) > 0
        assert abs(local_hour(env, a.foot, float(env[10])) - 18.5) < .001
        assert math.dist([x/math.hypot(*a.foot) for x in a.foot], list(map(float,env[5:8])))<.0001
        a.read("WORLD_OK")
        with contextlib.closing(Client(port, "Late")) as late:
            assert late.environment == env and late.world[2:5] == env[1:4]
        time.sleep(.3)
        a.send("ENV -1 1 2")
        rain = a.read("ENV")
        assert rain == b.read("ENV") and rain[1:4] == env[1:4]
        assert rain[8:10] == ["2", "START"] and float(rain[10]) > float(env[10])
        a.read("WORLD_OK")
        time.sleep(.3)
        a.send("ENV 840 1 -1")
        clock = a.read("ENV")
        assert clock == b.read("ENV") and clock[2:] == rain[2:]
        a.read("WORLD_OK")
        time.sleep(.3)
        a.send("ENV -1 0 0")
        clear = a.read("ENV")
        assert clear == b.read("ENV") and clear[1:4] == clock[1:4] and clear[4] == "0"
        a.read("WORLD_OK")
        with contextlib.closing(Client(port, "Later")) as late:
            assert late.world[2:5] == clock[1:4]
            # A clock-only command keeps the rain's earlier timestamp. The
            # requested 14:00 must fall between that event and the late join.
            assert local_hour(clock, a.foot, float(rain[10])) < 14
            assert local_hour(clock, a.foot, float(late.world[6])) > 14
        print("PASS: non-admin denial, running 23-minute days, weather-only changes and later joins")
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
            initial = tuple(map(float, peer.read("SPAWN")[1:]))
            assert math.dist(initial, a.foot) < .05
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
        # Reject stale or partial keys and sizes outside the supported range.
        for sizes in ("4000 45000", "16000", "16000 499", "16000 6378138", "16000 45000 extra"):
            time.sleep(.3)
            a.send(f'REGENERATE 4567 4567 "Skybox" {sizes}')
            a.read("WORLD_ERROR")
            assert yaml.read_bytes() == original
        time.sleep(2.1)
        a.send('REGENERATE 4567 4567 "Skybox" 16000 45000')
        for peer in (a, b):
            assert transition(peer, 4567, radius=45000)[0] == [["MARK", "Dunes"]]
        assert yaml.read_bytes() == original.replace(b"radius_m: 16000", b"radius_m: 45000")
        with contextlib.closing(Client(port, "Visitor")) as visitor:
            assert int(visitor.welcome[3]) == 45000
        time.sleep(2.1)
        a.send('REGENERATE 4567 4567 "Skybox" 45000 16000')
        assert transition(a, 4567, radius=16000)[0] == snap
        assert transition(b, 4567, radius=16000)[0] == [["MARK", "Dunes"], ["MARK", "Lookout"]]
        assert yaml.read_bytes() == original
        print("PASS: admin-only resizing, both clients updated and original save restored")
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

    yaml.write_text(yaml.read_text().replace("day_minutes: 23", "day_minutes: 0"))
    admins.write_text("admins: [Scout]\n")
    with host(folder, port, "Dune") as (a, b):
        assert a.world[3] == b.world[3] == "0"
        a.send("ENV 390 1 2")
        env = a.read("ENV")
        assert env == b.read("ENV") and env[2] == "45"
        assert env[8:10] == ["2", "START"]
        assert abs(local_hour(env, a.foot, float(env[10])) - 6.5) < .001
        a.read("WORLD_OK")
        print("PASS: setting time starts a 45-minute day on a world configured with day_minutes: 0")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        check(stage, Path(tmp)/"admin test")
