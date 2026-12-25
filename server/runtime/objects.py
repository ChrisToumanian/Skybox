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
# Native recipes use the same leaf atlas, wind and detail levels as wild plants.
foliage = frozenset("""
    aspen coastal-tree oak joshua-tree coconut-palm spruce mesquite umbrella-thorn
    pandanus fan-palm weeping-cedar scots-pine larch birch cottonwood red-maple
    barrel-cactus ocotillo gentian paintbrush lupine black-eyed-susan lily-of-the-valley red-trillium
    heliconia spider-lily fir-sapling prickly-pear yucca agave wood-fern leafy-shrub
    sagebrush flowering-brush desert-grass meadow-grass sedge wild-oats buttercups white-daisies
    poppies violet-meadow kelp seagrass
""".split())
limit = 192
mib = 1024 * 1024
active = {}
blocks = None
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
    check(magic == b"OWM1" and 0 < nv <= 16384 and 0 < ni <= 49152 and ni % 3 == 0
          and len(mesh) == 12 + 36*nv + 2*ni, "invalid OWM1 mesh")
    bounds = [.01] * 3
    parts = set()
    for row in struct.iter_unpack("<8fI", mesh[12:12+36*nv]):
        check(max(map(abs, row[:3])) <= (6 if kind >= 19 else 1) and all(abs(t) < 1e6 for t in row[:-1])
              and .5 < math.hypot(*row[3:6]) < 1.4 and row[-1] <= (65535 if kind >= 19 else 4), "invalid OWM1 vertex")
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
            check(re.fullmatch(r"[a-zA-Z0-9_-]{1,48}\.(json|py|obj|owm|gif|jpg|png|yaml|xml)", info.filename)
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
        if m["kind"] == "foliage":
            species = m["species"]
            check(species in foliage and m.get("icon") and key not in reserved, "unknown plant or missing icon")
            r, h = float(m["radius"]), float(m["height"]) * .5
            check(.01 <= r <= 1 and .01 <= h <= 5, "invalid plant dimensions")
            body = b"OWF1" + species.encode("ascii")
            rules = behavior(take(m["script"], 4096, ".py")) if "script" in m else []
            return SimpleNamespace(key=key, kind=18, name=m["name"], bounds=[r,h,r],
                                   color=0x69824b, data=body, digest=hashlib.sha256(body).hexdigest(),
                                   rules=rules, icon=icon(m["icon"]))
        if m["kind"] == "building":
            check(m.get("surface") in surfaces and m.get("icon"), "expected a building surface and icon")
            kind = surfaces[m["surface"]]
        else:
            kind = {"prop": 0, "tv": 1, "table": 2, "bench": 13, "deck": 14,
                    "rail": 15, "post": 16, "lumber": 17, "architecture": 19, "canoe": 20,
                    "decor": 21, "planter": 22, "parasol": 23, "car": 24, "door": 25}[m["kind"]]
        check(key not in reserved or reserved[key] - 5 == kind, "reserved object type")
        color = m.get("color", "67B3AD")
        check(re.fullmatch("[a-fA-F0-9]{6}", color), "expected RRGGBB")
        if kind in surfaces.values():
            mesh = cell_mesh
        else:
            mesh = take(m["model"], mib, (".obj", ".owm"))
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
                               color=int(color, 16), data=body, digest=hashlib.sha256(body).hexdigest(),
                               rules=rules, icon=icon(m.get('icon')))


def thumbnail(slot):
    if slot < 6:
        return blocks.icons[slot] if blocks else b""
    return active[slot].icon if slot in active else b""


def scan():
    """One stable material number per ID, across restarts, removals and renames."""
    global active, slots, stamp, blocks
    folder = base / "assets"
    folder.mkdir(exist_ok=True)
    db = Path.cwd() / "data" / "asset-ids.json"
    if slots is None:
        db.parent.mkdir(exist_ok=True, parents=True)
        slots = json.loads(db.read_text("utf8")) if db.exists() else {}
        ids = [row[0] for row in slots.values()]
        check(len(ids) == len(set(ids)) and all(reserved.get(k, v[0]) == v[0]
              and (k in reserved or v[0] >= 8) and v[0] < limit
              and (v[1] in (0, 1, 2, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25) or v[1] in surfaces.values())
              and len(v[2]) == 3 and all(.01 <= d <= (6 if v[1] >= 19 else 5 if v[1] == 18 and i == 1 else 1) for i, d in enumerate(v[2]))
              for k, v in slots.items()), "bad asset ID registry")
    files = sorted(folder.glob("*.skypack"))
    current = [(f.name, f.stat().st_size, f.stat().st_mtime_ns) for f in files]
    if stamp == current:
        return ""
    updated, mapping = {}, slots.copy()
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
    result = ["UPDATE"]
    for slot, kind, bounds in slots.values():
        obj = active.get(slot)
        prefix = " ".join(map(str, [slot, kind, *bounds]))
        result.append(f"{prefix} {obj.color} {len(obj.data)} {obj.digest} {obj.name}" if obj
                      else f"{prefix} 0 0 - Missing asset")
    messages.append(f"Skybox assets: {len(active) + int(blocks is not None)} loaded")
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
    return decision in ("default", action) and (action != "finish" or 1 <= obj.kind <= 12)
