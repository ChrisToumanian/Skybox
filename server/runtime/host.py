"""Trusted server-side bridge. The network never supplies filenames or Python."""
import pathlib
import objects
import re
import tempfile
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


_player_name = re.compile(r"[A-Za-z0-9_-]{1,16}")


def _admin_list(lines):
    """Parse the single list, retaining line numbers and quoting for edits."""
    rows = [(i, row) for i, line in enumerate(lines) if (row := line.partition("#")[0].strip())]
    if not rows:
        return False, None, "", []
    header, key = rows[0]
    policy, sep, value = key.partition(":")
    if not sep or policy not in ("admins", "non_admins"):
        raise ValueError("Expected admins: or non_admins:")
    inline = value.strip()
    if inline:
        if len(rows) != 1 or not inline.startswith("[") or not inline.endswith("]"):
            raise ValueError("Expected a single list")
        items = [item.strip() for item in inline[1:-1].split(",")]
        if not items[-1]:  # Empty list or trailing comma.
            items.pop()
        tokens = [(header, item) for item in items]
    else:
        if any(not row.startswith("- ") for _, row in rows[1:]):
            raise ValueError("Expected list items")
        tokens = [(i, row[2:].strip()) for i, row in rows[1:]]
    entries = []
    for i, token in tokens:
        name = token[1:-1] if len(token) >= 2 and token[0] in "'\"" and token[-1] == token[0] else token
        if not _player_name.fullmatch(name):
            raise ValueError("Invalid admin name")
        entries.append((i, token, name))
    return policy == "non_admins", header, inline, entries


def admins():
    """Prefix exceptions with '*' for the server. Invalid files deny access."""
    path = root.parent / "admins.yaml"
    try:
        if not path.exists():
            with path.open("x", encoding="utf-8") as file:
                file.write("non_admins: []\n")
        default, _, _, entries = _admin_list(path.read_text(encoding="utf-8-sig").splitlines())
        names = [name for _, _, name in entries]
        if default:
            names.insert(0, "*")
        return " ".join(names)
    except (OSError, ValueError):
        return ""


def _edit_admins(text, username, grant):
    lines = text.splitlines(keepends=True)
    default, header, inline, entries = _admin_list(lines)
    # Legacy lists grant exact usernames. Exceptions ignore capitalization
    # just like the server's duplicate-name check at login.
    def matches(name):
        return name.lower() == username.lower() if default else name == username

    include = not grant if default else grant
    if include == any(matches(name) for _, _, name in entries):
        return text
    newline = "\r\n" if "\r\n" in text else "\n"
    if header is None:
        if text and not text.endswith(("\r", "\n")):
            text += newline
        return text + f'admins: ["{username}"]' + newline
    if inline:
        items = [token for _, token, name in entries if not matches(name)]
        if include:
            items.append(f'"{username}"')
        lines[header] = lines[header].replace(inline, "[" + ", ".join(items) + "]", 1)
    elif include:
        last = entries[-1][0] if entries else header
        indent = lines[last][:len(lines[last]) - len(lines[last].lstrip())]
        if not entries:
            indent += "  "
        if not lines[last].endswith(("\r", "\n")):
            lines[last] += newline
        lines.insert(last + 1, f'{indent}- "{username}"' + newline)
    else:
        for i, _, name in entries:
            if matches(name):
                # Retain a trailing comment as its own line.
                lines[i] = re.sub(r"^([ \t]*)-[^#]*", r"\1", lines[i]) if "#" in lines[i] else ""
        if all(matches(name) for _, _, name in entries):
            key = "non_admins:" if default else "admins:"
            lines[header] = lines[header].replace(key, key + " []", 1)
    return "".join(lines)


def _replace_config(path, raw, updated):
    """Publish a complete file only if the snapshot we edited is still current."""
    if updated == raw:
        return "ok" if path.read_bytes() == raw else "changed"
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as file:
            temporary = pathlib.Path(file.name)
            file.write(updated)
        if path.read_bytes() != raw:
            return "changed"
        temporary.replace(path)
        return "ok"
    finally:
        if temporary:
            temporary.unlink(missing_ok=True)


