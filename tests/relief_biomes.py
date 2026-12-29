"""Visit every habitat on a disposable loopback server with the installed packs."""
import argparse
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("package", type=Path)
    cli.add_argument("--seed", type=int, default=3081991)
    cli.add_argument("--angles", action="store_true")
    cli.add_argument("--benchmark", action="store_true")
    args = cli.parse_args()
    if not 0 <= args.seed <= 0xffffffff:
        cli.error("seed must be an unsigned 32-bit integer")
    stage = args.package.resolve()
    build = Path(__file__).resolve().parents[1] / "build"
    (build / "basin-lab").mkdir(exist_ok=True, parents=True)
    captures = Path(tempfile.mkdtemp(prefix=f"habitats-{args.seed}-", dir=build / "basin-lab"))
    print(captures, flush=True)
    (captures / "biomes.probe").touch()
    (captures / "relief.plan").touch()
    if args.angles:
        (captures / "angles.plan").touch()
    if args.benchmark:
        (captures / "benchmark.plan").touch()
    route = captures / "survey.places"
    subprocess.run([build / "Release/BiomeTests.exe", "--relief", str(args.seed), route], check=True)
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        for file in ("Skybox.exe", "SkyboxServer.exe"):
            shutil.copy2(stage / file, root)
        for folder in ("engine", "assets"):
            shutil.copytree(stage / folder, root / folder)
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        data = root / "worlds/Survey/data"
        data.mkdir(parents=True)
        shutil.copyfile(route, data / f"{args.seed}-45000-relief2.places")
        (root / "admins.yaml").write_text("admins: [Scout, Mesa-7]\n")
        (root / "world.yaml").write_text(
            f"world_name: Survey\nseed: {args.seed}\nradius_m: 45000\nport: {port}\n"
            "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
            "ocean: true\nclimate: true\nbasin: true\nallow_teleport: true\n")
        with host(root, port, greeting="WELCOME_RELIEF2"):
            result = subprocess.run([root / "Skybox.exe", "--probe", str(port), captures],
                                    cwd=root, timeout=480)
            log = captures / "probe.txt"
            if log.exists():
                print(log.read_text())
            result.check_returncode()
            assert "PASS: all relief habitats" in log.read_text()
            for line in route.read_text().splitlines():
                if line.startswith('T "'):
                    name = line.split('"')[1]
                    for suffix in (("", "-1", "-2", "-3") if args.angles else ("",)):
                        assert (captures / f"{name}{suffix}.png").stat().st_size > 1024


if __name__ == "__main__":
    main()
