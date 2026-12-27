"""Exercise per-player delete history on a disposable server with two TCP clients."""
import math
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import sync
from inset import setup
from integration import edit_pack, host


def act(actor, observer, command):
    def changes(client):
        return [r for r in sync(client) if r[0] in ("DELETE", "BLOCK", "UPROOT", "RESTORE_PLANT", "ERROR")]

    time.sleep(.08)  # Server enforces a 50 ms action interval even with pack cooldown disabled.
    actor.send(command)
    rows = changes(actor)
    seen = changes(observer)
    assert rows == seen, (command, rows, seen)
    return rows


def remove(actor, observer, block):
    cmd = f"ACT 1 {actor.aim_at(block)} 0 TARGET {block[1]}"
    assert act(actor, observer, cmd) == [["DELETE", block[1]]], block
    return cmd


def check_blocks(builder, watcher):
    assert builder.blocks == watcher.blocks and len(builder.blocks) == 34
    deck, *posts = builder.blocks
    first = posts[0]
    assert not act(builder, watcher, "UNDO_DELETE")
    stale = remove(builder, watcher, first)
    assert not act(watcher, builder, "UNDO_DELETE")
    assert not act(builder, watcher, stale)  # A delayed click must not remove the deck.

    # Put an obstruction at the deleted post's base. Both players should be
    # able to retry their own undo when the other player's piece is gone.
    blocker, = act(builder, watcher, f"ACT 0 0 {-math.atan2(1.68, 4.8)} 0")
    assert blocker[0] == "BLOCK" and blocker[1] != first[1], blocker
    assert not act(builder, watcher, "UNDO_DELETE")
    remove(watcher, builder, blocker)
    assert act(builder, watcher, "UNDO_DELETE") == [first]
    assert not act(watcher, builder, "UNDO_DELETE")
    assert not act(builder, watcher, "UNDO_DELETE")
    print("PASS: stale clicks, private histories, blocked restore and successful retry")

    for post in posts:
        stale = remove(builder, watcher, post)
    assert not act(builder, watcher, stale)
    # The duplicate request must not evict a valid entry from a full history.
    for post in reversed(posts[-32:]):
        assert act(builder, watcher, "UNDO_DELETE") == [post], post
    assert not act(builder, watcher, "UNDO_DELETE")
    print("PASS: last 32 successful deletions restored in reverse order with IDs, transforms and paint")
    return [deck, *posts[-32:]]


def check_plants(builder, watcher, exe):
    lines = subprocess.check_output([exe, "--clearing"], text=True).splitlines()
    hits = [line for line in lines if line.startswith("UPROOT ")]
    assert len(hits) >= 2
    for client in (builder, watcher):
        client.send("GO Meadow")
        client.read("ARRIVE")
    # Leave one root cleared so that a restart must distinguish the two.
    for hit in hits[:2]:
        removed, = act(builder, watcher, hit)
        assert removed[:2] == hit.split()[:2], removed
    assert not act(builder, watcher, hits[1])
    assert not act(watcher, builder, "UNDO_DELETE")
    assert act(builder, watcher, "UNDO_DELETE") == [["RESTORE_PLANT", *removed[1:]]]
    return {hits[0].split()[1]}


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        folder = Path(tmp)/"undo"
        save = setup(stage, folder, port)
        edit_pack(folder/"assets"/"Blocks.skypack", {
            "blocks.yaml": lambda text: text.replace("cooldown_ms: 160", "cooldown_ms: 0")})
        with (folder/"world.yaml").open("a") as config:
            config.write("allow_teleport: true\n")
        # A thin plaza surface directly over a solid base. Both users fall
        # onto the underlay before Scout undoes the accidental deletion.
        save.write_text("OWB1 2 3\n1 0 45399.5 0 1 0 0 0 1 0 1 0\n"
                        "2 0 45400.081 0 1 0 0 0 1 0 1 0\n"
                        "COLORS 0 3\nSTRETCH 126 1 106 126 .162 106\n")
        save.with_suffix(".places").write_text("P Scout 0 45400.162 0 1 0 0\nP Watcher 1 45400.162 0 1 0 0\n")
        with host(folder, port, "Watcher") as (builder, watcher):
            base, surface = builder.blocks
            remove(builder, watcher, surface)
            time.sleep(.6)
            assert act(builder, watcher, "UNDO_DELETE") == [surface]
        with host(folder, port, "Watcher") as (builder, watcher):
            assert builder.blocks == watcher.blocks == [base, surface]
            print("PASS: occupied plaza tile restored with paint and dimensions after restart")
        # Narrow rotated posts around Scout, all visible and within reach.
        with save.open("w") as file:
            file.write("OWB1 34 35\n1 0 45399.5 0 1 0 0 0 1 0 1 0\n")
            for i in range(33):
                angle = math.tau*i/33
                x, z = 4.8*math.sin(angle), -4.8*math.cos(angle)
                file.write(f"{i+2} {x} 45400.5 {z} .8 0 .6 0 1 0 1 2\n")
            file.write("COLORS 0" + " 3"*33 + "\nSTRETCH 120 1 120" + " .22 1 .32"*33 + "\n")
        save.with_suffix(".places").write_text("P Scout 0 45400 0 1 0 0\nP Watcher 1 45400 0 1 0 0\n")
        with host(folder, port, "Watcher") as peers:
            expected = check_blocks(*peers)
        with host(folder, port, "Watcher") as (builder, watcher):
            assert builder.blocks == watcher.blocks == expected
            assert not act(watcher, builder, "UNDO_DELETE")  # No old blocker history.
            print("PASS: both players loaded the restored objects after server restart")
            exe = stage.parent/"native/Release/PlantTests.exe"
            if not exe.exists():
                exe = Path(__file__).resolve().parents[1]/"build/Release/PlantTests.exe"
            cleared = check_plants(builder, watcher, exe)
        with host(folder, port, "Watcher") as (builder, watcher):
            assert builder.cleared == watcher.cleared == cleared
            assert not act(builder, watcher, "UNDO_DELETE")
            print("PASS: plant restoration replicated and persisted, undo history stayed session-local")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