def update_admin(username, grant):
    """Replace the list atomically, leaving malformed or externally edited files alone."""
    if not _player_name.fullmatch(username):
        return "failed"
    path = root.parent / "admins.yaml"
    try:
        raw = path.read_bytes()
        encoding = "utf-8-sig" if raw.startswith(b"\xef\xbb\xbf") else "utf-8"
        updated = _edit_admins(raw.decode(encoding), username, grant)
        return _replace_config(path, raw, updated.encode(encoding))
    except (OSError, ValueError) as exc:
        objects.messages.append(f"Could not update admins.yaml: {exc}")
        return "failed"


def world(name_only=False, permissions_only=False, *, content=None):
    schema = dict(seed=(int, 0, 4294967295), radius_m=(int, 500, 6378137),
                  port=(int, 1, 65535), bind=(str, 0, 0), max_players=(int, 1, 64),
                  walk_mps=(float, .5, 12), sprint_mps=(float, 1, 20))
    schema.update(world_name=(str,0,0), ocean=(bool,0,1), day_minutes=(float,0,1440), start_hour=(float,0,24),
                  weather=(int,0,5), avatars=(bool,0,1),
                  allow_flight=(bool,0,1), allow_teleport=(bool,0,1), climate=(bool,0,1), basin=(bool,0,1),
                  weathered=(bool,0,1), all_biomes=(bool,0,1))
    config = settings(root.parent / "world.yaml", schema,
                      dict(world_name="", bind="0.0.0.0", ocean=False, day_minutes=45, start_hour=6.75, weather=0, avatars=True,
                           allow_flight=False, allow_teleport=True, climate=False, basin=False, weathered=False, all_biomes=True), content)
    if config["walk_mps"] > config["sprint_mps"]:
        raise ValueError("sprint_mps must be at least walk_mps")
    if name_only:
        return config["world_name"]
    if permissions_only:
        return f"{int(config['allow_flight'])} {int(config['allow_teleport'])}"
    del schema["world_name"]
    return " ".join(str(int(config[key]) if isinstance(config[key], bool) else config[key]) for key in schema)


def permissions():
    try:
        return world(permissions_only=True)
    except (OSError, ValueError, KeyError):
        return "0 0"


def set_teleport(enabled):
    """Persist guest travel permission while retaining comments, quotes and line endings."""
    if not isinstance(enabled, bool):
        return "failed"
    path = root.parent / "world.yaml"
    try:
        raw = path.read_bytes()
        encoding = "utf-8-sig" if raw.startswith(b"\xef\xbb\xbf") else "utf-8"
        text = raw.decode(encoding)
        world(content=text)  # Validate the same snapshot that will be edited.
        value = "true" if enabled else "false"
        lines = text.splitlines(keepends=True)
        for i, line in enumerate(lines):
            key, sep, field = line.partition("#")[0].partition(":")
            if sep and key.strip() == "allow_teleport":
                token = field.strip().strip("'\"")
                if token.lower() != value:
                    lines[i] = line.replace(token, value, 1)
                break
        else:
            newline = "\r\n" if "\r\n" in text else "\n"
            if not text.endswith(("\r", "\n")):
                lines.append(newline)
            lines.append(f"allow_teleport: {value}{newline}")
        return _replace_config(path, raw, "".join(lines).encode(encoding))
    except (OSError, ValueError, KeyError) as exc:
        objects.messages.append(f"Could not update world.yaml: {exc}")
        return "failed"


