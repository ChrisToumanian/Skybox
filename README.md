<h1 align="center">
  <img src="https://www.zipfx.net/images/skybox/wordmark.webp" alt="Skybox" width="420">
</h1>

<p align="center">
  <strong>Host a solar system and build with friends on planets and moons.</strong><br>
  Skybox 0.22.3 · Windows 10/11 x64 · C++17 · OpenGL 3.3
</p>

<p align="center">
  <a href="https://www.zipfx.net/skybox.html">Skybox on ZipFX</a> ·
  <a href="https://www.zipfx.net/downloads/skybox-0.22.3-windows-x64.zip">Download stable 0.22.3 for Windows</a> ·
  <a href="https://www.zipfx.net/skybox-downloads.html">Free assets</a><br>
  <a href="#play-on-this-pc">Play</a> ·
  <a href="#nearby-players">Multiplayer</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#object-packs">Object packs</a> ·
  <a href="#host-a-planet">Hosting</a> ·
  <a href="#build-and-test">Build from source</a>
</p>

**Skybox** is a free, open-source multiplayer sandbox for Windows. Walk around your home planet, swim between islands or set up camp on a moon. The default home planet measures **175.7 miles (282.7 km)** around the equator. Anyone with the matching client, a username and the server address can join an open server. No account or registration is required.

Press **M** to follow sunset around the globe or turn on the cloud layer to find local storms. Rain falls in the valleys while snow drifts over the alpine passes. Your structures and last position stay with the world.

## What's new in 0.22.2

- **Meet a friend on the Moon.** Press **M**, open the planet list at the top right and choose **Moon**. Click a blue player name to arrive nearby. You can browse every solid world in the system without moving your character.
- **Give the whole server a meeting place.** An admin can stand at a lunar outpost and type `/set tp Lunar Base`. Everyone with teleport access can click that marker on the Moon map or type `/tp lunar base` from any planet. A second attempt to claim the name gets **Name is taken.** The original marker stays put.
- **Travel by name.** Type `/tp Luna` to join an online player. Capitalization is optional, including in `/TP sPaWn`.
- **Learn the controls on arrival.** The first time you join a server with this client, a translucent guide shows movement, inventory, chat, map, settings and the Play/Build switch. Select **CONTINUE** to take control. The client remembers that choice for your player name and server address in your local profile.

Back up your world folder and update both the server and client for cross-planet maps. Existing teleport permissions still apply.

## What's new in 0.22.1

- **Explore together from the start.** On new servers everyone can use admin tools, including the slew camera and World settings. Use `/admin unset Chris` to turn off admin access for that name and `/admin set Chris` to restore it. Existing `admins:` lists still work.

