"""Load server-installed ZIPs in memory. Never extract, import or execute pack files."""
import ast
import hashlib
import json
import math
from pathlib import Path
import re
import struct
from types import SimpleNamespace
import zipfile

base = Path(__file__).resolve().parents[2]
reserved = {"skybox.crt": 6, "skybox.table": 7}
# Stable surface codes shared with the block renderer. Material slots, unlike
# these codes, belong to a world and may differ between installations.
surfaces = {"fired-brick": 3, "fieldstone": 4, "sandstone": 5, "white-marble": 6,
            "slate-tile": 7, "parquet-oak": 8, "hammered-copper": 9,
            "weathered-bronze": 10, "terrazzo": 11, "shoji-panel": 12}
# The index is the species number in plants::specimen.
foliage = """
    aspen coastal-tree oak joshua-tree coconut-palm spruce mesquite umbrella-thorn
    pandanus fan-palm weeping-cedar scots-pine larch birch cottonwood red-maple
    barrel-cactus ocotillo gentian paintbrush lupine black-eyed-susan lily-of-the-valley red-trillium
    heliconia spider-lily fir-sapling prickly-pear yucca agave wood-fern leafy-shrub
    sagebrush flowering-brush desert-grass meadow-grass sedge wild-oats buttercups white-daisies
    poppies violet-meadow kelp seagrass
    black-spruce saxaul olive-tree umbrella-acacia kapok red-mangrove tree-fern
    cotton-grass feather-grass moss-campion
""".split()
# Bit order shared with biomeMask in world.hpp.
biomes = ("coast desert meadow forest island alpine dunes snow jungle tundra taiga cold-desert "
          "steppe mediterranean savanna rainforest mangrove cloud-forest polar").split()
# Stable numeric model IDs in WILD_TYPE. A custom model uses the part
# list with model 0, leaving the native rabbit as the legacy default.
fish_models = ("sardine", "anchovy", "mackerel", "snapper", "butterflyfish", "tang",
               "grouper", "barracuda", "mahi", "ray")
critter_models = ("rabbit", "bear", "wolf", "cougar", "fox", "squirrel", "deer",
                  "snake", "lizard", "songbird", "raptor", "gull", "parrot") + fish_models + (
    "arctic-fox", "moose", "bactrian-camel", "saiga-antelope", "wild-boar", "zebra",
    "jaguar", "fishing-cat", "red-panda", "polar-bear")
limit = 256
show_roles = ("spot", "beam", "strobe", "laser", "uplight", "floor", "neon", "mirror", "fog",
              "panel", "screen", "sign", "pad", "bear", "console", "camera")
mib = 1024 * 1024
active = {}
blocks = None
critters = ""
growth = ""
slots = None
stamp = None
messages = []


def drain():
    text = "\n".join(messages)
    messages.clear()
    return text


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def biome_mask(names):
    check(isinstance(names, list) and 0 < len(names) <= len(biomes)
          and all(name in biomes for name in names) and len(set(names)) == len(names),
          "expected a nonempty list of distinct biome names")
    return sum(1 << biomes.index(name) for name in names)


def number(value, name, low, high):
    check(type(value) in (float, int) and low <= value <= high, f"{name} must be in [{low}, {high}]")
    return value


def rgb(value):
    check(isinstance(value, str) and re.fullmatch("[a-fA-F0-9]{6}", value), "expected RRGGBB")
    return int(value, 16)


def growth_rule(species, spawn, take):
    """Only tree and grass recipes participate in the wild scatter pass."""
    index = foliage.index(species)
    tree = index < 16 or 44 <= index <= 50
    check(tree or 34 <= index <= 41 or 51 <= index <= 53, "spawn requires a tree or grass species")
    check(isinstance(spawn, dict) and spawn.keys() <= {"biomes", "spawnrate", "size", "color", "card", "silhouette"},
          "invalid spawn settings")
    mask = biome_mask(spawn.get("biomes"))
    rate = number(spawn.get("spawnrate"), "spawnrate", 0, 100 if tree else 2000)
    size = number(spawn.get("size", 1), "size", .25, 3)
    card = spawn.get("card", 3)
    check(type(card) is int and 0 <= card <= 7, "card must be an integer from 0 to 7")
    color = rgb(spawn["color"]) if "color" in spawn else 0
    file = spawn.get("silhouette", "")
    check(isinstance(file, str), "expected a silhouette filename")
    silhouette = "-"
    if file:
        rows = take(file, 320, ".mask").splitlines()
        check(len(rows) == 32 and all(re.fullmatch(rb"[0-9A-Fa-f]{8}", row) for row in rows),
              "expected 32 rows of 8 hex digits in the silhouette")
        silhouette = b"".join(rows).decode("ascii").upper()
    return f"{index} {mask} {rate} {size} {color} {card} {silhouette}"


