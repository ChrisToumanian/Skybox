"""Measure ten native-protocol walkers on an isolated loopback copy of a portable server."""
import contextlib
import ctypes
import math
from pathlib import Path
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import time

COUNT = 10
SECONDS = 10


def cpu_time(server):
    # Only the server process, excluding the simulated clients.
    times = [ctypes.c_uint64() for _ in range(4)]
    if not ctypes.windll.kernel32.GetProcessTimes(ctypes.c_void_p(int(server._handle)),
                                                   *(ctypes.byref(t) for t in times)):
        raise ctypes.WinError()
    return (times[2].value + times[3].value) / 1e7


def receive(players, state, until):
    while (left := until - time.perf_counter()) > 0:
        ready, _, _ = select.select(players, [], [], left)
        for s in ready:
            p = state[s]
            data = s.recv(65536)
            if not data:
                raise RuntimeError("server disconnected")
            p["down"] += len(data)
            *lines, p["partial"] = (p["partial"] + data).split(b"\n")
            for line in lines:
                f = line.split()
                if f[0] == b"VISITOR":
                    p["seen"].add(f[9])
                    p["updates"] += 1
                elif f[0] == b"POSE":
                    seq = int(f[1])
                    # A nudge can update an idle player's pose without
                    # acknowledging a new movement input.
                    if seq == p["ack"]:
                        continue
                    assert p["ack"] < seq <= p["seq"]
                    p["ack"] = seq
                    p["delay"].append(time.perf_counter() - p["sent"][seq])
                elif f[0] == b"ARRIVE":
                    p["arrived"] = True
                elif f[0] not in (b"PONG",b"PRESENCE",b"REGION",b"STREAMED",b"BLOCK",b"LOAD",b"DROP"):
                    raise RuntimeError(f)


def measure(players, server, group):
    state = {s: dict(seq=group*SECONDS*60, ack=group*SECONDS*60, sent={}, delay=[], seen=set(),
                     updates=0, down=0, up=0, partial=b"", arrived=False) for s in players}
    # Place walkers explicitly for the dispersed benchmark now that arrivals share Spawn.
    for i, s in enumerate(players):
        s.sendall(b"GO Meadow\n" if group else f"TELEPORT {(i+.5)/COUNT} .5\n".encode())
    receive(players, state, time.perf_counter()+.55)
    for p in state.values():
        assert p["arrived"]
        p["down"] = p["updates"] = 0
        p["seen"].clear()
    cpu = cpu_time(server)
    start = time.perf_counter()
    for frame in range(SECONDS*60):
        receive(players, state, start + frame / 60)
        for i, s in enumerate(players):
            p = state[s]
            p["seq"] += 1
            yaw = math.remainder(i*.6283185 + .29*math.sin(frame*.04), math.tau)
            msg = f'MOVE {p["seq"]} {yaw:.16g} 1 0 0 0 -0.1267314562986234\n'
            if frame%15 == 0:
                msg += f"LOOK {yaw:.16g}\n"
            if frame%180 == 0:
                msg += "PING\n"
            data = msg.encode()
            p["sent"][p["seq"]] = time.perf_counter()
            s.sendall(data)
            p["up"] += len(data)
    receive(players, state, start+SECONDS)
    while any(p["ack"] != p["seq"] for p in state.values()):
        if time.perf_counter() > start + SECONDS + 2:
            raise RuntimeError("unacknowledged movement")
        receive(players, state, time.perf_counter()+.005)
    elapsed = time.perf_counter()-start
    cpu = cpu_time(server)-cpu
    names = set(players.values())
    for s, p in state.items():
        if group:
            assert p["seen"] == names - {players[s]}, p["seen"]
        assert players[s] not in p["seen"]
    up = sum(p["down"] for p in state.values())/elapsed
    down = sum(p["up"] for p in state.values())/elapsed
    delays = sorted(t for p in state.values() for t in p["delay"])
    print("All in Meadow" if group else "Dispersed walkers", f"{elapsed:.2f}s",
          f'{sum(p["updates"] for p in state.values())/elapsed:.1f} visitor messages/s')
    print(f"Server sends {up:.0f} B/s ({up*8/1e6:.3f} Mbps), receives {down:.0f} B/s ({down*8/1e6:.3f} Mbps)")
    print(f"CPU {cpu/elapsed*100:.2f}% of one logical core, movement ack p50/p95",
          f"{delays[len(delays)//2]*1000:.1f}/{delays[int(len(delays)*.95)]*1000:.1f} ms")


def run(source, folder):
    shutil.copytree(source, folder, ignore=shutil.ignore_patterns("data", "*.log", "__pycache__"))
    with socket.socket() as tmp:
        tmp.bind(("127.0.0.1",0))
        port = tmp.getsockname()[1]
    config = folder/"world.yaml"
    lines = config.read_text().splitlines()
    settings = {"bind": "127.0.0.1", "port": str(port), "max_players": "16", "avatars": "true",
                "allow_teleport": "true"}
    lines = [line for line in lines if line.partition(":")[0].strip() not in settings]
    config.write_text("\n".join(lines+[f"{k}: {v}" for k,v in settings.items()])+"\n")
    proc = subprocess.Popen([folder/"SkyboxServer.exe", "--headless"], cwd=folder, creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        with contextlib.ExitStack() as stack:
            players = {}
            join = []
            for i in range(COUNT):
                deadline = time.perf_counter()+10
                while True:
                    if proc.poll() is not None or time.perf_counter()>deadline:
                        raise RuntimeError("server failed to start")
                    try:
                        s = socket.create_connection(("127.0.0.1",port),timeout=4)
                        break
                    except ConnectionRefusedError:
                        time.sleep(.04)
                stack.enter_context(s)
                s.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
                players[s] = f"Walker{i:05d}".encode()
                s.sendall(b"HELLO 14 "+players[s]+b"\n")
                stream = stack.enter_context(s.makefile("rb",buffering=0))
                size=0
                while True:
                    line=stream.readline()
                    assert line
                    size+=len(line)
                    if line.startswith(b"ICON "):
                        remaining = int(line.split()[2])
                        while remaining:
                            part = stream.read(remaining)
                            assert part
                            size += len(part)
                            remaining -= len(part)
                    if line.strip()==b"READY":
                        break
                join.append(size)
                s.sendall(b"WEAR 63\n")
            print(f"{COUNT} players, mean initial transfer {sum(join)/COUNT:.0f} bytes per player")
            measure(players,proc,0)
            measure(players,proc,1)
    finally:
        proc.terminate()
        proc.wait(timeout=5)


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        run(stage,Path(tmp)/"bench-server")
