# Ashline • engineering plan

An established C++ engine offers an editor, asset pipeline and broad physics support. For this slice nearly every object is a cell. Choose a custom simulation library so cell queries, edit validation and deterministic generation run identically without a renderer. Accept the cost of our own collision, streaming and tools. SDL3 handles input and OpenGL compatibility mode keeps the render backend small. Replace display lists with pooled vertex buffers before adding modern shader effects. SQLite transactions keep sparse edits and inventories together.

1. Deliver a walkable seeded landscape, exposed-face greedy meshes, first-person collision, gathering, shelter construction and durable saves. Test chunk seams, crafting and restarts.
2. Exercise the same rules on a dedicated authority with two clients. Measure tick and replication cost before increasing player caps.
3. Add survival pressures, secure accounts, region subscriptions, prediction and asynchronous generation with revision checks. Benchmark repeated edits at borders and simulated disconnects.
4. Simulate power and inventory transfers as bounded graph jobs. Test conservation across unloads before adding logic, farming and factories.
5. Evolve factions, trade, voice and configurable conflict around persistent settlements. Add collapse with bounded support searches. Profile distant simulation, introduce LOD and versioned mod APIs, then stress-test long-running worlds.

Keep the generator version stable for existing saves. Future generator migrations must preserve explored regions. Separate durable world coordinates from camera-relative graphics before extending the boundaries.

## Hybrid terrain revision

Terrain samples sit at cell centers. A shared marching tetrahedra decomposition interpolates the zero crossing of the signed field. The client emits triangles and the simulation samples the same tetrahedra for vertical body probes and ray marching. The one-cell grid still stores discrete material changes, allowing old SQLite edits to load. Existing rock structures now follow terrain contours. Use brick and boards where square edges matter.

Chunk ownership follows the lowest corner of each sampled cube. Invalidate diagonal neighbors and the sample halo after edits. Tree cells use separate tapered geometry, while manufactured surfaces retain greedy meshing. This adds triangles and CPU work. Measure mesh time before introducing worker queues. Collision uses a centerline approximation for terrain, box checks for buildings and trunks, and cell-based foliage targeting. Narrow grazing hits or steep edges can still be approximate.

## Survival milestone

Solo and dedicated simulation advance the same needs at 60 Hz. Input messages request actions only. The authority checks inventory, reach and soil, then processes competing actions in player order. Persistent player records append an S1 section after the original inventory. Plants use world cells and the existing edit transaction. On load, the server reconstructs the set of growing positions. Each second it checks planted cells against a 30-second location-based schedule, independent of render distance. This is linear in the number of growing plants. Move to time buckets if profiling shows a bottleneck.

The first balance pass targets a short expedition between water stops. Pump supply is unlimited. Temperature, cooking, additional crops, offline catch-up and configurable death rules remain future work.

## Engineering milestone

The authority steps machines once per simulation second. It traverses face-connected components, transfers existing inventory, processes jobs, and balances demand against log fuel and batteries. A snapshot caps outgoing transfers at the stock available before the tick. World edits, player inventories and machine state commit together. The M1 player suffix extends S1 profiles. Machine records use a separate SQLite table. Join snapshots carry edits before machine payloads. Live updates include changed machines only.

The prototype rebuilds circuits every second and uses deterministic iteration for competing loads. It does not guarantee fair allocation under brownouts. All clients still receive all machine updates. Production pauses when the host stops. For larger servers, profile circuit caching, load scheduling, regional subscriptions and bounded drill searches. Machine collision and selection use full voxel bounds even for cables and belts.

## Creative lab

Creative state is per profile with an explicit dedicated server override. C1 extends the saved player state while retaining the existing item IDs. All effect events carry a serial and impact point. Clients synthesize cues locally. Fast overlapping events can coalesce between snapshots. The music stream and the procedural stereo mixer have independent mute controls.

The authority evaluates control signals, renewable output and pump connectivity once per second before traversing power grids. Four-bit sequencers derive their playback position from the world clock. Water networks share a finite rate per pump with deterministic tank fill order. Structure checks are bounded local searches on removal. Inventory IDs 22 and 23 remain reserved for processed goods. New machines begin at ID 24.

## Signal wires and living landscapes

The server accepts aim-based wire actions and validates range, direction, input capacity and acyclicity. Each receiver owns its list of source coordinates. Machine records append an optional input count, signal state and source coordinates for both snapshots and SQLite. The authority evaluates wires in topological order after switches and sequencers, before scheduling electrical grids. Input wires are independent of power connections.

The terrain_version table preserves v1 terrain and v2 rivers and depots. New saves use v3 biome generation. The authority sends both generation flags at join. Weather and wildlife use the replicated world clock. The authority validates animal range and visibility. A region and route index identify each animal. SQLite stores fallen positions, harvest flags and timestamps until respawn. The H1 profile extension stores food counts. Gate sources use A then B order, with an optional B suffix when B alone is connected. Existing one-wire saves default to A. Sky Front events are solo only. In-flight projectiles are transient. Resulting voxel edits use the ordinary save path. Water is an analytic surface with buoyancy. F3 suppresses rain streaks and storm flashes. Wet fog and sound remain. Remote survivors animate from replicated position changes.

## Biome generation

A coordinate warp perturbs the boundaries of 160-cell regions. Four guaranteed starting regions surround the forest. Beyond them the seed chooses each biome. The terrain generator blends profiles toward the original hills at boundaries before carving riverbeds. Snow and meadow surface textures are chosen at mesh build time. Existing material IDs and mining yields stay stable.

## Airships

Only a boarded player's input changes a ship's position or heading. The authority checks occupancy, lift clearance and flight limits. It clears stale steering input after half a second of silence. Hull collision uses centerline samples and a conservative separation check between ships. Narrow obstacles may clip the envelope. The two fleet transforms travel in D snapshots and persist in SQLite. The D1 player extension identifies an active seat. Session startup lowers returning pilots to the surface to release previous claims.

The cockpit and chase camera share the pilot view direction. Only the renderer offsets the camera. Creative airship pulses reuse the existing replicated flight and voxel edit systems.
