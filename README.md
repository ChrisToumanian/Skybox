# Skybox

![Skybox](src/client/assets/skybox.jpg)

Skybox 0.2.7 is a first-person planet explorer for Windows x64. Each C++ server hosts one seeded, spherical world with islands, inlets, enclosed lakes, eroded sandstone, meadows, pine forests and snowy highlands. The OpenGL client generates scenery from the seed. The default 45 km radius puts the sea-level circumference at **175.7 miles (282.7 km)**. Around 61% of the default world is water.

[Play locally](#play-on-this-pc) | [Controls](#controls) | [Host a planet](#host-a-planet) | [Build and test](#build-and-test)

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

## Nearby players

Open **Settings** on the connection screen or press **Esc → Settings** in the world to set your username. Use **Save and rejoin** when changing your name in the world. A blank name joins as a guest. Your username and **Show player names** preference are saved in `Client/world/profile.txt`.

To meet, both players can press **M** then **3** for Meadow. Take a few steps apart and turn to face each other. Nearby travelers have name labels above their heads that fade with distance and disappear behind terrain. Turn off **Show player names** to hide labels alone, or press **V** to hide the travelers too. On one PC, use separate copies of the Client folder with distinct names to keep both profiles.

## Sky and ground

In **Cove** (M then 1), look across the water to see the cloud banks catch the light. Turn uphill to see wind ripples and clusters of small stones in the sand. The client generates two small, repeating textures at startup. Cloud shading follows the sun, and the ground detail softens with distance. These effects leave the terrain shape, building grid and saved world unchanged.

## Groves and coastal details

Visit **Meadow** (M then 3) and turn inland for gold and copper oaks, red wildflowers and tall grasses. **Pines** (M then 4) mixes white-barked aspens with evergreens. **Islands** (M then 5) has low green canopies, palms and ferns. **Cove** (M then 1) shows the new brass and enamel lamps and patterned ceramics on the starter pier. Turn back toward the dry hills to see branching Joshua trees with pale flower spikes.

Tree shapes and leaf colors follow the world seed and climate. The client generates the foliage texture at startup, models curved branches and individual sprays up close, and simplifies distant crowns. Plant colors are fixed for each location. Plants are decorative. Boulders support your weight. The new scenery can appear beside or through existing builds.

## Portable folders and upgrades

The client folder contains **Skybox.exe** and **world**. The server folder contains **SkyboxServer.exe**, **world.yaml**, **blocks.yaml**, **admins.yaml** and **world**. Each executable looks for its own world folder beside it. The two folders hold different files. Keep them separate.

For a 0.2.6 world, copy `Server/world/data`, the three server YAML files and `Client/world/profile.txt` into the same paths in the new release while the server is stopped. Both applications use the same save formats as 0.2.6.

To upgrade from 0.2.5 or earlier, stop both programs and extract into a fresh folder. Copy the old `Server/data` into `Server/world/data` and the old `Client/profile.txt` into `Client/world/profile.txt`. Keep your previous copy as a backup. Merge any custom settings into the new YAML files. The old `Server/plugins/blocks/config.yaml` corresponds to `Server/blocks.yaml`. Existing objects keep their world coordinates, so changes to terrain elevation may require moving some objects.

## Play on this PC

1. Extract the entire portable ZIP into a writable folder. In a source checkout, run the build below first and open `dist/Skybox-0.2.7`.
2. Double-click **Play.cmd**. It starts a server console and a client that joins that server.
3. Walk with **WASD**, look with the mouse and hold **Shift** to sprint. Press **M** then **1** to visit Cove. Walk down the pier into the ocean and hold **Ctrl** to dive. **Space** brings you back up. Use **M** then **2** for Badlands, or **M** then **5** for Islands.
4. Press **Esc** to release the mouse. Quitting the client leaves the standalone server running. Use **Ctrl+C** in the server console to stop it.

If the server is already running, open **Client/Skybox.exe** and press **Enter** to connect. The initial landscape behind the connection screen is a preview. First visits start on a random stretch of coast. A generated name in `Client/world/profile.txt` allows you to return to your last location. On the connection screen, click the player name or press **F3** to change it. Blank means a fresh guest session. Use distinct names for simultaneous players. Names can contain 1 to 16 ASCII letters, numbers, underscores or hyphens.

Windows 10/11 x64 and a desktop OpenGL 3.3 compatible driver are required for the client. Keep the files inside each folder together. Neither application needs an installer or system Python.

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
| F2 | Save a PNG in `Client/world/photos` |
| F11 | Toggle borderless fullscreen |
| Esc | Open or close the menu |

A faint white grid fades in within a few cells of the aim point. It fades away when you turn toward the sky, aim out of reach or leave build mode. The outlined cube shows the next placement. Player overlap, occupied cells and obstructions can prevent placement.

## Host a planet

Start `Server/SkyboxServer.exe`. Other players need only the Client folder. In the connection screen enter the server's IPv4 address or hostname, optionally followed by the TCP port. For example, use `127.0.0.1:25565` for a local server. You can also pass an address directly to `Skybox.exe`.

The default server listens on all IPv4 interfaces. Set `bind: 127.0.0.1` for local-only play. Names identify players and grant admin privileges without account authentication. Anyone can choose an unused name, including an admin name. All players can edit shared structures. Use a trusted network.

### Admin flight

`Server/admins.yaml` starts with `admins: []`. Set it to `admins: ["PlayerOne", "PlayerTwo"]` or use a list like this one.

```yaml
admins:
  - PlayerOne
  - PlayerTwo
```

Names are case-sensitive. The server checks for changes every second. Admins see **Fly** enabled in **Settings → Key bindings**. Press **Y** to toggle flight. Use **WASD** to fly, **Space** to rise and **Shift** to descend. Removing a name also ends active flight.

Stop the server before editing `Server/world.yaml`. It accepts a flat YAML mapping of scalar values with optional comments. Keep the first seven keys. Nested structures, aliases and lists are unsupported.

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

Each combination of seed, radius and terrain mode uses its own files in `Server/world/data`. Object edits go to `.owb` before broadcast. An optional `COLORS` section stores paint choices. Existing saves without the section load with their original materials. Named positions and up to 32 shared landmarks go to `.places`. Back up the folder with the YAML settings and plugins. Coastal files have a `-coast` suffix. Version 0.2 uses a new wire protocol, so update both executables together. A 0.1 YAML remains compatible.

## Blocks example

All eight building items share a single server pack in `Server/world/plugins/blocks/`. The server reads the folder on startup. Remove the folder or set `enabled: false` for walking only. Existing structures stay solid. Missing custom models fall back to cubes.

- `Server/blocks.yaml` sets the block size, reach, object limit, cooldown, removal and finish options. Restart after changing it. The default size is 1 metre and reach is 7 metres. Set `starter_pier: false` before first launch for an empty coast. With the default settings, `pier()` supplies the editable cells near Cove only during creation of the object save. Set `tile_red`, `tile_green` and `tile_blue` to customize glazed tile.
- `model.obj` supplies the ceramic vessel. Replace this local Y-up OBJ and restart the server. The importer reads vertices and positive face indices, triangulates polygons, and scales the result to one cell. Stay within 256 KiB and 1,024 triangles. Materials and external files are ignored. Back up the original mesh first, since all vessels use the current file.
- `ui.xml` names the concrete card and its actions. Restart to publish label changes to clients. Labels accept letters, digits, spaces and hyphens, up to 24 characters.
- `plugin.py` runs on the server. Save edits to reload on the next targeted action. Reloading resets the script's in-memory state.
- `interact(event, config)` receives the player number, input, count, target ID, placement eligibility, proposed centre in planet space, `underwater` and `material` (0–7 for concrete, travertine, wood, lamp, vessel, tile, TV and table). A `glow` value of 0 or 1 requests an updated light state during an edit. A value of -1 leaves the lighting unchanged on move events. It returns `place`, `remove`, `finish`, `move` or `deny`. The default script uses `allow_remove` for move, rotation and paint edits. The server validates the target, range and collisions before it saves the result. A script exception denies the action and prints a traceback.

Only install trusted scripts. They execute with the server account's permissions on the simulation thread. The client receives labels and world updates, never executable Python. The client also receives normalized triangle positions. Only structural blocks snap. Each free-placed prop has its own collision bounds. TV and table meshes and textures ship with the client. You can step onto low ledges up to 41 cm and walk on decks. There is no gravity simulation for unsupported blocks.

## Build and test

Use Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake 3.21 or later. From PowerShell in the repository run

```powershell
.\build.ps1
```

The build downloads the [official Python 3.14.11 embeddable distribution](https://www.python.org/downloads/release/python-31411/) and checks its SHA-256. The cached ZIP in `build` enables subsequent builds offline. MSVC links the C++ runtime statically. The server runtime includes the Python license.

The script runs CTest and stages the portable build in `dist/Skybox-0.2.7`. An existing `Server/world.yaml` tells the script to leave that file and the plugins directory intact. Use `.\build.ps1 -Destination .\dist-fresh` for a clean package with the example files. Close running applications before rebuilding their folders.

Run these optional checks on a desktop with OpenGL. The first launches isolated servers on loopback ports, including a hidden graphical client. Omit `--graphics` for protocol tests alone. The second exports a fixed set of OpenGL frames without a server. The third measures server CPU time and application traffic for ten moving clients on an isolated local server, first spread out and then gathered at Meadow. It excludes TCP/IP overhead and client rendering.

```powershell
$package = ".\dist\Skybox-0.2.7"
& "$package\Server\world\runtime\python.exe" tests\integration.py $package --graphics
Start-Process "$package\Client\Skybox.exe" -ArgumentList '--gallery','build\gallery' -WindowStyle Hidden -Wait
& "$package\Server\world\runtime\python.exe" tests\ten_clients.py $package
```

## Source layout

- `src/world.*` defines planet sampling, tangent frames, spawning, motion, collision and ray casting. Sharing this code allows the client to predict movement at 60 simulation steps per second. The server validates inputs, simulates movement and acknowledges poses.
- `src/net.*` implements a small versioned TCP protocol with bounded buffers. `src/server/` owns the authoritative world, saves and Python bridge.
- `src/client/` contains the Win32 window, raw mouse input, inventory, equipment, map, editing controls, XAudio2 playback, OpenGL loader, background terrain meshing and GLSL shaders. The renderer draws concentric terrain rings, shadow maps, a procedural sunset sky and contact shading.
- `server/` contains default settings, the Python host and the example plugin. `tests/` contains the unit and integration checks.

The client draws the original [Skybox illustration](src/client/assets/skybox.jpg) and [compact logo](src/client/assets/skybox-thumbnail.jpg) over the landscape in the connection and pause menus. The artwork ships in `Client/world/assets`.

The furniture exporter in `tools/furniture.py` runs offline in Blender. `tools/icons.ps1` rebuilds the Windows icon resources. Neither is required to run the game.

Waves, weather and lighting are visual effects. Swimming uses mean sea level. The clock restarts when the server restarts. The sun follows a shared local time across the planet. A Linux port remains future work.