def critter_spec(config):
    """Validate a data-only species and serialize its numeric fields for the server."""
    check(isinstance(config, dict) and config.keys() <= {
        "biomes", "spawnrate", "size", "hopSpeed", "runSpeed", "fleeDistance", "roamRadius",
        "runChance", "temperament", "coats", "earLength", "tailSize", "model", "parts",
        "schoolSize", "depth"
    }, "invalid critter settings")
    traits = ("shy", "neutral", "curious")
    temperament = config.get("temperament", "shy")
    check(temperament in traits, "expected shy, neutral or curious temperament")
    coats = config.get("coats", {})
    check(isinstance(coats, dict) and coats.keys() <= set(biomes), "unknown coat biome")

    def setting(name, default, low, high):
        return number(config.get(name, default), name, low, high)

    model = config.get("model", "rabbit")
    fish = model in fish_models
    fields = [biome_mask(config.get("biomes")), setting("spawnrate", .5, 0, 256),
              setting("size", 1, .25, 3), setting("hopSpeed", 1.4, .1, 8),
              setting("runSpeed", 5.5, .1, 16), setting("fleeDistance", 5, 0, 32),
              setting("roamRadius", 8, .5, 64), setting("runChance", .15, 0, 1),
              traits.index(temperament), *(rgb(coats.get(name, "FFFFFF" if fish else "B68A68")) for name in biomes),
              setting("earLength", 1, .25, 3), setting("tailSize", 1, .25, 3)]
    parts = config.get("parts", [])
    check(isinstance(parts, list) and ((model in critter_models and not parts)
          or (model == "custom" and 1 <= len(parts) <= 16)),
          "expected a built-in critter or a custom model with 1 to 16 parts")
    fields.append(len(parts))
    bones = ("static", "body", "front", "hind")
    for part in parts:
        check(isinstance(part, dict) and part.keys() <= {"center", "halfSize", "color", "bone"},
              "invalid model part")
        for key, low in (("center", -2), ("halfSize", .001)):
            vector = part.get(key)
            check(isinstance(vector, list) and len(vector) == 3, f"expected three {key} coordinates")
            # Millimetre precision keeps all 16 parts inside a 1024-byte WILD_TYPE line.
            fields.extend(round(number(x, key, low, 2), 3) for x in vector)
        bone = part.get("bone", "static")
        if bone in bones:
            bone = bones.index(bone)
        check(type(bone) is int and 0 <= bone <= 3, "unknown bone")
        fields.extend((rgb(part.get("color")), bone))
    fields.append(0 if parts else critter_models.index(model))
    if fish:
        check(set(config["biomes"]) <= {"coast", "alpine", "island", "jungle"},
              "fish require a water habitat")
        school = config.get("schoolSize", [1, 1])
        depth = config.get("depth", [.7, 6])
        check(isinstance(school, list) and len(school) == 2 and all(type(x) is int for x in school)
              and 1 <= school[0] <= school[1] <= 8, "expected schoolSize [minimum, maximum] within 1 to 8")
        check(isinstance(depth, list) and len(depth) == 2 and all(type(x) in (float, int) for x in depth)
              and .35 <= depth[0] <= depth[1] <= 64, "expected depth [minimum, maximum] within .35 to 64 metres")
        # The host consumes this suffix. Mesh model fields stay wire compatible.
        fields.extend(["|", *school, *depth])
    else:
        check("schoolSize" not in config and "depth" not in config, "aquatic settings require a fish model")
    return " ".join(map(str, fields))


