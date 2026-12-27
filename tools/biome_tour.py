"""Build a local .places itinerary, looking for actual wildlife spawn cells.

Usage: python tools/biome_tour.py build/Release/BiomeTests.exe build/assets build/biome-tour.places
No server or save data is modified.
"""
from pathlib import Path
import json
import subprocess
import sys
import tempfile
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'server' / 'runtime'))
import objects


def route(exe, packs, out):
    species = {}
    for pack in Path(packs).glob('*.skypack'):
        with zipfile.ZipFile(pack) as z:
            if 'asset.json' not in z.namelist():
                continue
            asset = json.loads(z.read('asset.json'))
            if asset['kind'] != 'critter':
                continue
            cfg = json.loads(z.read(asset['config']))
            if cfg['model'] not in objects.fish_models:
                species[asset['id']] = (objects.critter_models.index(cfg['model']), cfg['spawnrate'])
    with tempfile.TemporaryDirectory() as tmp:
        rates = Path(tmp) / 'rates.txt'
        rates.write_text(''.join(f'{model} {rate}\n' for _, (model,rate) in sorted(species.items())))
        subprocess.run([exe, out, rates], check=True)


if __name__ == '__main__':
    route(*sys.argv[1:])
