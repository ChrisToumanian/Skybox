"""Trusted server-side bridge. The network never supplies filenames or Python."""
import pathlib
import objects
import re
import tempfile
import json
import time
from types import SimpleNamespace
import xml.etree.ElementTree as ET

root = pathlib.Path(__file__).resolve().parent.parent


def settings(path, schema, defaults=None, content=None):
    """Strict flat YAML subset for the numeric, boolean and IPv4 settings."""
    values = {}
    if content is None:
        content = path.read_text(encoding="utf-8-sig")
    for number, line in enumerate(content.splitlines(), 1):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        key, sep, value = line.partition(":")
        key, value = key.strip(), value.strip()
        if not sep or key in values or key not in schema:
            raise ValueError(f"{path}:{number}: duplicate or unknown key {key!r}")
        if len(value) >= 2 and value[0] in "'\"" and value[0] == value[-1]:
            value = value[1:-1]
        kind, minimum, maximum = schema[key]
        if kind is bool:
            value = {"true": True, "false": False}[value.lower()]
        elif key == "world_name":
            if not re.fullmatch(r"[A-Za-z0-9 _-]{0,32}", value):
                raise ValueError("Invalid world name")
        elif kind is str:
            if not re.fullmatch(r"[0-9.]{7,15}", value):
                raise ValueError(f"{path}: expected an IPv4 address")
        else:
            value = kind(value)
            if not minimum <= value <= maximum:
                raise ValueError(f"{path}: {key} must be in [{minimum}, {maximum}]")
        values[key] = value
    values = {**(defaults or {}), **values}
    missing = schema.keys() - values.keys()
    if missing:
        raise ValueError(f"{path}: missing {sorted(missing)}")
    return values


def admins():
    """Read a single YAML string list. Empty or malformed files grant no access."""
    path = root.parent / "admins.yaml"
    try:
        if not path.exists():
            path.write_text("admins: []\n", encoding="utf-8")
        rows = [line.split("#", 1)[0].strip() for line in path.read_text(encoding="utf-8-sig").splitlines()]
        lines = [row for row in rows if row]
        if not lines or not lines[0].startswith("admins:"):
            return ""
        value = lines[0][7:].strip()
        if value:
            if len(lines) != 1 or not value.startswith("[") or not value.endswith("]"):
                return ""
            names = [name.strip() for name in value[1:-1].split(",") if name.strip()]
        else:
            if any(not row.startswith("- ") for row in lines[1:]):
                return ""
            names = [row[2:].strip() for row in lines[1:]]
        result = []
        for name in names:
            if len(name) >= 2 and name[0] in "'\"" and name[-1] == name[0]:
                name = name[1:-1]
            if not re.fullmatch(r"[A-Za-z0-9_-]{1,16}", name):
                return ""
            result.append(name)
        return " ".join(result)
    except (OSError, UnicodeError):
        return ""


def world(name_only=False):
    schema = dict(seed=(int, 0, 4294967295), radius_m=(int, 4000, 500000),
                  port=(int, 1, 65535), bind=(str, 0, 0), max_players=(int, 1, 64),
                  walk_mps=(float, .5, 12), sprint_mps=(float, 1, 20))
    schema.update(world_name=(str,0,0), ocean=(bool,0,1), day_minutes=(float,0,1440), start_hour=(float,0,24),
                  weather=(int,0,5), avatars=(bool,0,1),
                  allow_flight=(bool,0,1), allow_teleport=(bool,0,1))
    config = settings(root.parent / "world.yaml", schema,
                      dict(world_name="", ocean=False, day_minutes=45, start_hour=6.75, weather=0, avatars=True,
                           allow_flight=False, allow_teleport=False))
    if name_only:
        return config["world_name"]
    del schema["world_name"]
    if config["walk_mps"] > config["sprint_mps"]:
        raise ValueError("sprint_mps must be at least walk_mps")
    return " ".join(str(int(config[key]) if isinstance(config[key], bool) else config[key]) for key in schema)


def permissions():
    try:
        return " ".join(world().split()[-2:])
    except (OSError, ValueError, KeyError):
        return "0 0"


def save_seed(previous, seed, old_name, name):
    """Persist a name and seed together, retaining comments and unrelated options."""
    path = root.parent / "world.yaml"
    temporary = None
    try:
        raw = path.read_bytes()
        text = raw.decode("utf-8-sig")
        pattern = re.compile(r"""(?m)^([ \t]*seed[ \t]*:[ \t]*["']?)(\d+)(["']?[ \t]*(?:#[^\r\n]*)?\r?)$""")
        matches = list(pattern.finditer(text))
        if len(matches) != 1 or int(matches[0][2]) != previous:
            return "changed"
        updated = pattern.sub(lambda match: match[1] + str(seed) + match[3], text)
        if name != old_name:
            if world(True) != old_name:
                return "changed"
            option = re.compile(r"(?m)^([ \t]*world_name[ \t]*:)[^#\r\n]*((?:#[^\r\n]*)?\r?)$")
            line = 'world_name: "' + name + '"'
            if option.search(updated):
                updated = option.sub(lambda m: line + (" " if "#" in m[2] else "") + m[2], updated)
            else:
                updated = line + ("\r\n" if "\r\n" in text else "\n") + updated
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as file:
            temporary = pathlib.Path(file.name)
            file.write(updated.encode("utf-8-sig" if raw.startswith(b"\xef\xbb\xbf") else "utf-8"))
        if path.read_bytes() != raw:
            return "changed"
        worlds = root.parent / "worlds"
        rename = old_name and name != old_name
        if rename:
            if (worlds / name).exists():
                return "in use"
            (worlds / old_name).rename(worlds / name)
        try:
            temporary.replace(path)
        except OSError:
            if rename:
                (worlds / name).rename(worlds / old_name)
            raise
        return "ok"
    except (OSError, UnicodeError) as exc:
        objects.messages.append(f"Could not save world seed: {exc}")
        return "failed"
    finally:
        if temporary and temporary.exists():
            temporary.unlink(missing_ok=True)


