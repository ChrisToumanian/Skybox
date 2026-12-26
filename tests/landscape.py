"""Run the actual build controls, terrain brush shaders and map on a disposable LAN world."""
import shutil
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host


def run(stage):
    output = stage.parent / "landscape-probe"
    output.mkdir(exist_ok=True)
    (output / "landscape.probe").touch()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        path = Path(tmp) / "landscape"
        shutil.copytree(stage, path, ignore=shutil.ignore_patterns("worlds", "cache", "profile*", "*.log"))
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        (path / "world.yaml").write_text(
            f'world_name: "Amber Coast"\nbind: 127.0.0.1\nport: {port}\nseed: 3081991\n'
            'radius_m: 45000\nmax_players: 6\nwalk_mps: 4.4\nsprint_mps: 6.4\nocean: true\nallow_teleport: true\n'
            'day_minutes: 45\nstart_hour: 12.5\nweather: 0\n')
        (path / "admins.yaml").write_text("admins: [Mesa-7]\n")
        with host(path, port, "Observer") as (a, b):
            a.close()
            b.close()
            result = subprocess.run([path / "Skybox.exe", "--probe", str(port), output],
                                    cwd=path, timeout=135)
            report = (output / "probe.txt").read_text()
            print(report)
            if result.returncode:
                for log in (path / "engine").glob("*.log"):
                    print(log.name, log.read_text(errors="replace")[-960:])
                result.check_returncode()
            assert "PASS: terrain brushes and local weather" in report


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