def behavior(source):
    """Parse a small Python rules language. Only literal comparisons and decisions."""
    check(len(source) <= 4096, "script too large")
    tree = ast.parse(source.decode("utf-8-sig"))
    fn = tree.body[0]
    check(len(tree.body) == 1 and isinstance(fn, ast.FunctionDef) and fn.name == "interact"
          and ast.unparse(fn.args) == "event" and not fn.decorator_list and not fn.returns,
          "expected def interact(event)")
    rules = []
    for node in fn.body:
        field, value = None, None
        if isinstance(node, ast.If):
            check(not node.orelse and len(node.body) == 1, "expected a single return in if")
            test = node.test
            check(isinstance(test, ast.Compare) and len(test.ops) == 1 and isinstance(test.ops[0], ast.Eq)
                  and isinstance(test.left, ast.Subscript) and isinstance(test.left.value, ast.Name)
                  and test.left.value.id == "event" and isinstance(test.left.slice, ast.Constant)
                  and isinstance(test.comparators[0], ast.Constant), "expected event[field] == literal")
            field, value = test.left.slice.value, test.comparators[0].value
            check(field in ("input", "underwater", "glow", "can_place"), "unknown event field")
            node = node.body[0]
        check(isinstance(node, ast.Return) and isinstance(node.value, ast.Constant)
              and node.value.value in ("default", "deny", "toggle_glow", "place", "finish", "remove", "move"), "unknown decision")
        rules.append((field, value, node.value.value))
    check(rules[-1][0] is None, "missing final return")
    return rules


def obj_model(data, size, screen):
    """Convert Y-up OBJ into flat-shaded OWM1. Screen faces use OBJ UVs."""
    vertices, coords, faces = [], [], []
    part = 3
    for line in data.decode("utf-8-sig").splitlines():
        words = line.split("#")[0].split()
        if not words:
            continue
        if words[0] in ("v", "vt"):
            count = 3 if words[0] == "v" else 2
            point = tuple(map(float, words[1:1+count]))
            check(len(point) == count and all(abs(t) < 1e6 for t in point), "bad vertex or UV")
            (vertices if count == 3 else coords).append(point)
        elif words[0] == "usemtl":
            part = 1 if screen and words[1] == "screen" else 3
        elif words[0] == "f":
            face = []
            for token in words[1:]:
                fields = token.split("/")
                v = int(fields[0])
                uv = int(fields[1]) if len(fields) > 1 and fields[1] else 0
                check(0 < v <= len(vertices) and 0 <= uv <= len(coords) and (part != 1 or uv),
                      "expected positive indices and UVs on screen faces")
                face.append((v-1, coords[uv-1] if uv else (0, 0)))
            check(3 <= len(face) <= 4098, "invalid face")
            for j in range(2, len(face)):
                faces.append((part, (face[0], face[j-1], face[j])))
            check(len(faces) <= 4096, "model exceeds 4096 triangles")
    check(faces and (not screen or any(p == 1 for p, _ in faces)), "missing model or screen faces")
    bounds = [(min(c), max(c)) for c in zip(*vertices)]
    length = max(b-a for a, b in bounds)
    check(length > 1e-7, "empty mesh")
    pts = [tuple((x - (a+b)/2) * size / length for x, (a, b) in zip(v, bounds)) for v in vertices]
    n = len(faces) * 3
    result = bytearray(struct.pack("<4sII", b"OWM1", n, n))
    for part, tri in faces:
        a, b, c = [pts[i] for i, _ in tri]
        u, v = [tuple(y-x for x, y in zip(a, point)) for point in (b, c)]
        normal = [u[i-2]*v[i-1]-u[i-1]*v[i-2] for i in range(3)]
        scale = math.hypot(*normal)
        check(scale > 1e-12, "degenerate triangle")
        normal = [x/scale for x in normal]
        for i, (x, y) in tri:
            result += struct.pack("<8fI", *pts[i], *normal, x, 1-y, part)
    return bytes(result) + struct.pack(f"<{n}H", *range(n))


