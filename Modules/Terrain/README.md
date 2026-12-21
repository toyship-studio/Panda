# Terrain

A heightmap terrain for Panda: layered materials with splatmaps,
tiled LOD pyramid around the camera, grass tufts and grass meshes, tree layers with
baked imposters, static physics bodies, and a scripting API (`Bamboo::TerrainAPI`).

The terrain material can follow the year of the world. In `grassSeason`, give the two
intervals for greening and drying as four fractions of the year in order. `dryGrassColor`
sets the dormant color and strength (alpha) for the blades, Vegetation Grass meshes and
the far field. Four zeros leave the grass unchanged. `farGrassContrast` (0–1, default 0)
controls the detail of the field beyond the blades.

A tree of a layer is an imported mesh, or a world (any `.world` file): the meshes of the world
where they stand under its root (the root on the ground), and what else of the world works on
copies — its colliders, which every tree of such a layer gets in the physics while the game
runs, and its particle emitters, which emit at every tree, in the editor too. A trunk one cannot
walk through is a capsule in the tree world; a rock is a convex mesh collider. Nothing else of
the world is used — the page of the layer names what is left out: a tree is not an entity.

Engine part contributions: `terrainComponent`, the asset kind `terrain` (`.terrain`),
project settings `terrain` (LOD distances, tile rings)
and `flora` (flora distances), world system (submit, occluders, physics, the copies of the
trees), static resources
(terrain and grass shaders from `engine/resources/terrain-shaders`, materials, noise texture), script host table
`terrain`. Editor part (`editor/`): the inspector section, the terrain asset editor tab, brushes,
settings and statistics sections, the material preview. SDK part (`sdk/`): `Bamboo/TerrainAPI.hpp`
for project scripts.

The editor icons in `editor/resources/terrain-icons` (flora layer illustrations) were produced with an
image generation tool for this project.
