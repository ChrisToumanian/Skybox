"""Merge a gallery export into a fresh copy of the checked-in Manhattan study.

To retain edits to an existing tour, run this module separately with the four
data directories OLD_BASE PLAYER_SNAPSHOT NEW_BASE NEW_OUTPUT. The first three
are read only. NEW_OUTPUT must not already exist.
"""
from collections import defaultdict, deque
import json
import math
import os
from pathlib import Path
import shutil
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from pack import objects


WORLD = "3081991-45000-continents"
NAMES = {"cabin": "Chalet", "desert": "Desert Lookout", "villa": "Villa"}
CITY_COUNT = 1992


def catalogue(base, out, stage):
    """Allocate new IDs exactly as the server would, in an isolated scratch world."""
    original = json.loads((base/"asset-ids.json").read_text())
    cwd = Path.cwd()
    with tempfile.TemporaryDirectory(dir=out) as scratch:
        try:
            os.chdir(scratch)
            Path("data").mkdir()
            shutil.copyfile(base/"asset-ids.json", "data/asset-ids.json")
            shutil.copytree(stage/"assets", "assets")
            objects.base = Path(scratch)
            objects.scan()
            if not objects.blocks or len(objects.active) != len(objects.slots):
                raise ValueError("Incomplete tour assets: " + objects.drain())
            for key, (slot, kind, _) in original.items():
                if key in ("venice.portal", "desert.gate") and kind == 19:
                    kind = 25
                if objects.slots[key][:2] != [slot, kind]:
                    raise ValueError(f"Manhattan registry changed for {key}")
            return objects.slots, {item.key: item for item in objects.active.values()}
        finally:
            os.chdir(cwd)


def merge(base, out, registry, keys):
    # Keep the original serialized coordinates and both trailers as text.
    # ID reassignment is confined to the newly appended local gallery rows.
    lines = (base/(WORLD+".owb")).read_text().splitlines()
    magic, count, next_id = lines[0].split()
    count, next_id = int(count), int(next_id)
    if magic != "OWB1" or count != CITY_COUNT or len(lines) != count+3:
        raise ValueError(f"Expected the {CITY_COUNT}-object Manhattan example")
    rows = lines[1:count+1]
    colors, stretches = lines[count+1].split(), lines[count+2].split()
    if colors[0] != "COLORS" or stretches[0] != "STRETCH" or (
            len(colors) != count+1 or len(stretches) != 3*count+1):
        raise ValueError("Incomplete Manhattan material trailers")
    places = (base/(WORLD+".places")).read_text().splitlines()
    garage = next(line.split()[2:] for line in places if line.startswith("L Garage "))
    stops, cleared = {"Manhattan": garage}, set()
    last_count = count
    for line in (out/"tour.parts").read_text().splitlines():
        tag, *data = line.split()
        if tag == "B" and len(data) == 16:
            slot, variant = divmod(int(data[11]), 2)
            if slot >= 6:
                slot = registry[keys[slot]][0]
            data[11] = str(2*slot+variant)
            data[0] = str(next_id)
            next_id += 1
            if not all(math.isfinite(float(v)) for v in data) or not (
                    0 <= int(data[12]) < 15 and .25 <= float(data[10]) <= 4 and
                    all(.05 <= float(v) <= 256 for v in data[13:])):
                raise ValueError(f"Invalid tour object {line}")
            rows.append(" ".join(data[:12]))
            colors.append(data[12])
            stretches.extend(data[13:])
        elif tag == "T" and len(data) == 7:
            name = NAMES[data[0]]
            if name in stops or len(rows) == last_count:
                raise ValueError(f"Missing or duplicate placement group: {name}")
            stops[name] = data[1:]
            print(f"{name}: {len(rows)-last_count} editable objects")
            last_count = len(rows)
        elif tag == "C" and len(data) == 1 and 0 < int(data[0]) < 2**64:
            cleared.add(int(data[0]))
        else:
            raise ValueError(f"Invalid scene export: {line}")
    if len(stops) != 4 or last_count != len(rows) or len(cleared) > 65536 or len(rows) > 16384:
        raise ValueError("Incomplete or oversized tour export")
    positions = {}
    for name, coords in stops.items():
        foot, east = list(map(float, coords[:3])), list(map(float, coords[3:]))
        if not (abs(math.hypot(*foot)-45000) < 500 and abs(math.hypot(*east)-1) < .001 and
                abs(sum(a*b for a,b in zip(foot,east))) < 45):
            raise ValueError(f"Invalid tour pose: {name}")
        if any(math.dist(foot, loc["foot"]) < 3000 for loc in positions.values()):
            raise ValueError(f"Tour stops too close together: {name}")
        positions[name] = {"foot": foot, "east": east}
        places.append(f'T "{name}" ' + " ".join(coords))

    result = out/"data"
    result.mkdir(exist_ok=True)
    save = [f"OWB1 {len(rows)} {next_id}", *rows, " ".join(colors), " ".join(stretches)]
    if cleared:
        save += [f"CLEARED {len(cleared)}", *map(str, sorted(cleared))]
    (result/(WORLD+".owb")).write_text("\n".join(save)+"\n")
    (result/(WORLD+".places")).write_text("\n".join(places)+"\n")
    (result/"asset-ids.json").write_text(json.dumps(registry, sort_keys=True))
    (out/"positions.json").write_text(json.dumps(positions, indent=2)+"\n")
    print(f"{result}: {len(rows)} objects, {len(cleared)} cleared plants, {len(registry)} registered assets")