# Building packs share the same canonical cell on the wire and in the client
# cache. The client generates the actual stretched geometry and face UVs.
cell_mesh = obj_model(b"""v -1 -1 -1
v 1 -1 -1
v 1 1 -1
v -1 1 -1
v -1 -1 1
v 1 -1 1
v 1 1 1
v -1 1 1
f 4 3 2 1
f 5 6 7 8
f 1 2 6 5
f 8 7 3 4
f 4 1 5 8
f 2 3 7 6
""", 1, False)


def extents(mesh, kind):
    magic, nv, ni = struct.unpack_from("<4sII", mesh)
    # Vehicles may be denser and can carry a baked RGB tone above the finish.
    car = kind == 24
    check(magic == b"OWM1" and 0 < nv <= (65535 if car else 16384)
          and 0 < ni <= (196608 if car else 49152) and ni % 3 == 0
          and len(mesh) == 12 + 36*nv + 2*ni, "invalid OWM1 mesh")
    bounds = [.01] * 3
    parts = set()
    for row in struct.iter_unpack("<8fI", mesh[12:12+36*nv]):
        check(max(map(abs, row[:3])) <= (6 if kind >= 19 else 1) and all(abs(t) < 1e6 for t in row[:-1])
              and .5 < math.hypot(*row[3:6]) < 1.4 and row[-1] <= (0xffffffff if car else 65535 if kind >= 19 else 4), "invalid OWM1 vertex")
        bounds = [max(a, abs(b)) for a, b in zip(bounds, row)]
        parts.add(row[-1])
    check(max(struct.unpack_from(f"<{ni}H", mesh, 12+36*nv)) < nv, "invalid mesh index")
    check(kind != 1 or (1 in parts and 4 not in parts), "TV requires a screen surface")
    return bounds