def save_seed(previous, seed, old_name, name, previous_radius=None, radius=None, previous_all=None, all_biomes=None):
    """Persist a name, seed and radius together, retaining comments and unrelated options."""
    path = root.parent / "world.yaml"
    temporary = None
    try:
        raw = path.read_bytes()
        text = raw.decode("utf-8-sig")
        numeric_option = r"""(?m)^([ \t]*{}[ \t]*:[ \t]*["']?)(\d+)(["']?[ \t]*(?:#[^\r\n]*)?\r?)$"""
        pattern = re.compile(numeric_option.format('seed'))
        matches = list(pattern.finditer(text))
        if len(matches) != 1 or int(matches[0][2]) != previous:
            return "changed"
        updated = pattern.sub(lambda match: match[1] + str(seed) + match[3], text)
        if previous_radius is not None:
            pattern = re.compile(numeric_option.format('radius_m'))
            matches = list(pattern.finditer(text))
            if len(matches) != 1 or int(matches[0][2]) != previous_radius:
                return "changed"
            if radius != previous_radius:
                updated = pattern.sub(lambda m: m[1] + str(radius) + m[3], updated)
        if previous_all is not None:
            if int(world(content=text).split()[-1]) != previous_all:
                return "changed"
            if previous_all != all_biomes:
                option = re.compile(r"(?m)^([ \t]*all_biomes[ \t]*:)[^#\r\n]*((?:#[^\r\n]*)?\r?)$")
                line = "all_biomes: " + ("true" if all_biomes else "false")
                if option.search(updated):
                    updated = option.sub(lambda m: line + (" " if "#" in m[2] else "") + m[2], updated)
                else:
                    updated = line + ("\r\n" if "\r\n" in text else "\n") + updated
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
    content = take(m["config"], 8192, ".yaml").decode("utf-8-sig")
    # Older Blocks packs still supply the retired key. Keep their building
    # tools usable without reading or placing any bundled structures.
    if "starter" in m:
        content = re.sub(r"(?m)^[ \t]*starter_pier[ \t]*:.*$", "", content)
    config = settings("blocks.yaml", dict(
        enabled=switch, size_m=(float, .25, 4), reach_m=(float, 2, 12),
        max_blocks=(int, 1, 16384), allow_remove=switch, allow_finish=switch,
        cooldown_ms=(int, 0, 60000), tile_red=(int,0,255),
        tile_green=(int,0,255), tile_blue=(int,0,255)),
        dict(tile_red=255, tile_green=255, tile_blue=255), content)
    xml = ET.fromstring(take(m["ui"], 4096, ".xml"))
    if xml.tag != "tool" or xml.get("icon") != "cube":
        raise ValueError("Expected a cube tool")
    labels = {node.attrib["input"]: node.attrib["label"] for node in xml.findall("action")}
    strings = [xml.attrib["name"], labels["left"], labels["right"], labels["use"]]
    if any(not re.fullmatch(r"[A-Za-z0-9 -]{1,24}", item) for item in strings):
        raise ValueError("UI labels must be 1 to 24 plain characters")
    if not config["allow_remove"]:
        strings[2] = "-"
    if not config["allow_finish"]:
        strings[3] = "-"
    return SimpleNamespace(key=m["id"], config=config,
        tool=f'1 {config["size_m"]} {config["reach_m"]} ' + "|".join(strings),
        palette=" ".join(str(config["tile_" + k]) for k in ("red", "green", "blue")),
        model=normalize_obj(take(m["model"], 262144, ".obj")),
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


def action(player, key, count, target, valid, x, y, z, material, underwater, glow=-1, restoring=False):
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
        # The server can replay one of this player's own deleted objects.
        # Keep the pack's placement policy and leave the input timer alone.
        if not restoring and now - last_use.get(player, float("-inf")) < config["cooldown_ms"] / 1000:
            return "deny"
        if key == 0 and count >= config["max_blocks"]:
            return f"full {config['max_blocks']}"
        if key in (1, 3) and not config["allow_remove"]:
            return "deny"
        if key == 2 and not config["allow_finish"]:
            return "deny"
        if not restoring:
            last_use[player] = now
    return requested if objects.allows(event, requested) else "deny"