def generate(root, out, stage, groups, scenes):
    base = root/"examples"/"manhattan"/"data"
    registry, installed = catalogue(base, out, stage)
    entries = {}
    for theme, (_, module) in groups.items():
        for key, name, _, _ in module.pieces():
            asset_id = theme+"."+key
            if asset_id not in installed or installed[asset_id].name != name:
                raise ValueError(f"Missing or stale starter pack: {asset_id}")
            entries[asset_id] = (24+len(entries), installed[asset_id])
    keys = scenes(out, stage, entries, False, tour=True)
    merge(base, out, registry, keys)


def _tour_rows(folder, registry):
    """Read one tour, remapping materials by asset name into the new registry."""
    local = json.loads((folder/"asset-ids.json").read_text())
    slots = {v[0]: k for k, v in local.items()}
    lines = (folder/(WORLD+".owb")).read_text().splitlines()
    magic, total, next_id = lines[0].split()
    total, next_id = int(total), int(next_id)
    if magic != "OWB1" or not 0 <= total <= 16384 or not 0 < next_id <= 2**32-1:
        raise ValueError(f"Unexpected tour header in {folder}")
    colors = lines[total+1].split()
    scales = lines[total+2].split()
    if colors[0] != "COLORS" or scales[0] != "STRETCH" or (
            len(colors) != total+1 or len(scales) != 3*total+1):
        raise ValueError(f"Invalid tour trailers in {folder}")
    rows = {}
    for i, line in enumerate(lines[1:total+1]):
        ident, *row = line.split()
        ident = int(ident)
        if len(row) != 11 or not 0 < ident < next_id or ident in rows:
            raise ValueError(f"Invalid tour row in {folder}")
        slot, variant = divmod(int(row[-1]), 2)
        if slot >= 6:
            key = slots[slot]
            if key not in registry:
                raise ValueError(f"Updated stage is missing {key} used by {folder}")
            row[-1] = str(2*registry[key][0]+variant)
        rows[ident] = (*row, colors[i+1], *scales[3*i+1:3*i+4])
    cleared = set()
    if len(lines) > total+3:
        tag, count = lines[total+3].split()
        cleared = set(map(int, lines[total+4:]))
        if tag != "CLEARED" or len(cleared) != int(count):
            raise ValueError(f"Invalid cleared plant trailer in {folder}")
    return rows, next_id, cleared


def replay_edits(pristine, snapshot, updated, output):
    """Combine independent authored changes and player edits without renumbering the latter."""
    registry = json.loads((updated/"asset-ids.json").read_text())
    old, _, old_plants = _tour_rows(pristine, registry)
    played, next_id, removed = _tour_rows(snapshot, registry)
    fresh, _, cleared = _tour_rows(updated, registry)
    cleared |= removed - old_plants
    def signature(row):
        return tuple(round(float(x), 8) for x in row)

    # The example city keeps its IDs across revisions, even when a building
    # turns to face a different street. Match those by ID so a player edit
    # or deletion cannot leave a second copy of the same building behind.
    city = range(1, CITY_COUNT+1)
    if any(i not in old or i not in fresh or int(old[i][10])//2 != int(fresh[i][10])//2
           for i in city):
        raise ValueError("Manhattan object IDs changed between tour baselines")
    rows = {i: fresh[i] for i in city if i in played}

    # Gallery IDs are assigned in build order. Inserting a window changes all
    # following IDs, so match baseline pieces by shape and transform instead.
    matches = defaultdict(deque)
    for obj, row in old.items():
        if obj not in city:
            matches[signature(row)].append(obj)
    edits = {i: row for i, row in played.items()
             if i not in old or signature(old[i]) != signature(row)}
    for i, row in edits.items():
        if i in city and signature(row[:10]+row[12:]) == signature(old[i][:10]+old[i][12:]):
            # A repaint or a door toggle should inherit the revised footprint.
            edits[i] = fresh[i][:10] + row[10:12] + fresh[i][12:]
    for i, row in fresh.items():
        if i in city:
            continue
        candidates = matches.get(signature(row))
        if candidates:
            ident = candidates.popleft()
            if ident not in played:
                continue  # Deleted by a player.
        else:
            ident = next_id
            next_id += 1
        rows[ident] = row
    rows.update(edits)
    if len(rows) > 16384 or next_id >= 2**32 or len(cleared) > 65536:
        raise ValueError("Merged tour exceeds the server's limits")
    ordered = sorted(rows.items())
    save = [f"OWB1 {len(rows)} {next_id}"]
    save.extend(" ".join([str(i), *row[:11]]) for i, row in ordered)
    save.append("COLORS " + " ".join(row[11] for _, row in ordered))
    save.append("STRETCH " + " ".join(v for _, row in ordered for v in row[12:]))
    if cleared:
        save += [f"CLEARED {len(cleared)}", *map(str, sorted(cleared))]
    output.mkdir(parents=True, exist_ok=False)
    (output/(WORLD+".owb")).write_text("\n".join(save)+"\n")
    shutil.copyfile(updated/"asset-ids.json", output/"asset-ids.json")
    shutil.copyfile(snapshot/(WORLD+".places"), output/(WORLD+".places"))
    if _tour_rows(output, registry) != (rows, next_id, cleared):
        raise ValueError("Merged tour failed read-back")
    added = len(played.keys()-old.keys())
    print(f"{output}: {len(rows)} objects, {added} player additions, {len(edits)-added} edits, "
          f"{len(old.keys()-played.keys())} removals")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("pristine", "snapshot", "updated", "output"):
        parser.add_argument(name, type=Path)
    replay_edits(**vars(parser.parse_args()))
