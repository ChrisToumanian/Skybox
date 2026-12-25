<h1 align="center">
  <img src="src/client/assets/skybox.jpg" alt="Skybox" width="100%">
</h1>

<p align="center">
  <strong>Explore a planet in first person and build on it together.</strong><br>
  Skybox 0.3.0 · Windows 10/11 x64 · C++17 · OpenGL 3.3
</p>

<p align="center">
  <a href="#play-on-this-pc">Play</a> ·
  <a href="#nearby-players">Multiplayer</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#object-packs">Object packs</a> ·
  <a href="#host-a-planet">Hosting</a> ·
  <a href="#build-and-test">Build from source</a>
</p>

In **Skybox**, every server hosts a single spherical planet. Pick a seed and a radius, then meet friends on the coast, swim out to an island or build a lookout above the sandstone ridges. The server saves your structures, landmarks and last position. The default planet measures **175.7 miles (282.7 km)** around the equator.

| Cove · <kbd>M</kbd> then <kbd>1</kbd> | Badlands · <kbd>M</kbd> then <kbd>2</kbd> | Meadow · <kbd>M</kbd> then <kbd>3</kbd> |
| :---: | :---: | :---: |
| ![The starter pier in the turquoise waters of Cove](src/client/assets/guide/cove.jpg) | ![Morning light on layered sandstone in Badlands](src/client/assets/guide/badlands.jpg) | ![Golden trees on a hillside overlooking the sea in Meadow](src/client/assets/guide/meadow.jpg) |

## Play on this PC

