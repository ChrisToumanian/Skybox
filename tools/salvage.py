"""Bake the 27 Salvage Yard parts into an existing Skybox asset folder."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack
import salvage_plant
import salvage_roofs
import salvage_walls
import salvage_yard


def build(destination):
    names = set()
    with TemporaryDirectory(dir=destination.parent) as tmp:
        folder = Path(tmp)
        for group in (salvage_walls, salvage_roofs, salvage_plant, salvage_yard):
            for key, label, kind, model in group.pieces():
                manifest = dict(format=1, id='salvage.'+key, kind=kind, name=label,
                                color='A05535', model='model.owm', icon='icon.png')
                if key in ('crate', 'drum'):
                    manifest['grabbable'] = True
                (folder/'asset.json').write_text(json.dumps(manifest, indent=2))
                (folder/'model.owm').write_bytes(model.bake(weld=True))
                (folder/'icon.png').write_bytes(model.icon())
                filename = label.replace(' ', '-')+'.skypack'
                if filename in names:
                    raise ValueError(filename)
                pack.pack(folder, destination/filename)
                names.add(filename)
    if len(names) != 27:
        raise ValueError('Incomplete Salvage Yard set')


if __name__ == '__main__':
    build(Path(sys.argv[1]))
