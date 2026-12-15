# Ashline

A C++20 voxel sandbox prototype for solo play and small trusted LAN experiments. See [the development prompt](PROMPT.md) and [architecture decisions](DESIGN.md).

![World selection](screenshots/title.png)

## Build

Use CMake 3.20+, a C++20 compiler, SQLite3 development files, SDL3, libsndfile and desktop OpenGL with a compatibility context. Python 3 enables integration tests. On Arch Linux install with `sudo pacman -S --needed base-devel cmake sqlite sdl3 libsndfile libglvnd python`. On distributions shipping SDL3 development packages use the equivalent packages, such as `build-essential cmake libsqlite3-dev libsdl3-dev libsndfile1-dev libgl-dev python3` on recent Debian releases.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/ashline
```

For a headless build add `-DCLIENT=OFF` to configure. For Windows use Visual Studio 2022 with Desktop C++, CMake and vcpkg. Install `vcpkg install sdl3:x64-windows sqlite3:x64-windows libsndfile:x64-windows`, configure with `cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake` adjusting the path, then `cmake --build build --config Release`. Run `build\Release\ashline.exe`. Windows remains untested.

## Start here

Launch `./build/ashline` and use Up, Down and Enter to pick a world. The five presets keep separate databases. Direct launch still works with a database name or a preset flag.

### Cinderbridge

Choose **Custom Maps → Cinderbridge** on the title screen. The build places Cinderbridge in `bundled-maps/` beside the executable. Keep that folder with the game if you move it. Your own maps still load from `maps/` in the launch directory. Each playthrough starts in a fresh save. Return to it through **My Worlds**.

You start just south of the clock tower. The restored district includes eight multi-storey buildings, a bridge across the western avenue, and a workshop with a bench, forge and scrap crate. Leave the district to the north to reach the burnt forest. Look for a downed airship near X 28, Z 2257.

![Cinderbridge square](screenshots/cinderbridge.png)
![Burnt forest north of the city](screenshots/cinderbridge-forest.png)

### City Wardens

In solo play, three kinds of Wardens patrol city streets, including Cinderbridge. Each has **240 HP**. Their lights turn red when they spot you in Survival. They follow you on level ground while you stay within 16 blocks. Cover interrupts their energy pulses, but they can walk around obstacles. Leaving their radius sends them back to patrol. They ignore Creative players.

- **Patrol** Wardens focus on players on foot.
- **Arc** Wardens have violet fins and can damage an occupied tank.
- **Brute** Wardens have broad, amber-striped shoulders. They move more slowly and deal twice as much armor damage as Arc Wardens.

Both Arc and Brute Wardens can destroy your tank. Parked tanks and wrecks still block movement. Losing player health triggers a [metallic damage sound](robot-damage.mp3).

Look at a Warden to see its health. Once it falls, move close, look down at the glowing wreck and press **E** to recover **3 Scrap Metal** and **1 Electronic Parts**. Both resources appear under **Mining** in your inventory. Electronic Parts can go into crates or onto belts. They have no crafting recipe yet.

Wrecks and salvage status survive save reloads. After three minutes of game time, the wreck expires and a replacement can appear on the street.

![Arc, Patrol and Brute Wardens in a ruined city](screenshots/warden.png)

### Creative movement

Open **Esc → Settings → Creative Speed**. Drag the slider or use the left and right arrows to adjust walking, sprinting and flight from **0.25× to 5.00×** in 0.05× steps. The default is **1.00×**. Your preference saves automatically across worlds. Survival and airships keep their normal speeds.

### Mining and torches

Hold **left-click** on a block in Survival. The bar above the crosshair fills as you work. Releasing the button, aiming at another block or switching mining tools resets progress. Creative breaks blocks instantly.

Pick up loose stones and sticks to get started. At a crafting bench, open **Mining** for pickaxes, hatchets and torches. Both swords are in **Tools**. Drag a crafted item to the hotbar to equip it.

| Item | Stone recipe | Iron recipe |
|---|---|---|
| Pickaxe | 3 rock + 2 sticks | 3 ingots + 2 sticks |
| Hatchet | 2 rock + 2 sticks | 2 ingots + 2 sticks |
| Sword | 2 rock + 1 stick | 3 iron ore |

Pickaxes speed up stone, ore and machinery. Hatchets speed up wood. Matching stone tools take a third of the usual time and iron tools take a sixth. Smelt iron ore in a forge to get ingots.

A torch costs **1 stick + 1 coal**. Carry a crafted torch for light or **right-click** to place one. You can also build one directly from the materials. Torches need no power or extra fuel. Up to four nearby light sources, including campfires and your held torch, illuminate the scene at once.

![Mining recipes](screenshots/mining.png)
![Iron pickaxe and torchlight](screenshots/torchlight.png)

### Airship wrecks and scrap metal

In new worlds (terrain version 12), rare crashed airships appear in the burnt forests around ruined cities. Look for a broken tail fin, faded red canvas bands and exposed metal ribs. The debris field extends beyond the hull. Older saves keep their original terrain.

Left-click loose scrap to collect it. Hold left-click on wreck panels and grating to salvage one scrap per block. A pickaxe speeds up the work. You can also recover canvas and wood.

Open **Mining** in the inventory and drag **Scrap Metal** to your hotbar. Select it and **right-click** to spend one scrap and restore up to 20 health. At full health you keep the scrap. Build a riveted hull panel for two scrap or steel grating for one, either at the bench or directly from the hotbar. Dismantling your own panels returns the building block.

![A downed airship in the burnt forest](screenshots/wreck.png)

### Front equipment

The **Front** tab at the crafting bench contains the Spark Pistol, Storm Carbine, AK-47 and Gun Turret. These items use airship scrap. The turret is a manually controlled station. Place its crafted kit with right-click, press **E** to enter or exit, and move to leave. Dismantling it returns the kit.

![Storm Carbine and Gun Turret](screenshots/front-gear.png)

Tank shells destroy blocks within a two-block radius, leaving a permanent crater. Other shots leave cosmetic holes or scorch marks. The last 384 marks stay visible until you change the affected blocks or end the session. Mining still removes blocks.

![Impact marks on wood and concrete](screenshots/impacts.png)

[Listen to the in-game sound effects](shots-preview.mp3)

### Inventory and hotbar

The three lines above the hotbar show health in red, hunger in amber and thirst in blue. Longer lines mean more health, food and water.

**1–9** select the first nine slots. **0** selects the tenth. The default bar starts with seven building materials, then the knife, spear and rifle.

Open **I** or **Tab** to change the bar. Click a category or use **Q / E**. Hover over an item or use the arrow keys, then press its destination number. Drag an item from the inventory onto a hotbar slot, or click the item and then the slot. Drag a shortcut back to the upper grid or the **Pack** tab to clear its slot. Drag between slots to rearrange them. Dropping outside the panel cancels the move. An item already on the bar swaps places with the destination. Replacing a shortcut keeps all your supplies in the pack. **Esc**, **I** or **Tab** returns to play.

Survival and Creative each remember one layout across worlds on this computer. **Tools** includes wiring and hunting gear, plus extra tools in Creative. **Pack** shows materials. **Supplies** holds food, water, seeds and the pump plan. Left-click to use an equipped supply. The other tabs show building plans and their costs.

### Survival crafting

1. Open **I → Camp** and drag **Bench** to the hotbar. Make planks with **C**. Select the bench and right-click a surface with three planks and one rock in your pack.
2. Aim at the bench and press **E** to rest and open crafting. Select a recipe to see how many ingredients you have and how many it needs. Click **Craft** or press **Enter**.
3. Drag the result to the hotbar or press a slot number. In Survival, a tool shortcut showing zero is a recipe you haven't crafted yet. Tools are permanent for that character. Creative has all tools unlocked.
4. The **Tools** tab includes the spear, field knife, stone and iron swords, wiring tool and hunting rifle. The iron sword costs three iron ore. Machine kits stack in the pack. Placing one consumes the kit without charging for materials again. Existing building plans can still be built directly.

### Smelting

Craft **Forge** under **Camp** at the bench for six rock and two planks. Put it on the hotbar and right-click to place it. The primitive forge runs entirely by hand.

- Select iron ore and press **E** on the forge to add one. Select a log or coal and press **E** again for fuel. A log provides four smelts and coal provides eight.
- The forge processes one ore every three seconds while supplied. Press **T** to collect ingots. With no output waiting, **T** returns unprocessed ore.
- With the input and output empty, **Q** spends two ingots to upgrade the forge in place. Remaining heat is lost. The **Power Forge** is the existing electric furnace and supports belts, power grids and wiring. Existing furnaces stay powered models.

### First circuit

Launch **Relay Yard** with `./build/ashline --relay`. The first visit creates `relay.db` in Creative with a working two-switch AND circuit. Wiring mode starts open.

![Relay yard](screenshots/relay.png)

1. Aim at either orange switch and tap **E**. Within one second the lamp should go dark. **AND** requires both connected inputs to be high.
2. Leave one switch on. Aim at the gate in the middle and tap **Q** to change AND to OR. The lamp should light again. Q cycles AND, OR and NOT. NOT is high when all connected inputs are low.
3. Right-click the lamp to remove its incoming wire. Left-click the gate to select its cyan **OUT**, then left-click the lamp to connect its amber **IN**. Aim at the whole device. The cursor snaps to the right socket.
4. Assign **Wiring** from **Tools** to a slot. Select that slot to wire devices and another to leave wiring mode. Right-click cancels a pending lead. With no pending lead it removes the last input from the aimed device. **I** opens inventory. Choose **Power** for a lamp, switches, gates and sequencers.

The bright green trace and travelling pulse indicate a high signal. Brown is low. Wires are free. Stand within nine blocks of each device. Connections span up to 16 blocks and can cross terrain. Each gate has two separate input terminals marked **A** and **B**. Aim down at a specific top socket to connect or remove its wire. Clicking the center chooses an available input automatically. Removing A leaves B in place. Other receivers accept one. Outputs can feed multiple receivers. Duplicate leads and cycles are rejected. An unwired gate falls back to the original face-adjacent controls.

Logic wires carry a control signal. The indicator lamp needs only the signal. Generators, drills, belts, presses and furnaces accept an enable signal but still require their usual fuel or electrical supply. A low input disconnects that device from its grid. Physical cables still carry electricity. **Q** selects a sequencer step and **E** flips it once wiring mode is closed. Changes apply on the next one-second factory update. Dismantling a source removes its wires. The latest wiring layout persists.

### River Valley

Choose **River Valley** or run `./build/ashline --river` for a separate exploration world. It starts in Creative above a winding river. Land before pressing F2 to enter Survival. In water, hold Space to surface or left Ctrl to dive.

![Storm near the river](screenshots/rain.png)

The world clock drives rain, fog, lightning and delayed thunder. **F3** reduces weather effects and turns off flashes. Roofs muffle rain. Deer and circling birds follow predetermined routes. The water surface follows generated river valleys and wider lake basins. It does not spread into newly dug channels.

On the Build inventory page, stack two door panels for a walk-through opening. E operates the whole stack. It will not close on a player. Window panels admit light visually. Use E on a bench to refill stamina and open Survival crafting. Q rotates individual panels or furniture.

## Sky and wildlife

A full day lasts 20 minutes of simulation. Look north around midnight for the moon. Cloud layers move across the sky and three weather fronts pass each day. The HUD shows local time and weather.

![Moon over the valley](screenshots/moon.png)

After crafting the spear in Survival, select it from the hotbar (default **9**). Left-click to thrust at wildlife within five blocks. Use the knife to harvest. **F7** cycles through first person, the rear view and a close-up of your face. Mouse actions pause in the front view. Press **F7** again to return to first person.

Select the hunting rifle from the hotbar (default **0**). Left-click once per shot. Within 32 blocks, a shot hunts wildlife or leaves a small hole and sparks on the surface. The rifle has a 1.2-second cooldown and uses no ammo. The field knife starts in slot **8**. Approach a deer and follow the hunt prompt. Aim lower at fallen wildlife and left-click to harvest once. Deer yield three meat and birds yield one. Animals return after three minutes of simulation. **I** shows meat and meals. **Y** cooks one meat using one log, free of fuel in Creative. **U** eats a meal for up to 48 food when hungry.

![Deer in the woods](screenshots/stag.png)

## Atlas and biomes

Choose **Atlas** or launch `./build/ashline --atlas` for a new Creative exploration save in `atlas.db`. Press F4 at the starting point to take the helm. Every newly created world uses the new terrain generator. Earlier saves retain their existing landscapes. Update the client and server together.

The HUD identifies the current biome. Explore from the forest near X 0, Z 0 in these directions.

| Direction | X | Z | Landscape |
|---|---:|---:|---|
| North | 0 | -160 | Snowfields, frosted pines and snowfall during wet weather |
| East | 160 | 0 | Sandy dunes and mesas |
| West | -160 | 0 | Steep ridges, exposed rock and snowy peaks |
| South | 0 | 160 | Rolling meadows with scattered trees |
| Northwest | -160 | -160 | Sequoia Grove with giant redwoods, scattered boulders and vine-covered ruins |
| Southeast | 160 | 160 | Wildflower Vale with rolling hills and patches of colorful flowers |

Both diagonal destinations appear in worlds created with terrain version 6. In Sequoia Grove, harvest redwood from the giant trunks and press **C** with redwood selected to make four planks per block. Look for mossy stone around the ruined courtyards. Both redwood and mossy stone are available in the Build tab.

![Giant sequoias](screenshots/sequoia.png)
![Vine-covered courtyard](screenshots/grove.png)
![Wildflower Vale](screenshots/flowers.png)

Beyond these starter regions the world seed determines the biome layout. Snow is a surface finish. Mining still yields the underlying material.

![Northern snowfields](screenshots/snow.png)

## Player-controlled airships

Two airships start near X 0, Z -8 and X -42, Z -19. Press **H** to see current coordinates. Stand outdoors within 14 horizontal blocks of the cabin center and press **F4** to board. Each ship has one pilot seat. In multiplayer the server assigns the seat to the first successful boarding request.

- **F1** switches between the cockpit and a third-person chase camera. Mouse movement orbits the ship in chase view.
- **W / S** move forward or reverse. **A / D** steer.
- **Space / Left Ctrl** raise or lower the ship between altitude 32 and 60.
- The mouse turns your view independently. The cockpit displays heading, view bearing and position.
- **F4** lowers you to the surface. Leaving the helm or disconnecting parks the ship and releases the seat. Returning players start on the surface. Ship positions and headings persist.

![Third-person airship view](screenshots/chase.png)

![Airship cockpit](screenshots/helm.png)

Choose **Sky Front** or run `./build/ashline --front` for a solo Creative save in **front.db**. Only this scenario enables the pilot's **F6** terrain event. It leaves a temporary scorch mark. There are no automatic flyovers or drops.

![Sky Front](screenshots/airship.png)

Creative includes two fictional terrain effects, Comet and Ember. Assign either from **Tools**. Left-click terrain for a delayed impact. Select a material slot to return to building. Impact marks last for the session. These effects do not damage players.

## Creative lab

Run `./build/ashline --lab` to start in flight above a renewable-powered production line. This command uses a separate `lab.db` and resumes it on subsequent runs. Survival and workshop saves are separate. **World edits are permanent in every mode.** Back up your database before experimenting in an existing world.

![Creative engineering lab](screenshots/lab.png)

- **F2** toggles Creative and Survival. In Creative, Space ascends, left Ctrl descends, Shift accelerates and collision stays on. Survival needs pause. Building, planting and loading inputs are free. Dismantling in Creative deletes contents. Land before returning to Survival because normal gravity and fall damage resume. Players retain their inventory and world changes.
- Assign Pulse, Nova and Blast Orb from **Tools** in Creative. Left-click affects scenery. Switch to a block slot to build. These arcade effects leave cosmetic marks and preserve machines, stored items and supports. They do not target characters.
- Open **Power** in the inventory and assign a plan to a slot. Right-click to build.
- **J** mutes generated effects. **M** mutes music. **N** advances the playlist. The game synthesizes stereo wind, machine and water ambience, material-dependent footsteps, building impacts, menu cues and arcade sounds. [Listen to the effects preview](effects-preview.mp3).
- Dedicated servers default to Survival. Run `./build/ash-server lab-server.db 4177 73 --creative` to allow **every connected player** to toggle Creative. Only enable this in a trusted sandbox. Use matching client and server versions. Creative permissions are enforced by the server.

![Utility plans](screenshots/power.png)

### Utilities and building

Solar panels need clear sky and provide up to ten energy units per second during daylight. Wind turbines need clear sky and provide two to eight units as wind varies. Grids use renewables before burning fuel. Power is routed through connected equipment. A switch in the only path between a supply and load controls that branch. Press **E** to change its state.

Place a logic gate between two cables and one or more switches or sequencers against its other faces. **Q** cycles AND (all inputs high), OR (any high), and NOT (no inputs high). With no input all three stay off. A sequencer has four one-second steps. **Q** selects a step and **E** flips its bit. The yellow bar marks the edit cursor and the white square marks playback. Both switches and sequencers can bridge electricity directly, so keep alternate paths clear.

Place pipe cells face-to-face between a blue pump and a tank. Each connected pump supplies one charge each second. Each tank stores 24. **E** transfers water into the player's flask. Pipes and tanks use a separate water network. The model assumes unlimited groundwater and does not simulate pressure.

Ramps rise in the placement direction. **Q** rotates a ramp. Slabs provide a half-height platform. After support removal, detached clusters of up to 128 connected planks, bricks, ramps and slabs can collapse. Clusters need a direct support below at least one cell. This first pass removes detached cells without simulated debris. Larger structures and machinery are outside this check.

## Try the factory

Run `./build/ashline --workshop` from the project directory. The first launch creates a separate `workshop.db` with a stocked generator, a finite ore pocket, machines and building materials. Later launches resume this world. The normal game still uses `solo.db`. Use the same build on all peers. Back up existing saves before upgrading.

![Operating factory](screenshots/factory.png)

The line runs left to right. Aim at the last crate and press **T** to collect plates. Aim at the generator behind the drill and press **E** to load another log. Remove the cable to disconnect the production line. Replace it using the inventory. The drill stops extracting when nearby deposits run out. **OFF** means no power on the last tick, **GRID** means connected to available power, and **RUN** means work was performed.

### Inventory and controls

![Field inventory](screenshots/inventory.png)

- **I** or **Tab** opens the inventory. Assign a machine plan to a numbered slot. Right-click an empty face to spend the ingredients and build. Escape closes the menu. Survival and machines keep running.
- Assign ingots or plates from **Pack** for storage. Press **E** on a crate to deposit one selected material. A crate holds 64 units of a single material.
- **E** loads one appropriate ingredient into a generator, furnace or press. **T** takes the output stack, or withdraws unused input if output is empty. Shared machines are accessible to everyone.
- **Q** turns a belt clockwise. Its arrow points toward the destination. The initial direction follows your view. Belts pull from behind and push forward on separate ticks. Use a belt between each pair of processing machines. Full destinations stop transfers.
- Left-click a machine to dismantle it and recover its building materials, remaining inputs and output. Stored electrical charge and partly burned logs are lost.

### Build a production line in survival

1. Gather logs, rock and iron ore. Use **C** to make planks. Iron in the hotbar means raw ore.
2. Build a generator and a Power Forge touching on a face. Feed the generator logs and the furnace ore. Take the ingots. Basic factory machines conduct electricity through their six faces. Cable bridges gaps.
3. Build a drill above an ore deposit. It extracts one actual ore cell every three seconds from a 5×5 footprint up to 16 cells deep. It does not generate free material. Use a belt to send ore to the furnace.
4. Route furnace output through another belt to a press. Two ingots make one plate. Add a belt and a crate to collect the result. Build a battery with a plate and two ore.
5. One log supplies 60 energy units. Generators and batteries deliver up to 12 units per second each. Batteries store 120 units. Transferring an item costs one unit per belt step, smelting or pressing costs three, and drilling costs four. Production can continue in unloaded regions while the game or server runs.

### Background music

Place your own audio in [music/](music/) and restart the client. The game streams files in filename order, then repeats. Press **M** to mute and **N** to skip. Use mono or stereo WAV, FLAC, OGG or MP3, subject to installed libsndfile codecs. The client looks for a music folder in the working directory first, then beside the executable or up to two directories above. Audio files stay on your computer. The bundled original track is [After Visiting Hours](music/After%20Visiting%20Hours.ogg). Its C++ synthesis source is in tools/score.cpp.

## Survival and farming

At spawn, look down toward the blue pump on the left and the red berries on the right. Aim at a resource within five blocks to see its action. Wild bushes and pumps also appear around the world.

| Input | Effect |
| --- | --- |
| Shift + movement | Sprint. Rest to recover stamina after sprinting, mining or jumping. |
| E on a blue pump | Drink and refill three flask charges. |
| E on a red bush | Collect three berries and one seed. Leave the plant to regrow. |
| F / R | Eat a berry for 30 food or drink a flask charge for 35 water. |
| G on turf or soil | Spend one seed and one water charge to plant in an empty space above it. |
| P on turf or soil | Spend four rocks and two iron ore to build a pump. |

Growth takes about 30–60 seconds of running world time, including while the area is unloaded. Plants have two visible stages before fruiting. Mining removes a plant permanently. Removing the ground beneath a resource destroys it. The prototype assumes pumps always have groundwater and crops need only one initial watering.

Keep food and water at 60 or higher to heal. An empty meter costs two health per second. Long falls also cause damage. Death returns you to the origin with half of each stack, rounded down. Needs progress while connected, even if you stand still.

The updated client and server must run the same build. Older profiles receive starting survival supplies. Back up existing databases before upgrading. New resources can appear on previously unedited land. Avoid opening updated worlds with older executables.

## First expedition

Move with WASD, look with the mouse and jump with Space. Hold left mouse to mine within five blocks. Aim at a trunk to gather logs. Press C once per log for four planks, or B to turn two rocks into two bricks. Actions share a short cooldown. Select a material with 1–9 or 0 and right-click an exposed face to build. Stand clear of the destination. Cut a hillside recess, frame a doorway and extend a plank roof. H toggles help. F5 saves solo play. Press Escape to pause. In solo play, choose **Switch to Night** or **Switch to Day** to resume at midnight or noon. The normal cycle continues, and the change saves with the world. Quitting saves solo play or disconnects from the server.

Solo defaults to `solo.db` in the working directory. Run `./build/ashline valley.db 42` for a separate world. Seeds apply only on creation. Solo saves every five seconds and on normal exit. Keep one process per database. Back up the database after shutdown. The special argument `capture` writes a disposable offscreen-test frame to frame.ppm using the default seed.

## LAN experiment

Start a dedicated server and launch each client separately. Substitute the server's numeric IPv4 address for remote machines.
```sh
./build/ash-server server.db 4177 73
./build/ashline join 127.0.0.1 Ada 4177
./build/ashline join 127.0.0.1 Bo 4177
```
Use distinct names of 1–16 ASCII letters, digits or underscores. Reuse a name to recover its profile. The server binds all IPv4 interfaces. Keep it on a trusted private network. Names have no authentication and traffic is plaintext. Stop with Ctrl+C. The server saves block edits immediately and profiles at intervals, disconnect and graceful shutdown. F5 has no server effect.

## Scope and tests

The world spans ±30,000 horizontal blocks and 64 vertical layers with an immutable bottom. Seeded hills, trees, caves, ore, stone ruins, collision, gathering, two recipes, ten customizable slots, day/night shading and edits work in the prototype. The server runs at a target 60 ticks/s with 20 snapshots/s and a 16-connection ceiling. This ceiling is not a measured capacity.

The renderer builds chunks on the main thread within a 4 ms budget per frame. Terrain uses 16×64×16 columns and a 9×9 render neighborhood. Edits remain resident. Every joining client receives the full edit history by cell and all clients receive every profile. Blocking SQLite commits, TCP backlog and synchronous mesh rebuilding need profiling. There is no prediction, interest filtering or general save migration yet. Temperature, PvP, large structure simulation, general purpose scripting, advanced farming, factions, voice, trade, broad biome variety and large-scale operation remain planned.

CTest covers movement, inventory, placement safety, greedy seam handling, crafting and storage. The LAN integration test exercises TCP where allowed. Unix also runs a two-peer pipe harness with the same server simulation and protocol, including a database restart. For a Linux graphics smoke test with offscreen-capable SDL and Mesa use `SDL_VIDEO_DRIVER=offscreen ./build/ashline capture`.

## Terrain update

Natural ground now uses a continuous marching tetrahedra surface. Mining and refilling change one material sample per action. Soil, sand, ore and rock blend into slopes, including rock placed in older saves. Use planks and brick for square construction. Trunks and pine boughs have separate tapered geometry. Use the updated client and server together. Tests check shared chunk edges, slope walking and agreement between triangle interiors and the collision field.

![Excavation test](screenshots/excavation.png)

Reproduce the test scene with `SDL_VIDEO_DRIVER=offscreen ./build/ashline capture 73 pit`. This creates a temporary excavation with ordinary cell edits and leaves saved games untouched.