Extract the portable ZIP into a writable folder. If you cloned the repository, [build it first](#build-and-test) and open `dist/Skybox-0.3.0`. Both programs run directly from that folder.

1. **Start a planet.** Open `SkyboxServer.exe` and wait for the listening message. Skip this step if a server is already running.
2. **Join it.** Open `Skybox.exe`. Click your name in the top right or press **F3** to set a username. Leave the address at `127.0.0.1:25565` for the local server and press **Enter**.
3. **Find the pier.** Press **M** then **1** for Cove. Walk with **WASD**, look with the mouse and hold **Shift** to sprint. Swim off the pier, hold **Ctrl** to dive and **Space** to surface.
4. **Build something.** Press **E**, pick Wood Plank and click to place it. Press **E** again to put the tools away. **Tab** opens the planet map.

Press **Esc** for the menu. Closing the client leaves the server running. Use **Ctrl+C** in the server console to save positions and stop hosting.

<details>
<summary>Skybox connection screen</summary>

![Skybox at sunset with the server address, Connect button and username](src/client/assets/guide/welcome.jpg)

</details>

## Nearby players

**On one PC**, open `Skybox.exe` twice. The first window uses `world/profile.txt` and the second uses `world/profile-2.txt`. Later windows take the next available profile. Each remembers its own username, bindings and equipment. To change names in the world, open **Esc → Settings** and choose **Save and rejoin**.

**On different PCs**, connect to the same host and port. Press **M** then **3** for Meadow and take a few steps apart to see each other. **V** hides nearby travelers. To hide only their names, turn off **Show player names** in Settings.

Each online player needs a distinct name. `Chris` and `chris` count as the same name while connected. Once a player leaves, the name becomes available. Use the same spelling to return to a saved position. Names accept 1–16 ASCII letters, digits, underscores or hyphens. Leave your name blank for a temporary guest session with a unique label.

## Object packs

Drop a **`.skyasset`** file into the **`assets/`** folder beside `SkyboxServer.exe`. The server scans for changes every second. Connected players can open **E → Building** and scroll down to find the new object. Only the visual data travels to players. They can join without any local packs.

| CRT TV and Lit Table | Jade Cluster |
| :---: | :---: |
| ![An animated screen on a glowing orange table at dusk](src/client/assets/guide/studio.jpg) | ![The downloadable Jade Cluster in the inventory and placed in Meadow](src/client/assets/guide/live-jade.jpg) |
| Both packs come with Skybox. Aim at the tabletop to place the TV, then press **R** to toggle its light. | [Download Jade-Cluster.skyasset](https://raw.githubusercontent.com/ChrisToumanian/Skybox/main/examples/Jade-Cluster.skyasset) or [inspect the source](https://github.com/ChrisToumanian/Skybox/tree/main/examples/jade). |

A pack is a ZIP with a different extension. **Keep `asset.json` at the archive root.** To make a new TV, copy `assets/CRT-TV.skyasset`, open the copy as a ZIP, change its `id` and `name` in `asset.json`, and replace `screen.gif`. Repack the files with the `.skyasset` extension. Keep the same ID to update an existing object and use a new ID for a separate inventory item.

<details>
<summary>Make a pack from an OBJ model</summary>

The [Jade example](https://github.com/ChrisToumanian/Skybox/tree/main/examples/jade) contains a Y-up OBJ mesh, a short interaction script and this manifest.

```json
{
  "format": 1,
  "id": "example.jade",
  "name": "Jade Cluster",
  "kind": "prop",
  "model": "cluster.obj",
  "size": 0.82,
  "color": "42AC91",
  "script": "script.py"
}
```

After the first build, run the packer from the repository.

```powershell
.\build\python\python.exe tools\pack.py examples\jade .\dist\Skybox-0.3.0\assets\Jade-Cluster.skyasset
```

- Use `prop` for a solid-color OBJ, `table` for a diffused light or `tv` for a display. OBJ faces use positive indices and up to 4,096 triangles. `size` sets the longest edge in building cells, from 0.1 to 2. The original TV and table use indexed OWM1 meshes.
- For **TVs**, supply a JPEG `texture` and an animated GIF `screen`. For OBJ TVs, use `usemtl screen` and UV coordinates on the screen faces. The client follows GIF frame delays and uses the screen colors to illuminate nearby surfaces. Keep animations within 256 frames and 18 million pixels across the frames.
- An optional `script.py` declares `interact(event)`. The server reads simple equality tests on `input`, `underwater`, `glow` and `can_place` with literal returns of `default`, `deny` or `toggle_glow`. No imports, file access or calls are supported in downloaded scripts. The trusted server plugin still enforces reach, collisions and build permissions.
- Use a unique lowercase ID, a display name of up to 20 characters, and flat filenames. Each pack can contain up to 12 files and 12 MiB expanded. A server supports 56 additional object IDs across its save history, four TV types and 32 MiB of active visual data. The server logs invalid packs and skips them.
- Renaming a file preserves its identity. Removing a pack hides the inventory item and leaves a placeholder for placed objects. Restoring that ID brings the visuals back. Keep `world/data/asset-ids.json` with your saves.

</details>

## Controls

| Input | Action |
| --- | --- |
| WASD, mouse, Shift | Walk, look, sprint |
| Space / Ctrl | Jump on land. Swim up / dive. Swimming starts automatically in deep water. Look up or down while swimming forward to steer. There is no breath limit. |
| M then 1–6 | Visit Cove, Badlands, Meadow, Pines, Islands or Summit |
| M then F3 | Type a name and press Enter to save a shared landmark. Up and Down select saved places in the travel menu. Enter visits the selection. |
| V | Show or hide nearby players and their names. You stay in first person. |
| Tab | Open or close the world map |
| E / B | Toggle Inventory / open directly to Building |
| P | Toggle the Player window |
| F | Use the equipped flashlight |
| 1–4 in Inventory | Select, Move, Rotate, Paint |
| Left click in Building | Place the selected item or pick an existing object with a control |
| Hold Alt in Building | Release mouse-look and use the pointer |
| Wheel in Building | Scroll over inventory or change tools over the world |
| Right click in Building | Remove the targeted object |
| R in Building | Toggle glow, change a finish or cycle wood colors |
| Enter / Esc while editing | Save and end selection |
| Y as an admin | Toggle flight. Space rises and Shift descends. |
| F1 | Toggle controls |
| F2 | Save a PNG in `world/photos` |
| F11 | Toggle borderless fullscreen |
| Esc | Open or close the menu |

A faint white grid fades in within a few cells of the aim point. It fades away when you turn toward the sky, aim out of reach or leave build mode. The outlined cube shows the next placement. Player overlap, occupied cells and obstructions can prevent placement.

## Building and equipment

Press **E** for Inventory on the left and **P** for Player on the right. You can use either window alone or open both. Hover over the three icons for their names. Click an icon to switch tabs.

- **Building** has concrete, travertine, Wood Plank, white glazed tile, a pier light, a ceramic pot, a CRT TV and a lit table. Scroll over the list to reach the furniture. Pick an item to aim with the mouse and click to place it. Hold **Alt** for the pointer. Blocks snap to a local grid. The four props follow the point you aim at and sit slightly below the soil.
- For **Wood Plank**, click a labeled finish while holding **Alt** or tap **R** to cycle through teak, maple, oak, cedar, cherry, walnut and ebony. Use the paint tool to restain a plank.
- Aim at the tabletop to set the **CRT TV** on it. The screen faces you on placement. Press **R** on the TV or table to switch its glow on or off. The table uses a single smooth orange shell with diffused internal lighting. The silent 25 fps screen keeps looping with glow off. Each client plays the same 126 frames against server time. The renderer limits local illumination to eight nearby sources shared with pier lights.
- **Equipment** holds your flashlight. It starts in the accessory slot under the character. **F** switches it on or off. Drag it to Inventory to stow it and back to the accessory slot to use it again.
- **Clothing** contains a hat, shirt, jacket, gloves, pants and shoes. Drag an item to its matching slot or click its card to toggle it. Check marks indicate equipped items. Nearby travelers see your outfit.

Drag a building item to Main hand or Off hand to save a shortcut. Click an occupied hand while Inventory is open to select that item. Drag between hands to swap them. Drag back to Inventory or right-click a slot to clear it. Loadouts and bindings are saved in the local client profile.

The bottom bar contains **Select**, **Move**, **Rotate** and **Paint**. Choose Select and click an existing object to see all its handles. Drag an arrow to move along its axis, the center to move in the view plane or the ring to turn around the object's upright axis. Move and Rotate isolate their respective handles. Paint offers eight colors and a reset swatch. Changing tools with the wheel or the number keys saves your edits. **Esc** saves and ends the selection. **E** saves and closes Inventory. If the last position is blocked, the last valid one is used. Normal play and the Player window alone have no object interaction.

**Tab** opens a map centered on you. Drag to pan and scroll to zoom from a local view to the whole globe. Use **My location** to recenter. The map draws coastlines, relief and biome colors from the server seed.

Tap **Space** once per jump. You can clear a metre-high block and fall without taking damage. Sprints top out at 6.4 m/s by default. Footfalls use quieter, surface-specific sounds timed to your stride. Rain and underwater particles move in the 3D scene. Badlands have eroded shelves and fine strata. Sun shadows fade between updates, and the flashlight has a warm central beam and a softer outer ring.

In **Settings**, choose Off, Standard or High anti-aliasing. High renders at 1.5 times the width and height before filtering. **Key bindings** accepts letters, Tab, Shift, Ctrl and Space. Click a binding and press a key. Choosing an assigned key swaps the two actions. Save to keep your changes.

## Sky and ground

In **Cove** (M then 1), look across the water to see the cloud banks catch the light. Turn uphill to see wind ripples and clusters of small stones in the sand. The client generates two small, repeating textures at startup. Cloud shading follows the sun, and the ground detail softens with distance. These effects leave the terrain shape, building grid and saved world unchanged.

## Groves and coastal details

Visit **Meadow** (M then 3) and turn inland for gold and copper oaks, red wildflowers and tall grasses. **Pines** (M then 4) mixes white-barked aspens with evergreens. **Islands** (M then 5) has low green canopies, palms and ferns. **Cove** (M then 1) shows the new brass and enamel lamps and patterned ceramics on the starter pier. Turn back toward the dry hills to see branching Joshua trees with pale flower spikes.

Tree shapes and leaf colors follow the world seed and climate. The client generates the foliage texture at startup, models curved branches and individual sprays up close, and simplifies distant crowns. Plant colors are fixed for each location. Plants are decorative. Boulders support your weight. The new scenery can appear beside or through existing builds.

## Host a planet

Start `SkyboxServer.exe`. Remote players can use a fresh package or a copy of `Skybox.exe` with `world/assets`, `world/audio`, `world/shaders` and `world/LICENSE`. Keep your server settings and saves private. In the connection screen enter the server's IPv4 address or hostname, optionally followed by the TCP port. For example, use `127.0.0.1:25565` for a local server. You can also pass an address directly to `Skybox.exe`.

The default server listens on all IPv4 interfaces. For local-only play, set `bind: 127.0.0.1` in `world.yaml` before starting the server. Names identify players and grant admin privileges without account authentication. Anyone can choose an unused name, including an admin name. All players can edit shared structures. Use a trusted network.

### Admin flight

`admins.yaml` starts with `admins: []`. Set it to `admins: ["PlayerOne", "PlayerTwo"]` or use a list like this one.

```yaml
admins:
  - PlayerOne
  - PlayerTwo
```

Names are case-sensitive. The server checks for changes every second. Admins see **Fly** enabled in **Settings → Key bindings**. Press **Y** to toggle flight. Use **WASD** to fly, **Space** to rise and **Shift** to descend. Removing a name also ends active flight.

### World settings

Stop the server before editing `world.yaml`. It accepts a flat YAML mapping of scalar values with optional comments. Keep the first seven keys. Nested structures, aliases and lists are unsupported.

| Key | Default | Meaning |
| --- | --- | --- |
| seed | 3081991 | 32-bit unsigned terrain seed |
| radius_m | 45000 | Radius in metres, from 4000 to 500000 |
| port | 25565 | TCP port |
| bind | 0.0.0.0 | IPv4 listen address |
| max_players | 16 | Simultaneous connections, up to 64 |
| walk_mps | 4.4 | Walk speed in metres per second |
| sprint_mps | 6.4 | Sprint speed in metres per second |
| ocean | true | Generate the coastal world. False or a missing key restores 0.1 desert terrain and its save. |
| day_minutes | 45 | Real minutes per day. Zero freezes the sun. |
| start_hour | 6.75 | Hour at server start, from 0 to 24 |
| weather | 0 | 0 local weather, 1 clear, 2 rain, 3 thunderstorm, 4 fog, 5 blowing dust |
| avatars | true | Share nearby travelers within 180 metres |

Each combination of seed, radius and terrain mode uses its own files in `world/data`. Object edits go to `.owb` before broadcast. An optional `COLORS` section stores paint choices. Existing saves without the section load with their original materials. Named positions and up to 32 shared landmarks go to `.places`. Back up the folder with the YAML settings and plugins. Coastal files have a `-coast` suffix. Skybox 0.3 uses protocol 3 for live object streaming. Update both executables together. A 0.1 YAML remains compatible.

## Blocks example

The six base items and any installed object packs share the placement rules in `world/plugins/blocks/`. The server reads the folder on startup. Remove the folder or set `enabled: false` for walking only. Existing structures stay solid. Missing custom models fall back to cubes.

- `blocks.yaml` sets the block size, reach, object limit, cooldown, removal and finish options. Restart after changing it. The default size is 1 metre and reach is 7 metres. Set `starter_pier: false` before first launch for an empty coast. With the default settings, `pier()` supplies the editable cells near Cove only during creation of the object save. Set `tile_red`, `tile_green` and `tile_blue` to customize glazed tile.
- `model.obj` supplies the ceramic vessel. Replace this local Y-up OBJ and restart the server. The importer reads vertices and positive face indices, triangulates polygons, and scales the result to one cell. Stay within 256 KiB and 1,024 triangles. Materials and external files are ignored. Back up the original mesh first, since all vessels use the current file.
- `ui.xml` names the concrete card and its actions. Restart to publish label changes to clients. Labels accept letters, digits, spaces and hyphens, up to 24 characters.
- `plugin.py` runs on the server. Save edits to reload on the next targeted action. Reloading resets the script's in-memory state.
- `interact(event, config)` receives the player number, input, count, target ID, placement eligibility, proposed centre in planet space, `underwater` and `material` (0–7 for concrete, travertine, wood, lamp, vessel, tile, TV and table, then 8–63 for added packs). A `glow` value of 0 or 1 requests an updated light state during an edit. A value of -1 leaves the lighting unchanged on move events. It returns `place`, `remove`, `finish`, `move` or `deny`. The default script uses `allow_remove` for move, rotation and paint edits. The server validates the target, range and collisions before it saves the result. A script exception denies the action and prints a traceback.

Only install trusted code in `world/plugins`. Python files in that folder execute with the server account’s permissions on the simulation thread. The restricted rules in `.skyasset` packs are parsed separately. The client receives labels and world updates, never executable Python. The client also receives normalized triangle positions. Only structural blocks snap. Each free-placed prop has its own collision bounds. Each TV or table comes from its own server pack. You can step onto low ledges up to 41 cm and walk on decks. There is no gravity simulation for unsupported blocks.

## Portable folders and upgrades

```text
Skybox.exe
SkyboxServer.exe
world.yaml
admins.yaml
blocks.yaml
assets/
    CRT-TV.skyasset
    Lit-Table.skyasset
world/
    assets/     Skybox artwork and guide images
    audio/      sound effects
    shaders/    OpenGL shaders
    plugins/    trusted server code
    runtime/    embedded Python
    data/       saved planets and object IDs, created on first run
    cache/      downloaded visuals, created as needed
```

Stop both applications and keep a backup before upgrading. Extract the new build into a fresh folder.

- From 0.2.6 or 0.2.7, copy `Server/world/data` to `world/data`. Copy the three YAML files from `Server` beside the executables and `Client/world/profile.txt` to `world/profile.txt`. Merge any custom server plugins into `world/plugins`.
- From 0.2.5 or earlier, use `Server/data` and `Client/profile.txt` instead. Merge the old `Server/plugins/blocks/config.yaml` into `blocks.yaml`.
- From 0.3, preserve the three YAML files, `assets`, `world/data`, your profiles and any custom plugins. Downloaded files in `world/cache` can be recreated.

Existing structures retain their coordinates and colors. If terrain changed between versions, you may need to adjust individual objects.

## Build and test

Use Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake 3.21 or later. From PowerShell in the repository, run the build script.

```powershell
.\build.ps1
```

The build downloads the [official Python 3.14.11 embeddable distribution](https://www.python.org/downloads/release/python-31411/) and checks its SHA-256. The cached ZIP in `build` enables subsequent builds offline. MSVC links the C++ runtime statically. The server runtime includes the Python license.

The script runs CTest and stages the portable build in `dist/Skybox-0.3.0`. An existing `world.yaml` tells the script to leave that file and the plugins directory intact. Use `.\build.ps1 -Destination .\dist-fresh` for a clean package with the example files. Close running applications before rebuilding their folders.

The build also creates the two starter packs from `server/assets`. These optional checks use temporary local servers and hidden OpenGL windows.

```powershell
$package = ".\dist\Skybox-0.3.0"
$python = ".\build\python\python.exe"
& $python tests\integration.py $package --graphics
& $python tests\assets.py $package
& $python tests\two_windows.py $package
& $python tests\ten_clients.py $package
& $python tests\gallery.py $package
```

The integration test exercises player movement, inventory, building, multiplayer, shared saves and live pack downloads. The remaining tests check object updates, concurrent profiles, ten moving clients and a fixed set of screenshots. The traffic test measures the simulation separately from visual downloads.

## Source layout

- `src/world.*` defines planet sampling, tangent frames, spawning, motion, collision and ray casting. Sharing this code allows the client to predict movement at 60 simulation steps per second. The server validates inputs, simulates movement and acknowledges poses.
- `src/net.*` implements a small versioned TCP protocol with bounded buffers. `src/server/` owns the authoritative world, saves and Python bridge.
- `src/client/` contains the Win32 window, raw mouse input, inventory, equipment, map, editing controls, XAudio2 playback, OpenGL loader, background terrain meshing and GLSL shaders. The renderer draws concentric terrain rings, shadow maps, a procedural sunset sky and contact shading.
- `server/` contains default settings, the Python host, the two starter packs and the example plugin. `tests/` contains the unit and integration checks.

The connection and pause menus use the wordmarks from the original [Skybox illustration](src/client/assets/skybox.jpg) and [compact logo](src/client/assets/skybox-thumbnail.jpg). The artwork ships in `world/assets`.

The furniture exporter in `tools/furniture.py` runs offline in Blender. `tools/icons.ps1` rebuilds the Windows icon resources. Neither is required to run the game.

Waves, weather and lighting are visual effects. Swimming uses mean sea level. The clock restarts when the server restarts. The sun follows a shared local time across the planet. A Linux port remains future work.

<p align="center">
  <a href="https://github.com/ChrisToumanian/Skybox"><img src="src/client/assets/skybox-thumbnail.jpg" alt="Skybox on GitHub" width="110"></a>
</p>