def read(path):
    check(not path.is_symlink() and path.stat().st_size <= 12*mib, "pack exceeds 12 MiB or is a link")
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        check(1 <= len(names) <= 18 and len(set(names)) == len(names)
              and sum(e.file_size for e in z.infolist()) <= 12*mib, "bad file count or expanded size")
        for info in z.infolist():
            check(re.fullmatch(r"[a-zA-Z0-9_-]{1,48}\.(json|py|obj|owm|gif|jpg|png|yaml|xml|mask)", info.filename)
                  and info.compress_type in (0, 8) and info.flag_bits & 1 == 0, "unsupported archive member")

        def take(name, maximum, extensions):
            check(name in names and name.endswith(extensions) and 0 < z.getinfo(name).file_size <= maximum,
                  f"missing, invalid or oversized {name}")
            return z.read(name)

        m = json.loads(take("asset.json", 4096, ".json").decode("utf-8-sig"))
        check(m["format"] == 1 and re.fullmatch(r"[a-z0-9][a-z0-9._-]{0,47}", m["id"])
              and re.fullmatch(r"[A-Za-z0-9][ A-Za-z0-9_-]{0,19}", m["name"]), "bad format, id or name")
        def icon(name):
            if not name:
                return b""
            data = take(name, 16384, ".png")
            check(data[:8] == b"\x89PNG\r\n\x1a\n" and data[12:16] == b"IHDR", "invalid PNG icon")
            w, h = struct.unpack_from(">II", data, 16)
            check(1 <= w == h <= 128, "expected square icon up to 128 px")
            return data

        key = m["id"]
        if m["kind"] == "blocks":
            import host
            group = host.blocks_pack(m, take)
            names_by_slot = ("concrete", "travertine", "wood", "lamp", "pot", "tile")
            group.icons = [icon(m.get("icons", {}).get(name)) for name in names_by_slot]
            return group
        check(key != "skybox.blocks", "reserved object ID")
        if m["kind"] == "critter":
            check(key not in reserved and "script" not in m, "expected a data-only critter with a unique ID")
            config = json.loads(take(m.get("config", "critter.json"), 16384, ".json"))
            return SimpleNamespace(key=key, kind=-1, name=m["name"], spec=critter_spec(config))
        if m["kind"] == "foliage":
            species = m["species"]
            check(species in foliage and m.get("icon") and key not in reserved, "unknown plant or missing icon")
            r, h = float(m["radius"]), float(m["height"]) * .5
            check(.01 <= r <= 1 and .01 <= h <= 5, "invalid plant dimensions")
            body = b"OWF1" + species.encode("ascii")
            rules = behavior(take(m["script"], 4096, ".py")) if "script" in m else []
            spawn = growth_rule(species, m["spawn"], take) if "spawn" in m else ""
            return SimpleNamespace(key=key, kind=18, name=m["name"], bounds=[r,h,r],
                                   color=0x69824b, data=body, digest=hashlib.sha256(body).hexdigest(),
                                   rules=rules, icon=icon(m["icon"]), spawn=spawn)
        if m["kind"] == "show":
            role = m["role"]
            check(role in show_roles, "unknown entertainment role")
            kind = 26 + show_roles.index(role)
        elif m["kind"] == "building":
            check(m.get("surface") in surfaces and m.get("icon"), "expected a building surface and icon")
            kind = surfaces[m["surface"]]
        else:
            kind = {"prop": 0, "tv": 1, "table": 2, "bench": 13, "deck": 14,
                    "rail": 15, "post": 16, "lumber": 17, "architecture": 19, "canoe": 20,
                    "decor": 21, "planter": 22, "parasol": 23, "car": 24, "door": 25}[m["kind"]]
        check(key not in reserved or reserved[key] - 5 == kind, "reserved object type")
        grabbable = m.get("grabbable", False)
        check(type(grabbable) is bool and (not grabbable or kind in (0, 21)),
              "grabbable must be a boolean on a prop or decor item")
        color = rgb(m.get("color", "67B3AD"))
        if kind >= 26:
            # These models use their own finish palette, freeing the RGB field
            # for three bounded show parameters in the existing wire format.
            def setting(field, default, low, high):
                value = m.get(field, default)
                check(type(value) is int and low <= value <= high, "invalid " + field)
                return value
            color = (setting("bpm", 120, 80, 160) | setting("channel", 0, 0, 15) << 8
                     | setting("cue", 0, 0, 7) << 16)
        if kind in surfaces.values():
            mesh = cell_mesh
        else:
            mesh = take(m["model"], (3 if kind == 24 else 1)*mib, (".obj", ".owm"))
            if m["model"].endswith(".obj"):
                size = float(m.get("size", 1))
                check(.1 <= size <= 2, "OBJ size must be 0.1 to 2 cells")
                mesh = obj_model(mesh, size, kind == 1)
        bounds = extents(mesh, kind)
        screen = texture = b""
        if kind == 1:
            texture = take(m["texture"], mib, ".jpg")
            screen = take(m["screen"], 9*mib, ".gif")
            check(texture.startswith(b"\xff\xd8") and screen[:6] in (b"GIF87a", b"GIF89a")
                  and all(0 < d <= 1024 for d in struct.unpack_from("<HH", screen, 6)), "bad TV media")
        rules = behavior(take(m["script"], 4096, ".py")) if "script" in m else []
        body = struct.pack("<III", len(mesh), len(texture), len(screen)) + mesh + texture + screen
        return SimpleNamespace(key=key, kind=kind, name=m["name"], bounds=bounds,
                               color=color, data=body, digest=hashlib.sha256(body).hexdigest(),
                               rules=rules, grabbable=grabbable, icon=icon(m.get('icon')))


def thumbnail(slot):
    if slot < 6:
        return blocks.icons[slot] if blocks else b""
    return active[slot].icon if slot in active else b""


