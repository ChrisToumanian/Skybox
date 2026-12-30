"""Test generated relief, normal arrivals and legacy seed switches on loopback."""
import math
from pathlib import Path
import shutil
import socket
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host
from world_admin import transition


def check(stage, folder):
    (folder / "assets").mkdir()
    shutil.copy2(stage / "SkyboxServer.exe", folder)
    shutil.copytree(stage / "engine/runtime", folder / "engine/runtime")
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (folder / "admins.yaml").write_text("admins: [Scout]\n")
    yaml = folder / "world.yaml"
    settings = (f"world_name: Study\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
                "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
                "ocean: true\nclimate: true\nallow_teleport: false\n")
    defaults = (stage / "world.yaml").read_text().splitlines()
    assert "basin: true" in defaults and "weathered: true" in defaults
    # A pre-weathering configuration still generates relief2 on fresh seeds.
    yaml.write_text(settings + "basin: true\n")
    data = folder / "worlds/Study/data"
    data.mkdir(parents=True)
    classic = data / "7890-45000-climate.places"
    classic.write_text("L Archive 0 45300 0 1 0 0\n")
    original = classic.read_bytes()
    regional = data / "97102-45000-basin.places"
    regional.write_text("L Ridge 0 45300 0 1 0 0\n")
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF2") as (a, b):
        assert a.climate and b.climate
        assert "Basin" in a.places and "Basin" not in b.places
        initial = a.foot
        assert math.dist(initial, b.foot) < .05, "Players must share the same entry"
        b.send("GO Basin")
        assert "disabled" in " ".join(b.read("NOTE"))
        a.send("GO Basin")
        assert a.read("ARRIVE")[-1] == "Basin"
        lookout = a.foot
        assert all(math.dist(site, lookout) > 1 for site in (initial, b.foot))
        assert 45000 < math.hypot(*lookout) < 45500
        assert (data / "3081991-45000-relief2.places").is_file()
        assert not (data / "3081991-45000-basin.places").exists()
        assert classic.read_bytes() == original
        a.send("REGENERATE 3081991 7890")
        for player in (a, b):
            rows, _ = transition(player, 7890)
            assert ["MARK", "Archive"] in rows and ["MARK", "Basin"] not in rows
        assert not (data / "7890-45000-relief2.places").exists()

    # A first-generation basin save retains its regional surface and pins
    # on both a live seed switch and a restart.
    with host(folder, port, "Hiker") as (a, b):
        assert a.climate and "Archive" in a.places and "Basin" not in a.places
        a.send("REGENERATE 7890 97102")
        for player in (a, b):
            rows, _ = transition(player, 97102, event="PLANET_BASIN")
            assert ["MARK", "Ridge"] in rows
    with host(folder, port, "Hiker", greeting="WELCOME_BASIN") as (a, b):
        assert "Ridge" in a.places and "Basin" in a.places
        assert not (data / "97102-45000-relief2.places").exists()
        # The regional flag must clear for a new seed on the same server.
        a.send("REGENERATE 97102 4124")
        for player in (a, b):
            transition(player, 4124, event="PLANET_RELIEF2")

    # Old relief worlds keep their lowland heights across seed changes.
    early = data / "2245-45000-relief.places"
    early.write_text("L Prairie 0 45020 0 1 0 0\n")
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF2") as (a, b):
        a.send("REGENERATE 4124 2245")
        for player in (a, b):
            rows, _ = transition(player, 2245, event="PLANET_RELIEF")
            assert ["MARK", "Prairie"] in rows
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF") as (a, b):
        assert "Prairie" in a.places
        assert not (data / "2245-45000-relief2.places").exists()
        a.send("REGENERATE 2245 3081991")
        for player in (a, b):
            transition(player, 3081991, event="PLANET_RELIEF2")

    # Removing the option cannot change a saved height function. A new
    # seed on the same server must still honor the older config defaults.
    yaml.write_text(settings)
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF2") as (a, b):
        assert math.dist(a.foot, lookout) < .01
        a.send("REGENERATE 3081991 555")
        for player in (a, b):
            rows, _ = transition(player, 555)
            assert ["MARK", "Basin"] not in rows

    # Enabling weathering on an existing relief2 seed must preserve the
    # old save, but switching from that seed to a new one uses relief3.
    yaml.write_text(settings + "basin: true\nweathered: true\n")
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF2") as (a, b):
        assert not (data / "3081991-45000-relief3.places").exists()
        a.send("REGENERATE 3081991 9234")
        for player in (a, b):
            transition(player, 9234, event="PLANET_RELIEF3")
    assert "weathered: true" in yaml.read_text().splitlines()
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF3") as (a, b):
        assert a.climate and b.climate
        a.send("SAVE Talus")
        assert a.read("MARK") == b.read("MARK") == ["MARK", "Talus"]
        a.read("NOTE")
        assert (data / "9234-45000-relief3.places").is_file()
        a.send("REGENERATE 9234 3081991")
        for player in (a, b):
            rows, _ = transition(player, 3081991, event="PLANET_RELIEF2")
            assert ["MARK", "Talus"] not in rows

    # Conversely, an older config must return to a weathered seed with
    # its own pins and height function. Check both peers and a restart.
    yaml.write_text(settings + "basin: true\n")
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF2") as (a, b):
        a.send("REGENERATE 3081991 9234")
        for player in (a, b):
            rows, _ = transition(player, 9234, event="PLANET_RELIEF3")
            assert ["MARK", "Talus"] in rows
    with host(folder, port, "Hiker", greeting="WELCOME_RELIEF3") as (a, b):
        assert "Talus" in a.places and "Talus" in b.places
        assert not (data / "9234-45000-relief2.places").exists()
        a.send("REGENERATE 9234 9235")
        for player in (a, b):
            transition(player, 9235, event="PLANET_RELIEF2")
    print("PASS: generated relief, weathering, normal spawns, lookout, seed changes and legacy saves")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(sys.argv[1]).resolve(), Path(tmp))
