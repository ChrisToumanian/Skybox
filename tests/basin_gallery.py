"""Capture a real seeded lookout or the fixed offline composition for comparison."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("package", type=Path)
    cli.add_argument("--seed", type=int, default=3081991)
    study = cli.add_mutually_exclusive_group()
    study.add_argument("--reference", action="store_true")
    study.add_argument("--weather", action="store_true",
                       help="compare clear skies with a storm, a ridge shower and automatic weather")
    cli.add_argument("--benchmark", action="store_true")
    args = cli.parse_args()
    if not 0 <= args.seed <= 0xffffffff:
        cli.error("seed must be an unsigned 32-bit integer")
    package = args.package.resolve()
    lab = Path(__file__).resolve().parents[1] / "build/basin-lab"
    lab.mkdir(exist_ok=True, parents=True)
    label = "study" if args.reference else "weather" if args.weather else "seed"
    folder = Path(tempfile.mkdtemp(dir=lab, prefix=f"{label}-{args.seed}-"))
    if args.reference:
        (folder / "reference.plan").touch()
    if args.benchmark:
        (folder / "benchmark.plan").touch()
    # East offset, depth, lift in metres, yaw and pitch in radians,
    # local time in decimal hours, optical magnification.
    shots = (
        "0 0 0 0 .052 6.49 5.6",
        "0 0 0 0 .052 6.70 5.6",
        "0 344 0 0 .077 6.55 3.1",
        "0 0 0 -.047 .092 6.49 12.2",
        "0 0 0 0 .052 17.55 5.6",
    )
    if args.weather:
        # Same camera, light and simulation time within each pair. Forecast
        # columns are background, seconds, local event, east and depth in m.
        wide = "0 0 0 .19 .16 16.2 1"
        tele = "0 0 0 0 .081 16.75 4.2"
        shots = (wide, wide, tele, tele, "0 0 0 0 .087 16.95 3.8")
        forecast = ("1 50 0 0 0", "1 50 3 -1240 1680",
                    "1 45 0 0 0", "1 45 2 220 1880", "0 792 0 0 0")
        (folder / "weather.plan").write_text("\n".join(forecast) + "\n")
    (folder / "basin.plan").write_text(str(args.seed) + "\n" + "\n".join(shots) + "\n")
    subprocess.run([package / "Skybox.exe", "--gallery", folder], cwd=package, check=True)
    for i in range(1, len(shots) + 1):
        image = folder / f"basin-{i}.png"
        if image.stat().st_size < 1024:
            raise RuntimeError(f"Empty terrain capture {image}")
    print(folder)
    if args.benchmark:
        print((folder / "frames.tsv").read_text())


if __name__ == "__main__":
    main()
