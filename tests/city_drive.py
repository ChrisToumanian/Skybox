"""Live graphics round trip on a scratch copy of the Manhattan preview."""
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time

def run(stage, sample):
    out = stage.parent / "drive-probe"
    out.mkdir(exist_ok=True)
    (out / "drive.probe").touch()
    with tempfile.TemporaryDirectory(dir=stage.parent) as temp:
        path = Path(temp) / "test"
        shutil.copytree(stage, path, ignore=shutil.ignore_patterns("worlds", "*.log", "__pycache__"))
        shutil.copytree(sample / "data", path / "worlds" / "Manhattan" / "data")
        shutil.copytree(sample / "assets", path / "assets", dirs_exist_ok=True)
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        config = path / "world.yaml"
        settings = dict(world_name="Manhattan",bind="127.0.0.1",port=port,allow_teleport="true",
                        day_minutes=0,weather=1,start_hour=(sample / "lagoon.hour").read_text())
        lines = [r for r in config.read_text().splitlines() if r.partition(":")[0] not in settings]
        config.write_text("\n".join(lines+[f"{k}: {v}" for k,v in settings.items()])+"\n")
        process = subprocess.Popen([path/"SkyboxServer.exe", "--headless"], cwd=path,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            for i in range(100):
                try:
                    with socket.create_connection(("127.0.0.1",port),.2):
                        break
                except OSError:
                    time.sleep(.05)
            result = subprocess.run([path/"Skybox.exe", "--probe", str(port), out],
                                    cwd=path, timeout=155)
            print((out / "probe.txt").read_text())
            if result.returncode:
                for log in (path/"engine").glob("*.log"):
                    print(log.name, log.read_text(errors="replace")[-960:])
                result.check_returncode()
            log = (out/"probe.txt").read_text()
            assert "return to lookout" in log and "independent coast and walk on sand" in log
        finally:
            process.terminate()
            process.wait(timeout=8)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
