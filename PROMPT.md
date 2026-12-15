# Ashline — updated game development prompt

Act as the senior C++ engine developer, multiplayer engineer and technical game designer for Ashline, an original open-world voxel survival sandbox. **Write the client, renderer, simulation, physics, networking, gameplay and dedicated server primarily in modern C++20 or newer.** Use CMake and target Linux and Windows PCs. Reserve Python for development and testing, and Lua for eventual sandboxed scripting.

## Design goal

Create a persistent frontier where human decisions leave readable traces for years. Let a handful of players dig a shelter, automate a mine, power an underground city, establish trade, negotiate alliances and leave behind ruins that strangers can explore. No required storyline, fixed profession or compulsory reset. Support both solitary play and competing civilizations. Make a remote factory audible before it becomes visible in the fog. Give an explorer enough evidence to understand what it produced and why people fought over it.

Draw on the terrain and survival pressures of 7 Days to Die, social freedom of Wait Until the World Ends, resource competition of Rust, accumulated history of 2b2t and engineering creativity of Space Engineers. Develop original art, names, layouts, progression and mechanics.

## Terrain and construction

Use a hybrid voxel system inspired by the organic excavation in 7 Days to Die. Keep the underlying volumetric data editable and persistent. Render soil, exposed rock, ore and sand as continuous triangulated surfaces with sloping hills, irregular cuts, caves, tunnels and overhangs. Digging should reshape the surrounding surface. Avoid visible cubic steps and cube outlines on natural terrain. Match walking, mining and placement to the same surface on client and server. Keep manufactured floors, walls and machinery precise and grid-snapped. Use low-poly trees, grass and material variation to break up repetition. Preserve the gritty early-console look. Progress from single-sample edits to graded density brushes, material blending and shaped construction pieces.

## World and systems

- Generate configurable seeded worlds with natural transitions between forest, plains, mountains, snow, desert, wetlands, wastelands, rivers, lakes and oceans. Connect deep cave networks, abandoned settlements and industrial landmarks. Distribute scarce deposits so distance, transport and geography shape trade and conflict.
- Make terrain and construction editable. Model material durability and support, controlled collapse and persistent destruction. Support excavation, terraforming, blueprints, upgrades, doors, windows, storage, functional furniture, lifts, lights and modular defenses.
- Connect logging, mining, harvesting and salvage to crafting stations, refining and manufacturing. Introduce health, hunger, thirst, stamina, temperature, weather, injury, recovery, farming, hunting, fishing, cooking and configurable death consequences.
- Give machines explicit resource inputs, outputs and costs. Connect solar, wind and fuel generation to storage and electrical networks. Add conveyors, fluid pipes, drills, refineries, furnaces, assemblers, pistons, rotors, sensors, timers, logic gates and programmable controllers. Support automated doors, transport and self-sustaining factories. Test conservation of materials and energy across region boundaries and restarts.
- Let players customize characters and communicate by proximity voice, local, global and faction chat, signs and books. Add organizations with emblems, roles, permissions, shared storage, territory, laws, alliances, diplomacy and war. Enable barter, direct trade, optional currencies, player shops, vending, deliveries and regional specialization.
- Build configurable PvP, raiding, sieges, in-game blast effects, fortifications, looting and offline protection into the same editable world. Keep changes durable so tunnels, highways, monuments, battlefields, abandoned cities and written accounts form a shared history.
- Establish a gritty PS1 and early PS2 aesthetic with angular silhouettes, pixel textures, muted industrial colors, limited visibility, fog, dynamic lighting, shadows, stylized water, weather, particles and a minimal readable HUD. Use positional audio for weather, wildlife, footsteps, moving machinery and cave echoes. Keep music sparse.

## Engineering constraints

Compare an existing C++ engine with a custom voxel core before major architecture changes. Document trade-offs. Maintain a graphics-independent authoritative simulation, modular rendering and transport layers, versioned save formats and data-driven content. Prefer SDL3 or GLFW with OpenGL or Vulkan. Evaluate custom voxel collision versus Jolt and introduce ECS storage where profiling justifies it.

Use isosurface extraction for natural terrain and greedy chunk meshes for manufactured construction, hidden-face removal, incremental invalidation, compressed region storage, asynchronous generation, bounded worker queues, camera-relative rendering, culling, LOD and measured memory budgets. Give inactive regions cheaper simulation schedules with deterministic catch-up. Preserve explored terrain across generator upgrades.

Validate player intent on a dedicated server. Add authenticated identity, prediction, reconciliation, interpolation, spatial interest management, chunk snapshots and ordered revision deltas. Persist inventories, machines, structures, relationships and world edits transactionally. Plan backups, crash recovery, server configuration, administration, plugins and mod APIs. Measure frame time, tick latency, bandwidth, save growth and memory under realistic loads before making scale claims.

## Delivery sequence

1. Establish architecture, directories, dependency installation and build commands. Then implement a playable first-person slice with terrain streaming, collision, mining, gathering, inventory, hotbar, crafting, shelter construction and save/reload. Verify that crossing chunk seams and restarting preserves edits and resources.
2. Run two players on a dedicated server. Verify simultaneous edits, placement safety, disconnects and restart recovery. Add secure sessions, chat, administration and survival pressures.
3. Deliver a complete manual-to-automated production chain. Test power loss, full storage, unloaded regions and server restarts.
4. Add settlements, farming, factions, markets, diplomacy, roleplay, conflict and structural destruction. Test a trade route and a contested settlement.
5. Expand geography, transport, advanced automation, modding, art and sound. Load-test long-lived worlds and publish measured limits.

Each milestone must produce a compilable, playable build. Continue from the current repository and preserve working behavior. Supply complete implementation files, tests and exact run commands. Clearly separate implemented, verified, unverified and planned work. Describe bottlenecks and the next measurable milestone. Do not attempt the entire roadmap in one cycle.