def blocks_pack(m, take):
    objects.check(m["id"] == "skybox.blocks", "unknown block set")
    switch = (bool, 0, 1)
    config = settings("blocks.yaml", dict(
        enabled=switch, size_m=(float, .25, 4), reach_m=(float, 2, 12),
        max_blocks=(int, 1, 16384), allow_remove=switch, allow_finish=switch,
        cooldown_ms=(int, 0, 60000), tile_red=(int,0,255),
        tile_green=(int,0,255), tile_blue=(int,0,255), starter_pier=switch), dict(starter_pier=False,tile_red=255,tile_green=255,tile_blue=255),
        take(m["config"], 8192, ".yaml").decode("utf-8-sig"))
    xml = ET.fromstring(take(m["ui"], 4096, ".xml"))
    if xml.tag != "tool" or xml.get("icon") != "cube":
        raise ValueError("Expected a cube tool")
    labels = {node.attrib["input"]: node.attrib["label"] for node in xml.findall("action")}
    strings = [xml.attrib["name"], labels["left"], labels["right"], labels["use"]]
    if any(not re.fullmatch(r"[A-Za-z0-9 -]{1,24}", item) for item in strings):
        raise ValueError("UI labels must be 1 to 24 plain characters")
    cells = json.loads(take(m["starter"], 16384, ".json"))
    objects.check(isinstance(cells, list) and len(cells) <= 256, "invalid pier layout")
    for cell in cells:
        objects.check(len(cell) == 4 and all(type(x) is int for x in cell)
                      and abs(cell[0]) <= 32 and abs(cell[1]) <= 16 and abs(cell[2]) <= 32
                      and 0 <= cell[3] < 12, "invalid pier cell")
    starter = ""
    if config["starter_pier"] and config["size_m"] == 1 and len(cells) <= config["max_blocks"]:
        starter = "\n".join(" ".join(map(str, row)) for row in cells)
    if not config["allow_remove"]:
        strings[2] = "-"
    if not config["allow_finish"]:
        strings[3] = "-"
    return SimpleNamespace(key=m["id"], config=config,
        tool=f'1 {config["size_m"]} {config["reach_m"]} ' + "|".join(strings),
        palette=" ".join(str(config["tile_" + k]) for k in ("red", "green", "blue")),
        starter=starter, model=normalize_obj(take(m["model"], 262144, ".obj")),
        rules=objects.behavior(take(m["script"], 4096, ".py")))


def normalize_obj(data):
    """Normalize a small, local Y-up OBJ to one building cell. No external references."""
    import math
    vertices, triangles = [], []
    for line in data.decode("utf-8-sig").splitlines():
        parts = line.split("#",1)[0].split()
        if not parts:
            continue
        if parts[0] == "v":
            v = tuple(float(t) for t in parts[1:4])
            if len(v)!=3 or not all(math.isfinite(t) and abs(t)<1e7 for t in v):
                raise ValueError("Invalid vertex")
            vertices.append(v)
        if parts[0] == "f":
            face = [int(t.split("/")[0]) for t in parts[1:]]
            if len(face)<3 or not all(0<idx<=len(vertices) for idx in face):
                raise ValueError("Only positive OBJ face indices are supported")
            for j in range(2,len(face)):
                triangles.append((face[0]-1,face[j-1]-1,face[j]-1))
    if not 0<len(triangles)<=1024:
        raise ValueError("Expected 1 to 1024 triangles")
    lo = list(map(min,zip(*vertices)))
    hi = list(map(max,zip(*vertices)))
    size = max(h-l for h,l in zip(hi,lo))
    if size<1e-8:
        raise ValueError("Degenerate mesh")
    def unit(v):
        return ((v[0]-(lo[0]+hi[0])/2)/size,(v[1]-lo[1])/size-.5,(v[2]-(lo[2]+hi[2])/2)/size)
    return "\n".join(" ".join(f"{x:.7g}" for i in tri for x in unit(vertices[i])) for tri in triangles)


last_use = {}


def action(player, key, count, target, valid, x, y, z, material, underwater, glow=-1):
    event = dict(player=player, input=("left", "right", "use", "move")[key],
                 count=count, target=target, can_place=bool(valid), position=(x, y, z),
                 material=material, glow=glow, underwater=bool(underwater))
    requested = ("place", "remove", "finish", "move")[key]
    if (key == 0 and not valid) or (key != 0 and not target):
        return "deny"
    pack = objects.blocks
    # Independent building materials use the same world limits when Blocks is installed.
    obj = objects.active.get(material)
    if material < 6 or (pack and obj and (obj.kind in objects.surfaces.values() or 14 <= obj.kind <= 17 or obj.kind == 19)):
        if not pack:
            return "deny"
        config = pack.config
        now = time.monotonic()
        if now - last_use.get(player, float("-inf")) < config["cooldown_ms"] / 1000:
            return "deny"
        if key == 0 and count >= config["max_blocks"]:
            return "deny"
        if key in (1, 3) and not config["allow_remove"]:
            return "deny"
        if key == 2 and not config["allow_finish"]:
            return "deny"
        last_use[player] = now
    return requested if objects.allows(event, requested) else "deny"
