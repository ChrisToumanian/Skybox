"""Measure application traffic on a deliberately paced 10 Mbit/s, 50 ms RTT link.

Uses a temporary local Skybox server and an in-memory protocol client. Timings
exclude TCP setup, disk caching, graphics, loss and congestion. The backpack
stays closed. Run with build/python/python.exe tests/regional_link.py <stage>.
"""
import asyncio
from contextlib import suppress
import hashlib
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from regions import CITY, COUNT, WORKSHOP, fixture

RATE = 10_000_000 / 8       # bytes per second from host to player
ONE_WAY = .025


async def pace(source, destination):
    # Timestamp byte ranges at the server socket. Read ahead so that adjacent
    # chunks share the same propagation delay. Only serialization is cumulative.
    queue = asyncio.Queue(maxsize=32)
    clock = asyncio.get_running_loop().time

    async def receive():
        due = 0.
        while payload := await source.read(8192):
            due = max(due, clock() + ONE_WAY) + len(payload)/RATE
            await queue.put((due, payload))
        await queue.put((due, b""))

    worker = asyncio.create_task(receive())
    try:
        while True:
            due, payload = await queue.get()
            await asyncio.sleep(max(0, due-clock()))
            if not payload:
                destination.feed_eof()
                break
            destination.feed_data(payload)
    finally:
        worker.cancel()
        with suppress(asyncio.CancelledError):
            await worker


async def measure(stream, writer):
    loop = asyncio.get_running_loop()
    catalog, cache = {}, set()

    def send(command):
        # Small requests incur propagation delay but no upload rate limit.
        loop.call_later(ONE_WAY, writer.write, (command+"\n").encode())

    async def visit(command, milestone):
        pending, objects = {}, set()
        placement = total = models = fetched = 0
        ready = streamed = None
        start = loop.time()
        send(command)
        while streamed is None or pending:
            raw = await stream.readline()
            total += len(raw)
            row = raw.decode().split()
            assert row, "disconnected during " + command
            kind = row[0]
            if kind == "WELCOME":
                assert row[1] == "13"
            elif kind == "ICON":
                size = int(row[2])
                await stream.readexactly(size)
                total += size
            elif kind == "ASSET":
                catalog[int(row[1])] = (int(row[7]), row[8])
            elif kind in ("BLOCK", "LOAD"):
                objects.add(int(row[1]))
                placement += len(raw)
                slot = int(row[12]) // 2
                if slot >= 6 and slot not in pending:
                    size, digest = catalog[slot]
                    if size and digest not in cache:
                        pending[slot] = bytearray()
                        send(f"FETCH {slot} {digest}")
                        fetched += 1
            elif kind == "CHUNK":
                slot, offset, size = map(int, row[1:4])
                assert offset == len(pending[slot]) and 0 < size <= 32768
                pending[slot].extend(await stream.readexactly(size))
                total += size
                models += size
                length, digest = catalog[slot]
                assert len(pending[slot]) <= length
                if len(pending[slot]) == length:
                    assert hashlib.sha256(pending.pop(slot)).hexdigest() == digest
                    cache.add(digest)
            elif kind == milestone:
                ready = loop.time()-start
                urgent = len(objects)
                if kind == "ARRIVE":
                    assert " ".join(row[7:]) == command[3:]
                else:
                    send("WATCHSPAWN\nWATCHTP")
            elif kind == "STREAMED":
                assert ready is not None
                streamed = loop.time()-start
            elif kind in ("ERROR", "NOTE", "BUSY", "SHUTDOWN"):
                raise AssertionError(row)
        done = loop.time()-start
        assert done >= 2*ONE_WAY + total/RATE - .005
        print(f"{command}: {milestone} {ready:.3f}s ({urgent} urgent), "
              f"STREAMED {streamed:.3f}s ({len(objects)} placements), payloads complete {done:.3f}s")
        print(f"  {placement:,} placement bytes, {models:,} model bytes ({fetched} FETCH), "
              f"{total:,} total downstream bytes")
        return objects, fetched

    city, cold = await visit("HELLO 13 Visitor", "READY")
    assert cold and 202 in city and max(city) <= CITY
    workshop, _ = await visit("TP Workshop", "ARRIVE")
    assert workshop == WORKSHOP
    await asyncio.sleep(.55)  # Server travel cooldown, outside the measured intervals.
    repeated, warm = await visit("TP Spawn", "ARRIVE")
    assert repeated == city and warm == 0


async def connect(server, port, folder):
    # The listener opens before pack scanning. A running host has already
    # scanned its models, so exclude startup time from the handshake.
    for _ in range(400):
        assert server.poll() is None, "test server failed to start"
        if any(f"is listening on 127.0.0.1:{port}" in file.read_text(errors="replace")
               for file in (folder/"engine"/"logs").glob("*.log")):
            break
        await asyncio.sleep(.05)
    else:
        raise AssertionError("test server did not listen")
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    incoming = asyncio.StreamReader()
    feeder = asyncio.create_task(pace(reader, incoming))
    try:
        print(f"{COUNT:,} objects, {RATE*8/1e6:g} Mbit/s down, {ONE_WAY*2000:g} ms RTT, loopback")
        await asyncio.wait_for(measure(incoming, writer), timeout=40)
    finally:
        feeder.cancel()
        writer.close()
        with suppress(asyncio.CancelledError):
            await feeder
        await writer.wait_closed()


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        folder = Path(tmp)/"paced test"
        fixture(stage, folder, port)
        server = subprocess.Popen([folder/"SkyboxServer.exe", "--headless"], cwd=folder,
                                  creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            asyncio.run(connect(server, port, folder))
        finally:
            server.terminate()
            server.wait(timeout=5)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