def scan():
    """One stable material number per ID, across restarts, removals and renames."""
    global active, slots, stamp, blocks, critters, growth
    folder = base / "assets"
    folder.mkdir(exist_ok=True)
    db = Path.cwd() / "data" / "asset-ids.json"
    if slots is None:
        db.parent.mkdir(exist_ok=True, parents=True)
        slots = json.loads(db.read_text("utf8")) if db.exists() else {}
        ids = [row[0] for row in slots.values()]
        check(len(ids) == len(set(ids)) and all(reserved.get(k, v[0]) == v[0]
              and (k in reserved or v[0] >= 8) and v[0] < limit
              and (v[1] in (0, 1, 2, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25) or v[1] in surfaces.values() or v[1] in range(26,26+len(show_roles)))
              and len(v[2]) == 3 and all(.01 <= d <= (6 if v[1] >= 19 else 5 if v[1] == 18 and i == 1 else 1) for i, d in enumerate(v[2]))
              for k, v in slots.items()), "bad asset ID registry")
    files = sorted(folder.glob("*.skypack"))
    current = [(f.name, f.stat().st_size, f.stat().st_mtime_ns) for f in files]
    if stamp == current:
        return ""
    updated, mapping = {}, slots.copy()
    wildlife = {}
    building = None
    used = {row[0] for row in mapping.values()}
    total = screens = 0
    for path in files:
        try:
            obj = read(path)
            if obj.key == "skybox.blocks":
                check(building is None, "duplicate blocks pack")
                if obj.config["enabled"]:
                    building = obj
                continue
            check(obj.key not in wildlife, "duplicate critter id")
            if obj.kind == -1:
                check(obj.key not in mapping, "critter id already assigned to a material")
                check(len(wildlife) < 64, "too many critter packs")
                wildlife[obj.key] = obj.spec
                continue
            row = mapping.get(obj.key)
            # Keep the original low-end allocation for custom furniture. Old
            # world IDs remain reserved even when the pack is temporarily out.
            # Preserve the old catalogue order for worlds with <=128 slots.
            candidates = (*range(127, 7, -1), *range(128, limit)) if obj.kind >= 3 else range(8, limit)
            slot = row[0] if row else reserved.get(obj.key, next((s for s in candidates if s not in used), -1))
            check(slot >= 6 and slot not in updated, "duplicate id or catalog full")
            # These two shipped static panels are now framed hinged doors.
            upgrade = row and row[1] == 19 and obj.kind == 25 and obj.key in ("venice.portal", "desert.gate")
            check(row is None or obj.kind == row[1] or upgrade, "use a new id for a different type")
            check(total + len(obj.data) <= 32*mib and (obj.kind != 1 or screens < 4), "asset budget exceeded")
            updated[slot] = obj
            used.add(slot)
            mapping[obj.key] = [slot, obj.kind, obj.bounds]
            total += len(obj.data)
            screens += int(obj.kind == 1)
        except Exception as error:
            messages.append(f"Skipping {path.name}: {error}")
    if mapping != slots:
        tmp = db.with_suffix(".tmp")
        tmp.write_text(json.dumps(mapping, sort_keys=True), encoding="utf8")
        tmp.replace(db)
    slots, active, stamp, blocks = mapping, updated, current, building
    # Keep type indices stable across file renames and unrelated asset edits.
    critters = "\n".join(wildlife[key] for key in sorted(wildlife))
    growth = "\n".join(obj.spawn for obj in sorted(active.values(), key=lambda obj: obj.key)
                       if obj.kind == 18 and obj.spawn)
    # Internal host metadata only. Keep legacy ASSET rows byte-compatible.
    carry = [str(i) for i, obj in active.items() if getattr(obj, "grabbable", False)]
    result = [" ".join(["UPDATE", *carry])]
    for slot, kind, bounds in slots.values():
        obj = active.get(slot)
        prefix = " ".join(map(str, [slot, kind, *bounds]))
        result.append(f"{prefix} {obj.color} {len(obj.data)} {obj.digest} {obj.name}" if obj
                      else f"{prefix} 0 0 - Missing asset")
    messages.append(f"Skybox assets: {len(active) + len(wildlife) + int(blocks is not None)} loaded")
    return "\n".join(result)


def poll():
    try:
        return scan()
    except Exception as error:
        messages.append(f"Asset scan failed: {error}")
        return ""


def allows(event, action):
    slot = event["material"]
    if slot >= 6 and slot not in active:
        return action in ("remove", "move")
    obj = blocks if slot < 6 else active[slot]
    decision = next((answer for key, value, answer in obj.rules if key is None or event[key] == value),
                    "default")
    if slot < 6:
        return decision in ("default", action)
    if decision == "deny":
        return False
    if decision == "toggle_glow":
        return action == "finish" and obj.kind in (1, 2)
    return decision in ("default", action) and (action != "finish" or 1 <= obj.kind <= 12 or 26 <= obj.kind <= 40)