- **Build a lookout facing home.** Each seed adds a companion and two to five planets, including a ringed gas giant. With teleport access, type `/orbit 1` to visit the companion. The same side always faces home, so you can build a cabin with home framed in the window. Type `/orbit 0` to return.
- **Scout from space.** Desktop admins can press **Y** to leave their character in place and fly the camera through the clouds. Hold **Space** to climb and **Shift** to boost. Press **Y** again to return. To land instead, aim at dry ground within 500 ft (152 m) and click when the teleport icon appears.
- **Choose a home planet.** In [World settings](#admins-and-world-settings), admins can set a radius from 500 m to 637.813 km. Turn off **All Biomes** to let the seed pick a smaller set of habitats or an airless crater landscape. Each solid world has its own terrain and weather. Airless worlds stay clear.
- **Take a canoe offshore.** Swells build and fade over several minutes. The canoe pitches and rolls with its passengers. Swimmers rise with the crests. Paddle back into a river and the water settles.

**Before upgrading**, [back up each world folder](#portable-folders-and-upgrades), including `data/asset-ids.json`. Update the client, server, engine and packs together. To reopen an existing home, keep its seed, radius and terrain settings and leave **All Biomes** on.

![Early light over the sandstone mesas and Joshua trees](https://www.zipfx.net/images/skybox/guide/sunrise.jpg)

| Alpine lake | Pine forest | River crossing |
| :---: | :---: | :---: |
| ![Sunrise over the alpine lake](https://www.zipfx.net/images/skybox/guide/icefall.jpg) | ![Golden hour in a mountain meadow](https://www.zipfx.net/images/skybox/guide/Pines.jpg) | ![Hand-built bridge in the morning light](https://www.zipfx.net/images/skybox/guide/bridge-dawn.jpg) |

### Built in Skybox

**Manhattan** is an optional [example save](https://github.com/ChrisToumanian/Skybox/tree/v0.22.3/examples/manhattan). To explore the city, copy its `data` folder into `worlds/Manhattan` in a separate install and choose Manhattan at the server prompt. Keep the default seed and radius. Type `/go Garage` to visit the street or `/go Lookout` to return to the roof.

![Skyline, trees and traffic along the avenue](https://www.zipfx.net/images/skybox/guide/park-avenue.jpg)

In Play, **left-click a door or seat**. The action icon appears at the pointer in third person and beside the crosshair in first person. A steering wheel means you can drive. A chair means you can ride along. The Trail 4×4 seats two, and the cab, sedan and SUV seat four. Each seat holds one player. Only the driver controls the car.

**W** accelerates and **A/D** steer. Hold **S** to stop, release it and press **S** again to reverse. Release the throttle to coast. Turn hard at speed to slide. Wheels climb over rocks, and the car carries its momentum over crests. Steering only works while the wheels have traction. The suspension rebounds on hard landings and the car keeps rolling. The Trail 4×4 is heavier than the closed cars: it works through its gears to top speed, slows on steep climbs, rides on longer suspension and needs more room to stop. A fast cross-slope run or hard sideways landing can tip a car onto its side or roof. Press **3** for a short hop and twist back onto the wheels. If you wait, recovery starts automatically.

Cars and canoes keep coasting if the driver gets out or disconnects. Passengers can stay aboard or leave independently. Wait for the vehicle to stop before boarding or editing it. Tire tracks and individual bootprints fade on dirt and sand.

Shallow crossings throw spray from the wheels. Deep water stalls the engine. Press **4** to get out and swim while the vehicle sinks. The driver’s bar has **1 Headlights**, **2 Horn**, **3 Right vehicle** and **4 Exit**. Click a button or use its number. Passengers have **1 Exit**. The server saves the parked car. **F** stays assigned to your flashlight on foot.

The [Motor Pool](https://www.zipfx.net/skybox-downloads.html#motor-pool-pack) includes the Yellow Cab, open two-door Trail 4x4, Midnight Sedan and enclosed Midnight SUV. Find them under **Vehicles** in the backpack. Place one on a clear, solid surface. Pick a body color for any of the four cars from its swatches or repaint it later. Each wheel follows the road independently while the body settles over bumps. The silver SUV and bus are decorative. Mix the [Skyline](https://www.zipfx.net/skybox-downloads.html#skyline-pack), [City Park](https://www.zipfx.net/skybox-downloads.html#city-park-pack) and [Avenue](https://www.zipfx.net/skybox-downloads.html#avenue-pack) collections to build another district. All nine tower styles have framed ground-level doors, windows you can look out of and an empty shell for building your own floors and rooms.

**Photograph a mountain basin.** On a new climate world with `basin: true`, try `/go Basin` as an admin or with free teleport enabled. On planets at least 12 km in radius, a survey looks for existing dunes, then ranks viewpoints by the visible sand crests, foothills and snowy skyline. On some seeds the best available view is an open dune field. Finding a viewpoint never modifies the terrain or places scenery. On desktop the command frames the view at 5.6×. Try `/zoom 3.5` for a wider view and `/zoom reset` for normal play. The headset keeps its native field of view.

**Review the biomes.** Run `python tests/relief_biomes.py <installed-folder> --angles --benchmark` after building Release. The test surveys seed 3081991, starts a temporary loopback server with the installed packs, and captures the four compass views at each of 19 natural habitat sites. Use `--seed` for another planet. The printed output folder contains the route, images and frame times. The survey fails if a requested habitat has no safe landing. It never edits a player save.

**Drive the dunes.** On a continental ocean planet, admins and players with free teleport enabled can use `/go Dunes`. Open the backpack with **E**, choose a car from **Vehicles** and place it on a gentle slope. Switch back to Play with **Tab** and left-click the seat you want.

![Trail 4×4 crossing the wind ripples in a dune field](https://www.zipfx.net/images/skybox/guide/dunes.jpg)

![Driving the open-top Trail 4x4](https://www.zipfx.net/images/skybox/guide/park-drive.jpg)

![Stone balconies and red roofs reflected in the canal](https://www.zipfx.net/images/skybox/guide/venice.jpg)

**Venice** is an optional [example save](https://github.com/ChrisToumanian/Skybox/tree/v0.22.3/examples/venice). Copy its `data` folder into `worlds/Venice` in a separate install, choose Venice at the server prompt and keep the default seed and radius.

The example world contains 3,186 editable objects. In Play, left-click the middle seat to paddle or either end seat to ride along. **W/S** paddle forward or reverse and **A/D** turn. Click the exit icon or press **1** to get out. Give yourself some room to coast. The water taxis are scenery. Walk along the quay to reach the café.

![Explorer at the canoe landing](https://www.zipfx.net/images/skybox/guide/embark.jpg)

The explorer has a new face and swept hair. Curved surfaces use smooth normals, and sunlit stone, painted timber, glass and cloth respond differently to the sky. Nearby surfaces cast contact shadows and tint one another in screen space. Reflections and indirect color can fade as their source moves out of view.

Press **M** and zoom in to see large structures and dense neighborhoods as grey footprints. While traveling, the client prepares terrain on a worker thread, streams buffers in small batches and updates nearby objects in view first. Distant edits can take longer to appear when frames are slow.

![Waterfront homes, piers and a bell tower at sunset](https://www.zipfx.net/images/skybox/guide/harbour.jpg)

This gallery town uses 7,017 placed objects for 47 houses, a bell tower and the waterfront. [See the view from the pier.](https://www.zipfx.net/images/skybox/guide/quayside.jpg)

| A timber crossing at dusk | Lagoon villa |
| --- | --- |
| ![Pier lights along a bridge spanning a river at dusk](https://www.zipfx.net/images/skybox/guide/bridge-dusk.jpg) | ![A villa made of stone, white marble and cedar overlooking the lagoon](https://www.zipfx.net/images/skybox/guide/villa.jpg) |
| **Lakeside chalet** | **Desert lookout** |
| ![A timber chalet with a slate roof beside an alpine lake](https://www.zipfx.net/images/skybox/guide/chalet.jpg) | ![Sunlit sandstone lookout with a shaded terrace](https://www.zipfx.net/images/skybox/guide/terrace.jpg) |

![Looking out from the lantern-lit villa through open doors](https://www.zipfx.net/images/skybox/guide/villa-interior.jpg)

The **A-Frame Cabin** is a single object in **Backpack → Building**. Clear and flatten a site at least 8 × 12 metres, then place the cabin facing you. In Play, left-click either leaf to open or close the pair on that floor. Take the stairs to the loft to open the balcony doors. Each floor saves its own door position. Adapted from [Ali-Nasiri’s wooden cabin in forest](https://www.cgtrader.com/items/3406095/download-page) with procedural timber finishes and two-sided glazing.

Three starter packs furnish the buildings pictured above. The [Cabin Starter Pack](https://www.zipfx.net/skybox-downloads.html#cabin-starter-pack) includes 14 pieces, from cut firewood and a ski rack to a pair of enamel cups and a coffee pot. The [Seaside Villa Starter Pack](https://www.zipfx.net/skybox-downloads.html#seaside-villa-starter-pack) adds 15 pieces for the terrace and bar. The [Desert Lookout Starter Pack](https://www.zipfx.net/skybox-downloads.html#desert-lookout-starter-pack) includes 14 pieces, with stone arches, a brass spyglass and a striped awning. Each pack contains individual objects you can place and combine with building materials. The [Entrances pack](https://www.zipfx.net/skybox-downloads.html#entrances) groups all eight framed single and double doors.

These examples use the materials in the Windows download. They were assembled in the in-game screenshot gallery. New worlds start with natural terrain and no placed objects.

## Play on this PC

Extract the [portable ZIP](https://www.zipfx.net/downloads/skybox-0.22.3-windows-x64.zip) into a writable folder. If you cloned the repository, [build it first](#build-and-test) and open `dist/Skybox-0.22.3`. Both programs run directly from that folder.

1. **Start a planet.** Open `SkyboxServer.exe`. At first launch, type a world name, press **Enter** and wait for the listening message. Skip this step if a server is already running.
2. **Join it.** Open `Skybox.exe`. Click your name in the top right or press **F3** to set a username. For the local server, enter `127.0.0.1:25565` and choose **Continue** or press **Enter**. Skybox remembers the last server you successfully joined, including any custom port. Startup always waits for you to continue, even when an address or `--local world.yaml` fills the field for you.
3. **Explore.** Walk with **WASD**, hold **Shift** to sprint and drag with the right mouse button to steer. In deep water, hold **Ctrl** to dive and **Space** to surface. Release **Space**, swim toward a low pier and tap **Space** again to jump onto it.
4. **Build something.** Press **E**, open **Building**, pick Wood Plank and click in the world to place it. **E** closes the inventory, **Tab** toggles building and **M** opens the map.

Press **Esc** for the menu. Closing the client leaves the server running. Use **quit** in the server console to save positions and stop hosting.

<details>
<summary>Skybox connection screen</summary>

![Skybox at sunset with the server address, Continue button and username](https://www.zipfx.net/images/skybox/guide/welcome.jpg)

</details>

## PC VR preview

The Windows client supports PC VR through OpenXR. Connect a PC headset, or connect a Quest to the PC with Link or Steam Link, and start the corresponding OpenXR runtime. The runtime must offer OpenGL and stereo views. The PC still runs Skybox and connects to an ordinary server.

Open **Skybox.exe** and choose **Settings → VR headset → Save**. Use the same switch to return to desktop. It works from the connection screen or the in-game menu. Skybox remembers your choice in your player profile. If the headset cannot start, the desktop stays open. Changing just the headset mode keeps the current multiplayer session.

Use **Settings → VR** to switch pointer hands, change the snap angle, adjust pointer smoothing or reset your head position. Swapping hands mirrors the whole layout so the jump button stays opposite the movement stick.

In the headset, select the server address with the trigger to open the keyboard. Enter an IP address or hostname and an optional port. Choose **Done** to close the keyboard, then select **Continue** to join.

| Default controls | Action |
|---|---|
| Left stick | Walk relative to your gaze. In a vehicle, steer sideways, push forward for gas and pull back to brake or reverse. Press to toggle the map. |
| Right stick | Tilt sideways for snap turns. Tilt up or down to cycle slots and tools, scroll the bag or zoom the map. Press to recenter. |
| Right trigger | Select, interact, place or hold to drag. A steering wheel beside the pointer means drive. A seat means ride. Point at Exit and pull to leave a vehicle. |
| Left trigger | Descend in water or flight, or join structural pieces during placement. |
| A / B | Jump or rise / go back, pause or exit a vehicle. |
| X / Y | Toggle backpack / cycle the bar through Off, Play and Build. |
| Right grip | Grab a nearby carryable prop or use the highlighted slot, including vehicle actions. In build mode, hold over the same object for 0.55 seconds to delete. Release or aim away to cancel. |
| Left grip | Sprint on foot. While building, hold for snapping or uniform scaling. Hold and scroll to rotate a preview or resize the terrain brush. |
| Left grip + right grip | Undo an edit or restore a deleted object in this session. |
| Left grip + X / Y | Equipment / chat during play. |
| Left grip + left stick click | Toggle flight if the server permits it. |
| Left grip + B | Pause while seated in a vehicle. |

Map, Settings, backpack and equipment can stay open together. Hold the trigger on the grab handle above a window or hotbar to move it. Windows stay where you place them. The vehicle bar travels with your seat. Use B for the pause menu or the gear on the VR hotbar for Settings. Recenter to bring open panels back in front of you. The pointer stays active when the bar is hidden. Empty Play slots offer Map, Fly or Land (when permitted), Gear, Build, Chat and Center without changing your desktop shortcuts.

Point at a text field for the on-screen keyboard. To build, open the backpack, select a piece and point past the panels at a surface. Pull the right trigger once to place it. The backpack can stay open. X toggles it. Choose a tool, select the object and drag a handle to edit it. You can also select a size field to type a measurement. In the map, pull the trigger on a destination to travel, or hold and drag to pan.

On Index, left A and B take the place of X and Y. Controllers with only select and menu buttons have limited bindings. The view follows local up as you cross the planet. In a car the horizon stays level as the chassis banks. Face forward and press the pointer stick again after changing posture.

For a local build run `tools\openxr.ps1` before CMake install to stage `engine\openxr_loader.dll`. The optional `--vr` launch flag still works. This PC preview has no standalone headset app or room-scale collision.

In Play, hold either grip within 15 cm of a carryable prop, move your hand, then release. Others see the new location after the server accepts the move. The prop stays upright. Switch to Build and squeeze both grips to undo. Pack authors can set `"grabbable": true` in a small `prop` or `decor` item's `asset.json`. Standard edit permissions still apply. A grip in Play never deletes anything.

Look down to see your jacket, arms and legs. Your headset drives head rotation and leaning. The avatar estimates the waist, elbows and knees. When the OpenXR runtime provides hand joints, the client uses the wrist, finger curl and spread. Otherwise the controllers drive your wrists, the triggers bend your index fingers and the grips curl the other fingers. Keep the controllers for movement, menus and building. Changing the pointer hand leaves the physical left and right hands in place.

On compatible servers, players within 36 metres see tracked poses when avatars are enabled. Pose updates stop when the headset loses focus. Older servers still support the local body view. Recenter facing forward when changing between sitting and standing.

## Nearby players

![A third-person view of two other players in Meadow](https://www.zipfx.net/images/skybox/guide/third-person.jpg)

You start in third person with a free pointer. Hold the left mouse button and drag to orbit your character. **A** and **D** turn you gradually, even while standing still or backing up. Hold the right mouse button to steer with the mouse and sidestep with **A** and **D**. In first person those keys always sidestep.

In Play, **tap the wheel button** to start running forward and tap again to stop. **Hold the wheel button** to walk only until you release it. Move the mouse while holding it to steer. Dragging or holding for at least 220 milliseconds stops walking on release. **W**, **S**, opening a panel or switching windows cancels auto-run. Scrolling the wheel moves the camera up to 24 metres back. Walls and hills pull the camera closer.

Zoom all the way in for first-person mouse-look. This puts building tools away. **E** frees the pointer for inventory. Choosing a building item or pressing **Tab** returns you to third person.

Walking into another player nudges them slightly. Keep moving to slide around them. A short grace period lets you jump as you step down uneven terrain. The game also remembers a tap just before landing. Tap **Space** once per jump.

Choose **Settings → Audio** to select your microphone and speakers, then **Save**. Skybox remembers both devices. If the speakers are unplugged at startup, the client uses the Windows default until you select another output or restart with them connected. You join muted. On a voice-enabled server, press **V** in Play or Build to start talking. Press it again to mute. You can also click the microphone on the hotbar. A speaker appears beside the name of someone talking. Voices get quieter as you walk away and fade out completely at 42 metres (138 feet).

Both players and the server need voice support. Voice uses 20 ms mono Opus frames on the existing game connection. The server relays them to nearby clients without recording them. The connection is unencrypted, so use a server and network you trust.

Press **Enter** to open chat, type a message and press **Enter** again to send it to everyone. Use the wheel over the chat window to read up to 200 messages. **Esc** closes the draft. Joining and leaving produce short notices such as “Chris joined”. The server logs public messages, limited to 180 UTF-16 units.

Player names float above each traveler without a background. Messages shorter than 100 characters also appear briefly in a bubble above the speaker. You can see your own bubble in third person. Longer messages stay in the chat pane. Each new message replaces the last bubble from that player.

Press **/** to start a command. Commands and replies are private. Admin commands appear in red-orange.

| Command | Action |
| --- | --- |
| `/help` | List chat commands |
| `/sit`, `/kneel`, `/sleep` | Rest on the ground. `/sit` uses the nearest seat in reach. Move or jump to stand up. |
| `/setspawn` | Set the shared **Spawn** and the start for new players here (admin) |
| `/set tp Desert Lookout` | Create a public marker at your feet with a name unique across the system (admin). |
| `/tp Desert Lookout` | Travel to a named marker on any planet. Spaces work without quotes. |
| `/tp Luna` | Join online player Luna on their current planet. |
| `/tp Spawn` | Return to this planet’s shared entry point. Spawn is the only local teleport name. |
| `/orbit` | List the solid worlds you can visit with teleport access. |
| `/orbit 1`, `/orbit 0` | Travel to the companion or return home. Use the number from `/orbit` for any other destination. |
| `/fly` | Toggle character flight if the server permits it. |
| `/admin list` | Show who has admin rights and any exceptions privately (admin only) |
| `/admin set Chris` | Grant administrator access to Chris (admin only) |
| `/admin unset Chris` | Revoke administrator access from Chris (admin only). `/admin remove Chris` also works. |
| `/admin teleport` | Check who can teleport (admin only) |
| `/admin teleport off` | Limit teleporting to administrators (admin only) |
| `/admin teleport on` | Allow everyone to teleport again (admin only) |
| `/clear` | Clear local chat history |
| `/showplayers` | Privately check how many nearby players are sending position updates and whether the server allows avatars. |
| `/disconnect` | Return to the connection screen |
| `/quit` | Close this client |

**On one PC**, open `Skybox.exe` twice. The first window uses `engine/profile.txt` and the second uses `engine/profile-2.txt`. Later windows take the next available profile. Each remembers its own username, bindings, action shortcuts and equipment. To change names in the world, open **Esc → Settings** and choose **Save and rejoin**.

Each profile also remembers the last server, audio devices, VR preferences, anti-aliasing, fullscreen, camera distance, name visibility, weather overlay, grid snapping and terrain brush size. A fresh copy uses the corresponding profile from `%LOCALAPPDATA%\Skybox\Profiles` on the same Windows account. Existing profiles in the game folder take priority. Keep both copies private. To reset a profile, close the game and remove its file from both folders.

**On different PCs**, connect to the same host and port. Press **M** and click **Spawn** on the same planet to meet there. No key hides avatars. If an older profile hid them, Skybox shows them again automatically. If a friend is missing, type `/showplayers` on that PC to check for nearby avatar updates. To hide only names, turn off **Show player names** in Settings.

Each online player needs a distinct name. `Chris` and `chris` count as the same name while connected. Once a player leaves, the name becomes available. Use the same spelling to return to a saved position. Names accept 1–16 ASCII letters, digits, underscores or hyphens. Leave your name blank for a temporary guest session with a unique label.

## Swimming and getting ashore

![Swimming up toward the light](https://www.zipfx.net/images/skybox/guide/swim-rise.jpg)

On open water the largest swells can reach 20 ft (6.1 m) from trough to crest. Watch an empty canoe roll as the waves pass under it. Dive below the surface to feel the motion fade. Swells follow their own rhythm, so switching the weather to **Clear** leaves the waves running.

Leave the controls alone to tread water. Swim forward for a crawl at the surface or dive for a longer underwater pull. Other players can see the strokes too. Aim at a dock or riverbank about a metre or less above the waterline. Keep moving toward it and tap **Space** once. Holding **Space** while you rise stops you at the surface until you press again.

## Putting on a show

The [entertainment packs](https://www.zipfx.net/skybox-downloads.html#concert-stage) come in the Windows ZIP. Existing hosts can also install the eight sets separately. Update both executables and the engine folder together. Keep your worlds and configuration. Use the new client to see the effects.

* Put down a riser, trusses and barriers from Building. Add the speaker tower and DJ booth from Decorations. These are props. No music, audio player or media files are needed for the show.
* In Functional, add a Show Console, a Dancing Bear and some lights. Leave build mode and left-click the console to start the room. It starts switched off. The closest console on the same channel within 32 metres controls the fixtures and bears. Left-click individual items to toggle them. An unattended bear performs on its own platform without changing wild bears.
* Add a Dance Pad, Cheer Pad or Bounce Pad. Click one in play mode or enter `/dance`, `/cheer` or `/bounce`. Walking stops your character. Everyone uses the server clock. A disabled nearby console pauses the routine.
* Point camera lenses toward the stage. Place cameras in shot order, then click one to watch the route from there. Cut holds a view, Glide moves to the next lens and Pan sweeps sideways. Each shot lasts eight beats. Only the viewer who clicked changes perspective. Walk to leave.
* The Strobe Bar flashes. Leave it out for a steady show. The Mirror Ball, chase signs and screens also animate. The renderer limits the active light effects to ten nearby fixtures and animates up to 80 nearby stage bears.

To change a show, unpack its `.skypack` and edit `asset.json`. Objects with `kind` set to `show` accept an integer `channel` from 0 to 15, `bpm` from 80 to 160 and `cue` from 0 to 7. Defaults are channel 0, 120 beats per minute and cue 0. A console supplies the tempo for its lights and bears. Camera routes include cameras within 48 metres on the selected channel. Cues 0, 1 and 2 choose cut, glide and pan for cameras or dance, cheer and bounce for pads. Repack the files at the ZIP root or use the pack tool below.

## Object packs

Browse [Skybox Downloads](https://www.zipfx.net/skybox-downloads.html) for **259 free items**. The 32 waterfront pieces are grouped into [Docks & Boats](https://www.zipfx.net/skybox-downloads.html#docks-boats-pack), [Windows & Balconies](https://www.zipfx.net/skybox-downloads.html#windows-balconies-pack), [Courtyard Café](https://www.zipfx.net/skybox-downloads.html#courtyard-cafe-pack) and [Masonry & Roofs](https://www.zipfx.net/skybox-downloads.html#masonry-roofs-pack). Each object is also available separately.

The [Salvage Yard Pack](https://www.zipfx.net/skybox-downloads.html#salvage-yard-pack) includes 27 pieces, from corrugated roof panels and working barn doors to a windpump and a crumpled sedan. A fresh server with every bundled pack has two object slots left. If you need more space for custom items, install only the pieces you want.

For a collection such as the Jungle Foliage Starter Pack, extract the outer ZIP first. Drop each **`.skypack`** file into the **`assets/`** folder beside `SkyboxServer.exe` and restart the server. You can also use the server console command `restart`. Leave the individual `.skypack` files intact. In **E**, look under **Building**, **Decorations**, **Foliage**, **Functional** or **Vehicles**. The server sends validated visuals and icons as you play. The client caches them in `worlds/<world name>/cache` and never needs to run a pack's scripts.

![TV static on a glowing orange table at dusk](https://www.zipfx.net/images/skybox/guide/studio.jpg)

Both packs come with Skybox. Place the TV on the tabletop. In Play, click the TV to turn it on or off.

A pack is a ZIP with a different extension. **Keep `asset.json` at the archive root.** To make a new TV, copy `assets/CRT-TV.skypack`, open the copy as a ZIP, change its `id` and `name` in `asset.json`, and replace `screen.gif`. Repack the files with the `.skypack` extension. Keep the same ID to update an existing object and use a new ID for a separate inventory item.

A [Yucca pack](server/assets/yucca/asset.json) shows how to reuse a native plant. Its `asset.json` sets `kind` to `foliage`, names a supported `species`, and gives a height, radius and icon. The client grows the mesh locally using the same models as wild plants.

<details>
<summary>Make a pack from an OBJ model</summary>

The [Celadon Vase example](https://github.com/ChrisToumanian/Skybox/tree/main/examples/vase) contains a Y-up OBJ mesh, a short interaction script and this manifest.

```json
{
  "format": 1,
  "id": "example.vase",
  "name": "Celadon Vase",
  "kind": "prop",
  "model": "vase.obj",
  "icon": "icon.png",
  "size": 0.64,
  "color": "75B6A3",
  "script": "script.py"
}
```

After the first build, run the packer from the repository.

```powershell
.\build\python\python.exe tools\pack.py examples\vase .\dist\Skybox-0.22.3\assets\Celadon-Vase.skypack
```

- Use `prop` for a solid-color OBJ, `table` for a diffused light or `tv` for a display. OBJ faces use positive indices and up to 4,096 triangles. `size` sets the longest edge in building cells, from 0.1 to 2. The original TV and table use indexed OWM1 meshes.
- For a building material, set `kind` to `building` and choose a supported `surface` such as `fired-brick`. The [brick pack](https://github.com/ChrisToumanian/Skybox/tree/main/server/assets/fired-brick) shows the manifest, script and icon. These packs use the client's built-in procedural surfaces.
- Include an `icon.png` in the pack and reference it from `icon` in the manifest. Use a square PNG up to 128 × 128 and 16 KiB. The bundled icons are 128 × 128 renders of the in-game models with transparent backgrounds. The Blocks manifest has six entries in `icons`, one for each material or prop. Replacing an icon updates connected inventories.
- For **TVs**, supply a JPEG `texture` and an animated GIF `screen`. For OBJ TVs, use `usemtl screen` and UV coordinates on the screen faces. The client follows GIF frame delays and uses the screen colors to illuminate nearby surfaces. Keep animations within 256 frames and 18 million pixels across the frames.
- An optional `script.py` declares `interact(event)`. The server reads simple equality tests on `input`, `underwater`, `glow` and `can_place` with literal returns of `default`, `deny` or `toggle_glow`. No imports, file access or calls are supported in downloaded scripts. The server still enforces reach, collisions and build permissions.
- Use a unique lowercase ID, a display name of up to 20 characters, and flat filenames. Each pack can contain up to 18 files and 12 MiB expanded. A world has 248 object IDs beyond the eight reserved slots. The bundled packs use 246 of those, leaving two for new items in a fresh world. Removing a pack keeps its ID reserved for existing saves. A server supports four TV types and 32 MiB of active visual data. The server logs invalid packs and skips them.
- Renaming a file preserves its identity. Removing a pack hides the inventory item and leaves a placeholder for placed objects. Restoring that ID brings the visuals back. Keep `worlds/<world name>/data/asset-ids.json` with your saves.

</details>

### Wildlife and wild plants

Watch a deer lower its head to forage or a rabbit twitch its ears. Birds make longer flights between trees, land on branches and sometimes walk and peck on the ground. You can hear nearby calls and wingbeats from the direction of the animal. Rabbits wear different coats across the original nine land habitats.

Dive near the shore to look for schools of small fish. They turn together, scatter when a swimmer approaches and gradually regroup. Larger fish and rays appear less often and swim alone. The server chooses the paths, so nearby players see the same animals move. A fish needs room between the seabed and the surface to spawn.

The seventeen imported mammals and ten fish use three levels of mesh detail. The client includes the meshes and maps under `engine/assets/wildlife` so it can show them even if its local server has a different pack selection. Editing `critter.json` changes behavior and coat tints on the server. Replacing the built-in geometry requires rebuilding the client. Use `tools/rabbit.py` with the original `Realistic+Rabbit_FBX.zip` to rebuild the rabbit meshes and extract their shared coat. The other offline tools are `tools/wildlife.py` and `tools/biome_animals.py` for mammals and `tools/fish.py` for fish.

Each species has its own pack. Open `assets/Rabbits.skypack` as a ZIP and edit `critter.json`. Change `spawnrate` from **0.5** to **0.25** to halve the rabbit population target, or use **0** to disable rabbits. Replace the archive in `assets/` with both JSON files at its root. The server picks up the change while players are connected.

For animals and plants, `spawnrate` sets a target per **1,000 m²** of suitable habitat. Slopes, water, plant cover and population limits affect the actual count. Fish use **schools** as the unit, with one fish per school for solitary species. A server accepts up to 64 critter packs. They use no backpack slots.

Use habitat keys in `biomes`. The original keys are `coast`, `desert`, `meadow`, `forest`, `island`, `alpine`, `dunes`, `snow` and `jungle`. On climate worlds you can also use the ten keys below. Each row pairs two independent packs. A plant's `asset.json` controls where it grows. Its animal's `critter.json` controls where it roams.

| Habitat key | Plant | Animal model | Animals per 1,000 m² |
| --- | --- | --- | ---: |
| `tundra` | Cotton grass | `arctic-fox` | 0.16 |
| `taiga` | Black spruce | `moose` | 0.085 |
| `cold-desert` | Saxaul | `bactrian-camel` | 0.088 |
| `steppe` | Feather grass | `saiga-antelope` | 0.19 |
| `mediterranean` | Olive tree | `wild-boar` | 0.16 |
| `savanna` | Umbrella acacia | `zebra` | 0.21 |
| `rainforest` | Kapok | `jaguar` | 0.068 |
| `mangrove` | Red mangrove | `fishing-cat` | 0.13 |
| `cloud-forest` | Tree fern | `red-panda` | 0.15 |
| `polar` | Moss campion | `polar-bear` | 0.08 |

| Built-in model | Default rate | Habitat |
| --- | ---: | --- |
| `rabbit` | 0.5 | Original nine land habitats |
| `squirrel` | 0.26 | Forest, meadow, alpine, jungle |
| `lizard` | 0.18 | Coast, desert, dunes, island, jungle |
| `snake` | 0.10 | Desert, dunes, island, forest, jungle, meadow |
| `deer` | 0.10 | Meadow, forest, alpine, snow |
| `fox` | 0.035 | Meadow, desert, forest, alpine, snow |
| `wolf` | 0.011 | Meadow, forest, alpine, snow |
| `bear` | 0.006 | Meadow, forest, alpine, snow |
| `cougar` (mountain lion) | 0.004 | Forest, desert, alpine, meadow |
| `songbird` | 0.60 | Desert, meadow, forest, alpine, snow, dunes, taiga, cold desert, steppe, Mediterranean, savanna |
| `gull` | 0.55 | Coast, island, tundra, mangrove, polar |
| `parrot` | 0.55 | Jungle, island, rainforest, cloud forest |
| `raptor` | 0.025 | All except polar |

Fish use four water habitats. Choose `alpine` for cold water, `coast` for temperate water, `island` for warm water or `jungle` for warm water in humid regions.

| Fish model | Schools per 1,000 m² | Fish per school | Depth in metres | Habitat |
| --- | ---: | ---: | ---: | --- |
| `sardine` | 0.21 | 5–8 | 0.8–6 | Coast, alpine |
| `anchovy` | 0.19 | 6–8 | 0.6–4 | Coast, alpine, island |
| `mackerel` | 0.16 | 4–7 | 1.5–11 | Coast, alpine |
| `snapper` | 0.17 | 3–6 | 1–7 | Coast, island, jungle |
| `butterflyfish` | 0.17 | 3–5 | 0.85–5 | Island, jungle |
| `tang` | 0.20 | 4–7 | 1.25–7 | Island, jungle |
| `grouper` | 0.054 | 1 | 2–13 | Island, jungle |
| `barracuda` | 0.038 | 1 | 1.4–10 | Coast, island, jungle |
| `mahi` | 0.045 | 1 | 2–12 | Coast, island, jungle |
| `ray` | 0.042 | 1 | 1–9 | Island, jungle |

<details>
<summary>Adjust a school of fish</summary>

Open the sardine pack as a ZIP. In `critter.json`, set `"schoolSize": [3, 5]` for smaller groups and `"depth": [1, 4]` to keep them one to four metres below the surface. Keep the other files at the root of the archive. Save it back to the server's `assets/` folder to apply the new settings.

- Set `schoolSize` to two whole numbers from 1 to 8, smaller first. Use `[1, 1]` for solitary fish.
- Set `depth` to two numbers from 0.35 to 64 metres, shallowest first. Shallow water can reduce a school's size or prevent it from spawning.
- Use `hopSpeed` for cruising speed and `runSpeed` for escape speed, both in metres per second. A shy fish flees when a player comes within `fleeDistance` metres.
- A coat tint of `FFFFFF` preserves the painted markings. Fish default to this tint when a habitat has no entry in `coats`.

</details>

<details>
<summary>Make a meadow hare pack</summary>

Save these two files in a new folder. ZIP the files together and name the archive `Meadow-Hares.skypack`. A new ID lets the hares live alongside the original rabbits.

**`asset.json`**

```json
{
  "format": 1,
  "id": "example.meadow-hares",
  "name": "Meadow Hares",
  "kind": "critter",
  "config": "critter.json"
}
```

**`critter.json`**

```json
{
  "model": "rabbit",
  "biomes": ["meadow"],
  "spawnrate": 0.25,
  "coats": {"meadow": "AC754A"},
  "size": 1.2,
  "earLength": 1.4,
  "tailSize": 0.8,
  "temperament": "shy",
  "fleeDistance": 7,
  "roamRadius": 12,
  "hopSpeed": 1.6,
  "runSpeed": 7,
  "runChance": 0.2
}
```

- `spawnrate` ranges from 0 to 256. `coats` maps biome names to six-digit RGB colors. Missing colors for land animals and birds default to `B68A68`. The three size multipliers range from 0.25 to 3.
- A `shy` animal runs away, a `curious` one approaches and a `neutral` one ignores players. `fleeDistance` sets the reaction distance from 0 to 32 metres. `roamRadius` sets how far the animal wanders from home before turning back, from 0.5 to 64 metres.
- `hopSpeed` ranges from 0.1 to 8 m/s and `runSpeed` from 0.1 to 16 m/s. `runChance` is the probability of starting a spontaneous run, from 0 to 1.

To shape another animal, set `model` to `custom` and add a `parts` array of 1–16 ellipsoids. One body part could be `{"center":[0,0.12,0],"halfSize":[0.09,0.12,0.18],"color":"000000","bone":"body"}`. Coordinates run right, up and forward in metres from ground level. Each center coordinate can range from −2 to 2 and each half-size from 0.001 to 2, rounded to millimetres. Use `000000` to inherit the coat or a fixed RGB color for markings. Choose `static`, `body`, `front` or `hind` for the part's motion. The built-in rabbit alone uses `earLength` and `tailSize`.

</details>

<details>
<summary>Change wild trees and grass</summary>

The 16 tree packs and eight grass and meadow flower packs have a `spawn` section in `asset.json`. In `assets/Oak.skypack`, replace the value of `spawn` with this object to grow smaller oaks only in forests. Manually placed oaks keep their original dimensions.

```json
{
  "biomes": ["forest"],
  "spawnrate": 4,
  "size": 0.8,
  "color": "688949",
  "card": 4,
  "silhouette": "distant.mask"
}
```

Set `spawnrate` from 0 to 100 for trees or 0 to 2,000 for grass. A rate of 0 disables that rule. `size` scales wild plants from 0.25 to 3. Omit `color` or use `000000` for the natural leaf palette.

**Distant shapes.** Each of these packs includes a 32 × 32 cutout in `distant.mask`. Draw just the cluster of leaves, a single palm frond or a tuft of grass. Skybox supplies the trunk and arranges the cutouts around it. To use the built-in texture, omit `silhouette`. The `card` values 0 through 7 select spruce, fir, frond, meadow, brush, fern, oats and sedge, respectively.

The mask is a plain ASCII file at the archive root with 32 lines of eight hexadecimal digits, top row first. Each digit describes four pixels, with the high bit on the left. A 1 is opaque and a 0 is clear. For example, `80000001` shows only the two outer pixels and `000FF000` shows the middle eight.

</details>

## Controls

| Input | Action |
| --- | --- |
| WASD / Shift | Walk / sprint. On steep ground, keep moving uphill to scramble on hands and toes. The limit is about 55°. |
| Left-click in Play | Sit on furniture, use a TV or take a seat in a car or canoe. Walk to stand up. |
| 1 / 2 / 3 / 4 while driving | Headlights / horn / right vehicle / exit |
| 1 in a canoe or passenger seat | Exit |
| Left drag / right drag | Orbit in third-person play / turn and steer |
| Space / Ctrl | Jump on land. Hold to swim up / dive. At the surface, tap Space to jump onto a low ledge. Swimming starts automatically in deep water. Look up or down while swimming forward to steer. There is no breath limit. |
| V | Mute or unmute your microphone |
| Middle button in play | Tap to toggle auto-run. Hold to walk and drag to steer. |
| Wheel in play | Zoom between first person and third person |
| Enter in play | Open world chat or send the current message |
| / | Start a client command |
| M | Open or close Map |
| E | Open or close the backpack on the lower right |
| P | Open or close the Player window on the left |
| Tab | Switch between Play and Build |
| 1–9, 0 in Play | Use actions 1 through 10 |
| F | Use the equipped flashlight |
| 1 while building | Select the placement tool for the current item |
| 2–6 while building | Select, Move, Rotate, Stretch, Paint |
| 7 / 8 / 9 while building | Raise / Lower / Flatten terrain |
| C while building | Clear generated plants and rocks inside the brush |
| Wheel with a terrain tool selected | Adjust the brush radius between 2 and 24 metres |
| Left click in Building | Place the selected item or pick an existing object with a control |
| Wheel over the build bar / Inventory | Cycle tools / scroll the grid |
| Right click in Building | Mint corners mark an editable object. Hold the right button to see the trash can. Release on the same placed object to remove it. Drag to turn the camera and cancel removal. |
| Left-click a nearby chair, sofa, stool, lounger or bench in Play | Sit down. Start walking to stand up. |
| Ctrl + left click in Build | Align compatible pieces at a bridge or timber joint |
| R in Building | Switch TV power, toggle table glow, change a finish or cycle wood colors |
| Enter / Esc while editing | Save and end selection |
| Y (desktop admins) | Toggle the slew camera. Aim with the mouse, move with WASD, rise with Space, descend with Ctrl and boost with Shift. In space use Q and E to roll. |
| /fly with permission | Toggle character flight. Space rises and Shift descends. |
| F1 | Show or hide controls in Play, Build or Edit. The Building column lists tools and Shift shortcuts. |
| F2 | Save a PNG in `engine/photos` |
| Shift+F2 | Save the desktop scene without names or the interface |
| Enter, then `/zoom 1` to `/zoom 16` | Set desktop optical magnification. Decimal values work. Use `/zoom reset` to return to 1×. |
| F11 | Toggle borderless fullscreen |
| Esc | Close an open panel or toggle the menu. Keep the current bar. |

Place a block, fence or decoration anywhere within reach. The preview follows the cursor without a grid. Its base rests on the terrain or the surface you point at.

### Vegetation detail

Under **Settings → Graphics**, **Ground vegetation** adjusts grasses, flowers and other low plants. **Distant tree visibility** controls the range of distant stands up to the edge of loaded terrain. Both sliders run from 0% to 100% and default to 50%. The midpoint requests 2.5 times the original density or range, and the maximum requests five times the original. Nearby trees stay in place. Choose **Save** to refresh the landscape. Higher values can reduce frame rate. These local settings preserve the seed, other players’ views and previously cleared plants.

### Shape the ground

Press **Tab** to build. Choose **7 Raise**, **8 Lower** or **9 Flatten** on the same row as the object tools. Point at exposed ground and scroll to change the circle’s radius. Hold the left mouse button to sculpt. The edge of each stroke blends into the surrounding land.

![Raising a patch of meadow with the circular brush](https://www.zipfx.net/images/skybox/guide/terrain-brush.jpg)

Objects follow the ground beneath their centers. A floor can carry furniture and people standing on it. Floating pieces and canoes stay independent. Use a brush wide enough to cover separate foundations if you want them to move together.

For a level foundation, start **Flatten** at the height you want and drag across the site. Release the button before choosing a different height. Select an object tool or press **Tab** to finish.

For a building site, press **C** or choose **Clear** between Flatten and Grid Snap. Scroll to set a 3–24 metre radius, then click or drag. Clear removes wild vegetation and loose rocks rooted inside the circle while preserving ground height and player-placed objects. It reaches trees across all graphics settings. Both the host and client need a version that supports Clear.

**Keep the brush clear of any natural arch or tower you want to save.** All four brushes remove the whole formation when the brush overlaps its footprint, even if you only touch one side. Only Raise, Lower and Flatten shape the ground underneath. Flatten uses the underlying ground height when you start on an arch. **Ctrl+Z cannot restore the formation.**

Update both the server and the client to 0.13 or later to share terrain changes. The server saves strokes in a separate `.terrain` file alongside the planet’s objects and locations. Back up the entire world folder together. The original seed stays the same. Each world holds up to 65,536 brush applications, with a height range of 64 metres above or below the original surface. **Ctrl+Z** applies only to placed objects. Clearing and sculpting are permanent.

## Building and equipment

In desktop Build mode, point at a visible surface within 500 feet (152.4 metres) of your character. You can place, select, paint, move, rotate, resize or delete pieces, clear wild plants and use Raise, Lower and Flatten across this range. The starting object and the finished edit must both be in reach. When the camera looks down on a stack, a click on the top face places the next block above it. Update the client and host together to use camera aiming. Everyday interactions such as opening doors and boarding vehicles keep their shorter ranges.

Toggle the **grid** at the right end of the Build tools in VR or on desktop, or press **0** on the keyboard. A white grid fades out around your preview. The object snaps to the centre of a cell on the ground or on the face you point at. The Blocks pack sets the spacing (one metre by default). Turn it off for free placement. An explicit structural join takes priority over the grid. Older servers keep their shorter placement range and omit this button.

The bundled Blocks pack now allows building up to the world limit of 16,384 total objects. If you maintain your own pack, check `max_blocks` in `blocks.yaml` before adding to an existing town.

**Windows and doors.** Stand outside, select a window or framed door, then hold **Ctrl** and left-click the side of a single upright block wall. The whole frame must fit and the wall can be up to 1.2 m thick. Doors align to the base of the wall. The cut leaves up to four matching editable blocks. Removing the insert leaves the opening. A regular click works for an opening you already built.

The side facing you at placement reflects the sky. Look out through the glass from indoors. In Play, walk up and left-click a door or its frame from either side. It opens or closes instantly when the panels have room. The server saves the door position.

**Other builds.** Use Stretch on an Istrian Column to lengthen the shaft while keeping its base and capital intact. Find the Lagoon Canoe under **Vehicles** and place it on clear water.

| Inventory | Player |
| --- | --- |
| ![Six-column inventory](https://www.zipfx.net/images/skybox/guide/workshop.jpg) | ![Player view and the jacket color picker](https://www.zipfx.net/images/skybox/guide/player.jpg) |

Press **E** for your backpack and **P** for Player. The Player window shows the same explorer you see in third person. Choose **Type 1** for the male explorer with short hair or **Type 2** for the female explorer with long hair. Choose **Skin** and **Hair** independently. Your selections save to your profile and are visible to nearby players on a compatible server. Open both windows to drag equipment between them. The first tab, [**Inventory**](https://www.zipfx.net/images/skybox/guide/inventory.jpg), starts empty. The other tabs hold **Building**, **Decorations**, **Foliage**, **Functional**, **Vehicles**, **Equipment** and **Clothing**. Selecting a building item keeps the backpack open, switches to Build and attaches the item to slot **1**.

Hover over an item to enlarge its preview. Click a customizable item to expand its tile and reveal a 3×3 grid of colors. Dark empty squares are unused. Click elsewhere to dismiss the card. Pick a swatch before placement or use **Paint** to change an object later. Wood Plank has named stains. Each piece of clothing and the backpack has eight color choices. Open **P** alongside **E** to preview an outfit, then click a swatch to wear that color. Your profile remembers clothing colors when you take an item off, and other players see your outfit.

| Play | Menu |
| --- | --- |
| ![Ten actions and the backpack button](https://www.zipfx.net/images/skybox/guide/actions.jpg) | ![Centered menu showing Environment for an admin](https://www.zipfx.net/images/skybox/guide/paused.jpg) |

**Tab** switches between the two bars. In Play, the flashlight starts in slot **1**. Drag an item from the backpack or an equipped slot to assign an action. Click an action or press its number to use it. **0** activates slot **10**. Drag between actions to swap them or right-click to clear one. A building shortcut takes you straight into Build. The backpack button displays its current key.

Press **Esc** on desktop or **B** in VR to open a centered menu with Settings, World settings for admins, Disconnect and Quit. The **×** or **Esc** returns you to the same mode. Switching windows releases the mouse and movement keys and leaves your panels as they were.

- **Building** includes Concrete, Travertine, Wood Plank and white Glazed Tile. Ten individual packs add Fired Brick, Fieldstone, Sandstone, White Marble, Slate Tile, Parquet Oak, Hammered Copper, Weathered Bronze, Terrazzo and Shoji Panel. Press **R** for an alternate finish. Click to place the material where you point.
- **Decorations** holds the pier light, ceramic pot, CRT TV, lit table and downloaded props. They face you, follow the point under the mouse and sit slightly below the soil.
- For **Wood Plank**, click a labeled finish or tap **R** to cycle through teak, maple, oak, cedar, cherry, walnut and ebony. Use the paint tool to restain a plank.
- Aim at the tabletop to set the **CRT TV** on it. The screen faces you on placement. In third-person Play, stand within three metres and move the pointer over the TV. Left-click when the power icon appears. The picture, light and receiver hiss switch together for everyone. The server saves the power state. The bundled CRT plays animated static and its directional hiss fades out over ten metres. **R** in Build also switches TV power or toggles the table’s glow. The renderer shares eight nearby light sources among TVs, tables and pier lights.
- [**Foliage**](https://www.zipfx.net/images/skybox/guide/foliage.jpg) has 54 kinds of trees, shrubs, flowers, grasses and aquatic plants. Pick a plant and left-click to place it. You can move, rotate or scale it like any other placed object.
- Hosts can disable clearing and removal using `allow_remove: false` in the Blocks pack. Clearing applies to all players and persists when the server restarts.
- **Functional** includes the [Rustic Bench](https://www.zipfx.net/images/skybox/guide/bench.jpg). Place it, switch to Play with **Tab**, then stand beside the seat. When the chair icon appears, left-click to sit. You can click seats from up to 2.65 m away horizontally. Start walking to stand up and walk away.
- **Equipment** holds the backpack and flashlight. Drag the pack off **Back** to stow it without changing your jacket. **E** still opens your inventory. Equip the flashlight in **Accessory** and press **F** to draw or put it away. The beam follows the lamp in your hand.
- **Clothing** contains a hat, shirt, jacket, gloves, pants and shoes. New players start with the hat in their backpack. Existing outfits are preserved. Drag an item to its matching slot or click its card to toggle it. Check marks indicate equipped items. Nearby travelers see your outfit.

Drag a building item to Main hand or Off hand to save a shortcut. Click an occupied hand in Player to select that item. Drag between hands to swap them. Drag back to the backpack or right-click a slot to clear it. Loadouts and bindings are saved in the local client profile.

| Placement preview | Move and rotate |
| --- | --- |
| ![Concrete placement with the inventory open](https://www.zipfx.net/images/skybox/guide/placing.jpg) | ![Turn and Tilt controls on a selected block](https://www.zipfx.net/images/skybox/guide/rotation.jpg) |

The selected item uses **1**. The controls to its right are **2 Select**, **3 Move**, **4 Rotate**, **5 Stretch** and **6 Paint**. Choose Select and click an existing object to see its move and rotation handles. Drag an arrow to move along its axis or the center to move in the view plane. The **Turn** ring rotates around the local vertical. **Tilt** pitches the object about its right axis. Hold **Shift** when dragging to align rotation to 15° steps from compass north or level, or to move in 10 cm increments. Move and Rotate isolate their respective handles. Paint offers eight colors and a reset swatch. Only you see the placement preview and unsaved edits. Changing tools with the wheel over the bar or the number keys saves your edits. **Esc** ends the selection, **E** toggles the backpack and **Tab** switches to Play. All three save edits.

While placing an item, hold **Shift** and scroll to turn it in 15° steps without changing the camera distance. Static pieces can overlap. Surface snapping still works. Positions outside reach or obstructing a player can still be refused. Press **Ctrl+Z** in Build to step back through individual drags, dimension and finish changes. After switching tools you can also undo saved edits and deletions, including cleared plants. The server keeps the last 32 changes for this connection and world.

Choose **5 Stretch** and click a placed plant, light, piece of furniture or vehicle. Drag the single diagonal handle or type a percentage from 25 to 400. The object scales evenly around its base. Canoes keep their waterline. Everyone must exit a vehicle before it can be edited.

For a building block, choose **5 Stretch** and click the block. The six handles follow the object's axes. **X+ / X-** are red, **Y+ / Y-** are green and **Z+ / Z-** are blue. Pull a handle to move just that face. The opposite face stays put, even after a tilt. Hold **Shift** to light up all three axes and scale proportionally from the base. For an exact size, click an **X**, **Y** or **Z** field, type centimetres with up to two decimal places and press **Enter**. Press **Esc** or switch tools to save. Each axis can range from 5% to 256 times its original dimension. To make a thin wall, reduce one horizontal axis and extend the other. The surface pattern repeats at its original scale. Collision, picking and placement use the new dimensions.

| Building materials | Stretch |
| --- | --- |
| ![Ten architectural surfaces on thin panels](https://www.zipfx.net/images/skybox/guide/surfaces.jpg) | ![Three local axes on a thin concrete wall](https://www.zipfx.net/images/skybox/guide/stretch.jpg) |

### A timber footbridge

Choose **Building → Bridge Planks** for a two-metre section. Place it on the bank. Click to place the next piece freely, or hold **Ctrl** and click the end to join sections. **Bridge Rail** also works as a freestanding fence. Use **Ctrl** on a deck edge to align it with the span. Add **Bridge Posts** for supports below the deck.

For custom framing, scroll down to **2×4 Board**, **4×4 Timber**, **4×8 Beam** or **6×6 Timber**. These sizes are in inches. Each piece starts two metres long. Choose **6**, click the piece and drag the blue **Z** square to lengthen it from its fixed end. The readout shows centimetres. Use **Ctrl** at the end with another piece to continue a run. A two-metre beam can extend up to 512 metres.

| Timber span | Rest stop |
| --- | --- |
| ![Wooden footbridge with X-braced sides and timber piles](https://www.zipfx.net/images/skybox/guide/bridge.jpg) | ![Explorer resting on a two-plank bench](https://www.zipfx.net/images/skybox/guide/bench-sit.jpg) |

**M** opens Map centered on you. Drag to pan and use the wheel to zoom. Every solid world has its own shared **Spawn**. Click the house or its label to travel to the entry point on the displayed map. An admin can move it with `/setspawn`. The map shows daylight, night and the moving twilight boundary. Select **Weather** in the lower right for cloud cover, rain, storms, fog and dust. The header shows the weather at your location and the server’s base setting. Zoom in to see a local front in detail.

Watch the leading edge of an approaching shower. Rain can veil one side of a valley while the other stays bright. Where moist air rises over exposed mountain shoulders, thin strands of cloud can form across the ridge. Weather keeps moving when the solar clock is paused with `day_minutes: 0`.

On dry ground a moving bank of dust can obscure one side of the horizon before it reaches you. Natural dust storms draw sand from desert terrain and weaken over wet ground. Gusts carry grains past the camera. The strongest natural dust storms can produce occasional lightning and delayed thunder. Selecting **Dust** alone does not trigger lightning.

Weather sound follows the camera. In first person, a closed cabin muffles wind, rain and thunder. Switch to the outside camera to hear the storm at full volume. Open-top vehicles leave both views exposed.

For repeatable comparisons, run `build/python/python.exe tests/basin_gallery.py dist/Skybox-0.22.3 --weather` with the path to a local package. The first two pairs show the same seeded lookout in clear air and under a local storm or shower. The fifth shot uses the automatic forecast.

| Day and night | Weather radar |
| --- | --- |
| ![The sun and the dark side of the planet](https://www.zipfx.net/images/skybox/guide/map-day-night.jpg) | ![Clouds and rain over the terrain](https://www.zipfx.net/images/skybox/guide/map-radar.jpg) |

Tap **Space** once per jump. You can clear a metre-high block and fall without taking damage. Sprints top out at 6.4 m/s by default. Footfalls use quieter, surface-specific sounds timed to your stride. Rain and underwater particles move in the 3D scene. Badlands have eroded shelves and fine strata. Sun shadows fade between updates, and the flashlight has a warm central beam and a softer outer ring.

Under **Settings → Graphics**, choose **Off**, **Standard** or **High** anti-aliasing. **High** is the default. It smooths distant shorelines and follows edges after the water and sky are drawn. On desktop it also renders the scene at 1.5 times the width and height. VR keeps the headset’s eye resolution. **Standard** uses a lighter filter if you need more frame rate.

To keep the **High** edge filter at native resolution, set the environment variable `SKYBOX_NATIVE_RESOLUTION` to `1` before launching the client.

Under **Key bindings → Keyboard**, click a binding and press a letter, Tab, Shift, Ctrl or Space. Choosing an assigned key swaps the two actions. Save to keep your changes.

### Xbox controller

Left-click the driver's seat in Play, then use an Xbox or compatible XInput controller. Open **Settings → Key bindings → Controller** to see the fixed driving controls.

| Input | Action |
| --- | --- |
| Left stick | Steer |
| RT | Accelerate. Release to coast. |
| LT | Brake. Once stopped, release LT and squeeze it again to reverse. |
| Right stick | Look around |
| Press the right stick | Switch between first and third person |
| A / X | Sound the horn / toggle headlights |
| B / Y | Flip the car upright / exit the vehicle |

In the middle seat of a canoe, use **RT** to paddle forward, **LT** to reverse and the **left stick** to steer. Passengers can look around and press **Y** to leave.

## Sky and ground

New ocean planets start from five to nine continental cores. Their coastlines may split or merge. Small islands form along the shelves. River channels follow drainage basins to the sea and use the same swimmable water level as the ocean. The default 45 km radius gives a circumference of about 283 km (176 miles).

New installations enable `climate: true` in `world.yaml`. Both the server and clients need the climate build to explore a new climate planet together. Latitude influences temperature, with tropical lowlands at the equator and tundra or ice toward the poles. Rainfall, coastal exposure and mountain ranges break up these belts. Climb a high ridge to see lowland vegetation give way to alpine rock and snow.

Riverbanks show damp soil, moss and clearer water in sheltered channels. To try weathered terrain with an older `world.yaml`, stop the server and set `ocean`, `climate`, `basin` and `weathered` to `true`. Start the server again and choose an unused seed in **Esc → World settings**.

The planets share a clock. Local solar time depends on longitude. Look for the companion crossing the sky above home, or watch the stars turn behind the gas giant’s rings. On worlds with an atmosphere, wispy cirrus, low cloud banks and taller clouds follow local conditions. Rain turns to [drifting snow](https://www.zipfx.net/images/skybox/guide/snow.jpg) across the snowline, including during storms. Lightning touches the ground or sea. Thunder arrives after the sound has crossed the distance to your character at 343 metres per second.

| Storm | Night |
| --- | --- |
| ![A branching strike reaching the hills](https://www.zipfx.net/images/skybox/guide/storm.jpg) | ![The night sky through the palms](https://www.zipfx.net/images/skybox/guide/night-stars.jpg) |

In **Cove**, look across the water to see the cloud banks catch the light. Turn uphill to see wind ripples and clusters of small stones in the sand. The client generates small, repeating textures at startup. Cloud shading follows the sun, and the ground detail softens with distance. On continental worlds, the shared terrain sampler shapes stepped sandstone caps, side ridges and glacial basins above the riverbanks. Older coastal and desert-only worlds retain their original elevations.

| Sandstone country | Alpine water |
| --- | --- |
| ![A traveler among Joshua trees and desert mesas](https://www.zipfx.net/images/skybox/guide/joshua.jpg) | ![Snow accumulating in sheltered mountain gullies](https://www.zipfx.net/images/skybox/guide/icefields.jpg) |

A short runoff pass on each terrain mesh traces drainage paths and loose rock deposits. The renderer projects rock texture from three directions, shades hollows at the foot of cliffs and varies snow cover by slope, altitude and shelter. These surface details are visual. The server and client use the same underlying heights for walking and placing objects.

| The high divide | A storm in the badlands |
| --- | --- |
| ![A traveler crossing a snow slope below a rocky ridge](https://www.zipfx.net/images/skybox/guide/divide.jpg) | ![Storm clouds above the desert](https://www.zipfx.net/images/skybox/guide/stormheads.jpg) |

In cold uplands, long ridges branch into shorter spurs. The terrain generator follows the slope downhill to cut narrower gullies. Wind-exposed rock shows through the snow and mist gathers in valleys.

On weathered worlds, water seeps along joints in two layers of rock. Repeated freezing weakens the bonds between neighboring slabs. A group breaks away when it loses its last connection to solid bedrock. This changes the ground you walk and build on. The result stays fixed for each seed, so a passing storm never changes the footing under a building.

The [flashlight](https://www.zipfx.net/images/skybox/guide/torch-first.jpg) and backpack are visible to nearby players. On dry ground use [`/sit`](https://www.zipfx.net/images/skybox/guide/sit.jpg), [`/kneel`](https://www.zipfx.net/images/skybox/guide/kneel.jpg) or [`/sleep`](https://www.zipfx.net/images/skybox/guide/sleep.jpg). The explorer rolls onto her side and closes her eyes to sleep. Movement brings her back to her feet.

The explorer leans into slopes and changes stride while running or stepping sideways. See the [mountain pass](https://www.zipfx.net/images/skybox/guide/cirque.jpg), [sandstone cliffs](https://www.zipfx.net/images/skybox/guide/spires.jpg) and [alpine shoreline](https://www.zipfx.net/images/skybox/guide/moraine.jpg).

## Groves and coastal details

Visit **Meadow** and turn inland for gold and copper oaks, red wildflowers and tall grasses. **Pines** mixes white-barked aspens with evergreens. **Islands** has low green canopies, palms and ferns. Visit **Cove** to explore the shoreline. Turn back toward the dry hills to see branching Joshua trees with pale flower spikes.

Mesquite, umbrella thorn, pandanus, fan palm, weeping cedar, Scots pine, larch, birch, cottonwood and red maple grow in different climates. Look for barrel cactus and ocotillo in dry areas, gentian, paintbrush, lupine and black-eyed Susan in open country, lily of the valley and red trillium in woods, and heliconia and spider lily in warmer areas. Ten new stone profiles range from flat slate to steep basalt. A cached overhead view softens the light below a canopy or roof.

Tree shapes and leaf colors follow the world seed and climate. The client generates the foliage texture at startup, models curved branches and individual sprays up close, and simplifies distant crowns. Plant colors are fixed for each location. Plants are decorative. Boulders support your weight. The new scenery can appear beside or through existing builds.

## Host a planet

Start `SkyboxServer.exe`. Remote players can use a fresh package or a copy of `Skybox.exe` with `engine/assets`, `engine/audio`, `engine/shaders` and `engine/LICENSE`. Keep your server settings and saves private. In the connection screen enter the server's IPv4 address or hostname, optionally followed by the TCP port. For example, use `127.0.0.1:25565` for a local server. You can also pass an address directly to `Skybox.exe`.

Use the 0.22.3 client and server together for solar system travel. The server still uses protocol 14, but older clients cannot join a home with **All Biomes** off. They also prevent an admin from switching to that mode while connected.

**Placement streaming.** The server keeps the world save and streams nearby placements to each player. A landing starts with up to 128 of the closest pieces within 48 metres. More objects arrive in batches, with a longer view for large buildings and towers. Moving away drops distant placements. The client builds terrain from the seed, fetches models as needed and stores reusable artwork in the world's cache. Opening the backpack requests previews. Opening the map requests a coarse summary of dense builds.

A world currently holds up to 16,384 placed objects. Clients receive pack descriptions, terrain strokes and any earlier individual plant removals at join. Large builds, uncached models and the host's upload connection all affect how quickly scenery appears.

New servers listen on all IPv4 interfaces (`bind: 0.0.0.0`, TCP port `25565`). Omitting `bind` uses the same default. For local-only play, set `bind: 127.0.0.1` in `world.yaml` before starting the server. Everyone joining a new server can change world settings, regenerate the planet and manage other admins. All players can edit shared structures. Only let people you trust connect.

### Server console

The server opens a Windows command window. Closing that window leaves the server running in the system tray. Left-click the tray icon to open it again. Right-click for **Open console**, **Restart** or **Quit**. The window runs in a second instance of the same executable. Only the host process runs the world. Type `help` for commands, `status` or `players` for the world and player list, and `hide` to minimize the window. Use `clock pause` or `clock resume` to control the sun from the host console. Use `restart` to save, reload the server and let clients reconnect. Use `quit` to save and shut down. For unattended operation use `SkyboxServer.exe --headless`. A blank name defaults to Skybox in headless mode.

The server records timestamps in local time for joins, departures, world chat, environment changes, asset loads and restarts. It appends to `engine/logs/YYYY-MM-DD.log`. Keep the logs private.

### Admins and World settings

**Everyone starts as an admin on a new server**, including guests. Use the server console or in-game chat to run `/admin unset Chris`, `/admin set Chris` or `/admin list`. Changes apply immediately across all worlds and persist in `admins.yaml`. If you revoke your own access, the server console can restore it.

The default file contains `non_admins: []`. Running `/admin unset Chris` adds Chris to this list. Exclusions ignore capitalization. For a guest, use the displayed label, such as `Guest_1`. That label can be reassigned after disconnecting. Skybox does not verify identities, so someone can join under a different name. Use this mode with trusted players.

**Upgrading a server** keeps any existing `admins:` list. Only the exact named players in that list have admin rights. To switch to the new default, back up `admins.yaml` and replace its contents with `non_admins: []`. To restrict a new server, replace the contents with `admins: [Chris]` or your own list of usernames. Use one list at a time. The server checks the file every second.

Open **Esc → World settings** on desktop or **B → World settings** in VR. You can also reach the panel from **Settings → General**.

**Visit another world.** Open the **Solar System** tab to see each destination’s size and terrain. Choose **Travel** to move just your character. Other players can keep building where they are. Each solid world remembers its own structures, terrain edits, map pins and player positions. Players with teleport access can type `/orbit` in chat to list destinations, `/orbit 1` to visit the companion or `/orbit 0` to go home.

**Explore with the camera.** Desktop admins can press **Y** to enter slew mode. Aim with the mouse, move with **WASD**, rise with **Space**, descend with **Ctrl** and boost with **Shift**. The camera speeds up with altitude. The hotbar stays hidden. Press **Enter** to chat, **/** to start a command or **Esc** to open the menu. In space, use **Q** and **E** to roll. Fly toward another solid world and press **M** to inspect its map. Aim at dry ground within 500 ft (152 m) and left-click when the teleport icon appears to bring your character there. Press **Y** again to return to your character without moving them.

**Watch your altitude near the gas giant.** Every system has one. You can fly through the rings, but there’s no ground to land on. Going too deep into its clouds respawns you at home. On desktop, **Descend** starts the dive automatically.

Type **/fly** to toggle character flight. Use **WASD** to fly, **Space** to rise and **Shift** to descend. Admins can always fly and teleport. To choose your own coordinates, press **M**, click an unmarked spot, then click **Teleport** next to the pointer. Dragging still pans. The server chooses a landing above the ground or at the sea surface.

Each solid world starts with a shared **Spawn**. Click the house or its label to travel to the planet shown on the map. In chat, `/tp spawn` always uses your character’s current planet. Admins can move that planet’s marker for everyone with **Set spawn** on the **World** tab or `/setspawn` in chat. Returning players keep their saved positions. If the spawn is blocked, the server chooses an open site.

**Teleport access** is open to everyone by default. Type `/admin teleport` in the server console or as an admin in chat to check access. Add `off` to restrict map clicks, Spawn, named destinations, `/go` and `/orbit` to admins. Add `on` to let everyone travel again. Changes apply immediately and persist in `world.yaml` across restarts. Flight is a separate permission.

**The planet list** at the top right of the map switches between Home, its moon or companion and the other solid planets. Gas giants have no landing sites. The server sends live player positions for the planet you are viewing while the map is open, even when nearby avatar rendering is off. Click a blue name to join a player or a green marker to visit a shared destination. To meet someone without opening the map, enter `/tp` followed by their player name in chat.

**Named destinations** are visible to everyone. With teleport access, press **M** and click the **Spawn** house or any named marker to travel immediately. You can also click the name if two pins are close together. An admin can stand at a destination, face the desired direction and type `/set tp Desert Lookout`. The marker appears for connected players and stays with that planet after a restart. Names are case-insensitive and can contain up to 32 characters including spaces. Each solid world can have 32 named destinations plus Spawn. New names cannot duplicate an existing marker on any world in the system or the name of an online player. Spawn is reserved. If a player later joins using an existing marker name, `/tp` prefers the online player. Select the marker on its map to reach the place. If an older save has duplicate markers, the command checks your current world first. The map lets you pick the exact destination.

**Time and weather.** Drag the time slider or choose a preset to set the hour at your character’s location. This updates the clock across the whole system. Weather changes stay local to your world. The seed and biomes determine which weather buttons are available. Airless worlds only allow **Clear**. On a world with automatic weather, **Clear** opens a local break in the clouds. **Rain** and **Storm** create moving cloud banks up to 1.8 km in radius. All three fade over five minutes of real time.

**Switch systems for everyone.** Everyone must be home before the switch. Ask players on other worlds to use `/orbit 0` and wait for travel to finish. On the **World** tab, enter a **Seed** or use **Random**, then drag **Radius** between 0.5 and 637.813 km. **Default** restores the 45 km radius. Leave **All Biomes** checked for the full home biome set. Uncheck it to let the seed choose two to eight habitats or a cratered, airless home.

Choose **Regenerate**, check the seed, radius and biome setting, then confirm **Switch planet**. The server saves everyone’s position, moves all connected players to the selected home and writes the settings to `world.yaml`. Restore those three values to revisit a previous system with its buildings, terrain edits, spawn and positions intact. Renaming the world moves the whole server folder, including earlier saves. An existing destination folder is never overwritten.

| World settings | Spawn | Map teleport |
| --- | --- | --- |
| ![World controls for time, weather and seed](https://www.zipfx.net/images/skybox/guide/admin-world.jpg) | ![A house marks the shared spawn](https://www.zipfx.net/images/skybox/guide/map-spawn.jpg) | ![Teleport beside the selected location](https://www.zipfx.net/images/skybox/guide/map-teleport.jpg) |

### World settings

The server reloads `allow_flight` and `allow_teleport` every second. Set either to `true` to enable that ability for everyone. Revoking flight returns affected players to normal movement. Stop the server before changing other fields in `world.yaml`. It accepts a flat YAML mapping of scalar values with optional comments. Keep seed, radius, port, bind address, capacity and movement speeds. Nested structures, aliases and lists are unsupported.

| Key | Default | Meaning |
| --- | --- | --- |
| world_name | empty | First-launch prompt. Use up to 32 letters, numbers, spaces, underscores or hyphens. |
| seed | 3081991 | 32-bit unsigned terrain seed |
| radius_m | 45000 | Radius in metres from 500 to 637,813 for new systems. Older larger saves remain readable. |
| all_biomes | true | Allow the full set of home biomes. False uses a separate save with seed-selected terrain and weather. Omitted keys default to true. |
| port | 25565 | TCP port |
| bind | 0.0.0.0 | IPv4 listen address |
| max_players | 16 | Simultaneous connections, up to 64 |
| walk_mps | 4.4 | Walk speed in metres per second |
| sprint_mps | 6.4 | Sprint speed in metres per second |
| ocean | true | Generate the coastal world. False or a missing key restores 0.1 desert terrain and its save. |
| climate | true | Use latitude, rainfall and elevation for new ocean worlds. Missing keys in old configurations default to false. |
| basin | true | Enable rolling lowlands, slope-dependent erosion, wind-shaped dunes and desert plant communities on new climate worlds. Defaults to false when omitted. |
| weathered | true | Add fractured rock, natural arches and undercut towers on new worlds with `ocean`, `climate` and `basin` enabled. Defaults to false when omitted. |
| day_minutes | 45 | Real minutes per day. Zero starts with a fixed sun. Setting the time in World settings starts a running day at the configured length, or 45 minutes if zero. |
| start_hour | 6.75 | Prime meridian hour at server start, from 0 to 24 |
| weather | 0 | 0 local weather, 1 clear, 2 rain, 3 thunderstorm, 4 fog, 5 blowing dust |
| avatars | true | Share nearby travelers within 180 metres |
| allow_flight | false | Let all players fly |
| allow_teleport | true | Allow everyone to travel between worlds and teleport to players, map coordinates, Spawn, named markers and landmarks. Set to false for admins only. |

Each combination of seed, radius and terrain mode uses its own files in `worlds/<world name>/data`. Object edits go to `.owb` before broadcast. Keep the matching `.terrain` file with the object save to preserve shaped ground and the objects it supports. Optional `COLORS` and `STRETCH` sections store paint and dimensions. The optional `CLEARED` section preserves older individual plant removals. New clearings use one circular mask per brush application in `.terrain`. Earlier saves load at the original size. Player positions, the spawn point and any legacy landmarks are stored in `.places`. Back up the folder with the YAML settings and assets.

With **All Biomes** on, your home keeps the original save filenames. Turning it off adds the `regional-` prefix. Other worlds include `system-<seed>-<home radius>-body-<number>` in their filenames. Keep the entire `data` directory together when transferring a system.

Weathered worlds up to 500 km in radius use the `-relief3` suffix. Larger weathered worlds use `-ranges3` for new saves. With `basin` enabled and `weathered` off, new climate worlds use `-relief2`. With `basin` off they use `-climate`. The server checks for existing saves before applying these settings, including when switching back to an earlier seed. Older `-relief`, `-basin`, `-continents` and `-coast` saves retain their original terrain. A 0.1 YAML remains compatible.

## Blocks pack

`assets/Blocks.skypack` supplies the four structural materials, lamp and pot. Move this one file out of `assets` to remove those tools. Saved structures remain, and independent packs such as the TV and table stay usable. Restore the file to bring the tools back.

Open the pack as a ZIP to edit its contents. Repack with `asset.json` at the root. The server scans the folder once per second.

- `blocks.yaml` controls size, reach, cooldown, limits, tile color, removal and finishes.
- `ui.xml` defines the concrete tool labels. `model.obj` supplies the pot mesh.
- `script.py` defines interaction rules using the same restricted syntax as other packs. The server validates placement distance and collisions.

## Portable folders and upgrades

The executables share `engine`. Each hosted or visited world has its own directory under `worlds`. Hosts install packs once in `assets` and can use them on all their planets.

```text
Skybox.exe
SkyboxServer.exe
world.yaml
admins.yaml
assets/
    Blocks.skypack
    CRT-TV.skypack
    Lit-Table.skypack
    Fired-Brick.skypack
    Rustic-Bench.skypack
    Bridge-Planks.skypack
    Bridge-Rail.skypack
    Bridge-Post.skypack
    4X8-Beam.skypack
    Yucca.skypack
    Rabbits.skypack
    Songbirds.skypack
    Deer.skypack
    ... additional materials, timbers and foliage
engine/
    assets/     Skybox artwork and guide images
    audio/      sound effects
    shaders/    OpenGL shaders
    logs/       daily server logs, created on first run
    runtime/    embedded Python
worlds/
    <world name>/
        data/   server saves and object IDs
        cache/  downloaded models, media and icons
```

Stop both applications and keep a backup before upgrading. Extract the new build into a fresh folder.

- From 0.22.0, 0.21.0 or 0.20.0, copy your complete `worlds` folder, `world.yaml`, `admins.yaml` and custom packs into the fresh install. Keep `data/asset-ids.json` with the saves for each world. If `all_biomes` is missing, the server defaults to `true` and looks for your existing home. To roll back, restore your backup.
- From 0.19.0, use both new programs with the new `engine` and bundled `assets`. Copy your own worlds, YAML settings and custom packs from the backup. Preserve each world’s `data/asset-ids.json` alongside its saves. To go back, restore the backup you made before using Clear or opening loft doors.
- From 0.18.0, keep the new executables and `engine` folder together. Bring over your world folders, custom packs and YAML files. Your old `world.yaml` leaves weathering off for fresh seeds. To enable it, add `weathered: true` alongside `ocean: true`, `climate: true` and `basin: true`. Keep the original save filenames.
- From 0.14.1 or earlier, copy your `engine/profile*.txt` files into the new `engine` folder once to bring over existing settings. Starting with 0.14.2, saving a profile also updates the Windows copy for future upgrades.

- From 0.9.0, update the server and all clients together so they can handle overturned cars. Keep the new engine and bundled packs. Copy your own worlds, profiles, custom packs and YAML files from the backup.
- From 0.8.0, update both executables and `engine/shaders` together. Keep the existing `worlds`, packs, profiles and YAML files. Make a backup before upgrading.
- From 0.7.0, update the server and all clients together. Keep the new bundled packs and copy your settings, custom packs, profiles and saved worlds into the fresh folder. Keep any existing Manhattan or Venice save separate from the two included examples. To host the city instead of your previous planet, set `world_name: "Manhattan"` in `world.yaml` with the default seed and radius.
- From 0.6.0 or 0.5.0, update the server and all clients together. Use the new bundled packs to get the revised models. Keep your own world folders, settings, profiles and custom packs. If you already have a world called Venice, keep it separate from the example. Never merge the two data folders.
- From 0.4.0, update both the client and server. Copy your settings, profiles, `worlds` and custom packs to the new folder. Keep the new `CRT-TV.skypack` for the static screen and the 54 included foliage packs in `assets` to make them available in the backpack.
- From 0.3.0, copy `world.yaml`, `admins.yaml`, `world/data`, profiles and custom assets. Merge any edits to the old standalone `blocks.yaml` into the file inside `assets/Blocks.skypack`.
- From 0.2.6 or 0.2.7, use `Server/world/data` and `Client/world/profile.txt` as the source. For earlier versions use `Server/data` and `Client/profile.txt`. Copy the world and admin settings from the server folder.
- Preserve both YAML files, `assets`, `worlds`, profiles, photos and logs. A first launch with a blank world name copies older `world/data` saves into the named world. Keep the originals until you have verified the result. Rename older custom asset archives to use `.skypack`. The client can recreate its cache.

Existing structures retain their coordinates and colors. If terrain changed between versions, you may need to adjust individual objects.

## Build and test

Use Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake 3.21 or later. From PowerShell in the repository, run the build script.

```powershell
.\build.ps1
```

A clean source build uses the procedural timber cabin and rabbit. The Windows release also includes adaptations of [Ali-Nasiri’s cabin](https://www.cgtrader.com/free-3d-models/exterior/house/wooden-cabin-in-forest) and [pixelcgstudio2025’s rabbit](https://www.cgtrader.com/free-3d-models/animal/mammal/realistic-rabbit-3d-model-wildlife-game-asset). These artists’ works are excluded from the MIT license. See [artwork credits](ARTWORK.txt). To build with your own licensed copies, run `tools/import_cabin.py` with the GLB and `tools/rabbit.py` with Blender as documented in those scripts before configuring CMake. The optional models and coat are compiled into the client. The server packs remain editable.

The build downloads the [official Python 3.14.11 embeddable distribution](https://www.python.org/downloads/release/python-31411/) and checks its SHA-256. The cached ZIP in `build` enables subsequent builds offline. MSVC links the C++ runtime statically. The server runtime includes the Python license.

The script runs CTest and stages the portable build in `dist/Skybox-0.22.3`. An existing `world.yaml` tells the script to leave both settings and installed packs intact. Use `.\build.ps1 -Destination .\dist-fresh` for a clean package with the example files. Close running applications before rebuilding their folders.

The build packs `server/assets` and runs `tools/venice.py`, `tools/manhattan.py`, `tools/starters.py`, `tools/brutalist.py`, `tools/entertainment.py` and `tools/salvage.py` to package the meshes with their previews. To render the three furnished builds with all 43 starter items, run `build/python/python.exe tools/starters.py dist/Skybox-0.22.3 --catalog`. The output goes to `build/starters`. To reproduce the example from the same placements, run `build/python/python.exe tools/canal.py dist/Skybox-0.22.3 --catalog`. This writes a normal editable save to `build/canal/data` and renders the views and item previews alongside it. The optional example is in `examples/venice/data`. For the city, run `build/python/python.exe tools/manhattan.py dist/Skybox-0.22.3 --views 22 --catalog`. The output goes to `build/manhattan`. The optional city is in `examples/manhattan/data`. To build a single editable tour with Chalet, Desert Lookout, Villa and Manhattan, run `build/python/python.exe tools/starters.py dist/Skybox-0.22.3 --tour` with a freshly built package. Run `build/python/python.exe tests/teleports.py dist/Skybox-0.22.3 build/tour` to visit the four markers and Spawn as a guest. The save is in `build/tour/data` and the screenshots are in `build/tour/probe`. Use a new world folder with seed `3081991`, radius `45000` and ocean enabled. The tour was lit for `start_hour: 7.8`, `day_minutes: 0` and `weather: 1`.

Run `build/python/python.exe tools/foliage_masks.py` to preview the 24 bundled cutouts as text. Add a destination such as `build/masks` to generate fresh `distant.mask` files in species folders there. Run `build/python/python.exe tests/pack_masks.py` to check the source packs and mask reader offline.

These optional checks use temporary local servers and hidden OpenGL windows.

```powershell
$package = ".\dist\Skybox-0.22.3"
$python = ".\build\python\python.exe"
& $python tests\integration.py $package --graphics
& $python tests\terrain.py $package
& $python tests\landscape.py $package
& $python tests\assets.py $package
& $python tests\canoe.py $package
& $python tests\inset.py $package
& $python tests\driving.py $package
& $python tests\trail_4x4.py $package
& $python tests\seats.py $package
& $python tests\shore.py $package
& $python tests\coasting.py $package
& $python tests\regions.py $package
& $python tests\regional_link.py $package
& $python tests\manhattan.py $package
# After rendering the city catalog
& $python tests\city_drive.py $package build\manhattan
& $python tests\water.py $package
& $python tests\venice.py $package
& $python tests\foliage.py $package
& $python tests\world_admin.py $package
& $python tests\orbit.py $package
& $python tests\system_travel.py $package
& $python tests\system_travel.py $package --graphics
& $python tests\basin_server.py $package
& $python tests\basin_gallery.py $package
& $python tests\teleports.py $package
& $python tests\console.py $package
& $python tests\two_windows.py $package
& $python tests\ten_clients.py $package
& $python tests\gallery.py $package
```

The water test swims away from the sample pier, dives, resurfaces and jumps back onto the dock. The integration test exercises player movement, inventory, building, multiplayer, shared saves and live pack downloads. The remaining tests check object updates, concurrent profiles, ten moving clients and a fixed set of screenshots. The traffic test measures the simulation separately from visual downloads.

### Terrain comparisons

Run `tests/basin_gallery.py` with the installed package directory. Use `--seed 97102` to change the planet. It saves the generated lookout and a viewpoint within the dune field in a fresh subfolder of `build/basin-lab`. The optional `--reference` flag uses fixed landmark positions for the offline composition study. Normal play uses generated sites. Both use the same terrain sampler and renderer.

## Source layout

- `src/world.*` defines planet sampling, tangent frames, spawning, motion, collision and ray casting. Sharing this code allows the client to predict movement at 60 simulation steps per second. The server validates inputs, simulates movement and acknowledges poses.
- `src/net.*` implements a small versioned TCP protocol with bounded buffers. `src/server/` owns the authoritative world, saves and Python bridge.
- `src/client/` contains the Win32 window, raw mouse input, inventory, equipment, map, editing controls, XAudio2 playback, OpenGL loader, background terrain meshing and GLSL shaders. The renderer draws concentric terrain rings, shadow maps, a procedural sunset sky and contact shading.
- `server/` contains default settings, the Python host and starter packs. `tests/` contains the unit and integration checks.

The connection screen and this guide share the [Skybox wordmark](https://www.zipfx.net/images/skybox/wordmark.webp). The Windows build includes it in `engine/assets`.

The furniture exporter in `tools/furniture.py` runs offline in Blender. `tools/icons.ps1` rebuilds the Windows icon resources. Neither is required to run the game.

The client draws swimmers and canoes at the moving waterline. Movement and saved boat positions use mean sea level. The clock restarts when the server restarts. A Linux port remains future work.

<p align="center">
  <a href="https://github.com/ChrisToumanian/Skybox"><img src="https://www.zipfx.net/images/skybox/wordmark.webp" alt="Skybox on GitHub" width="110"></a>
</p>
