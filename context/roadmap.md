# Roadmap

The large directions ahead; their order is open. What is done is described by the documents of its subject.
The smaller things are in the "Open items" of each document.

**A game needs**

- **Skinned meshes and animation**: import, poses, clips, skinning, a preview.
- **Input actions**: names over keys, buttons and touches, for phones, gamepads and remapping.
- **Sound**: music across worlds, settings per clip, the audio session of iOS (`audio.md`).
- **Text and controls**: the clipboard and the input of Asian languages, accessibility.
- **Android**: OpenGL ES suits it. No code for phones may be named after iOS.

**A world needs**

- Foliage as a mass to the horizon, the air over a distance, light in the air (`atmosphere.md`).
- Antialiasing of geometry, more lamps, local reflections (`rendering.md`, "Open items").
- Static meshes in the Occlusion Volume, with the first scene of buildings (`lighting.md`, "Open items").
- A large world loaded by its parts, by distance: an instance is the unit (`instances.md`).

**The editor needs**

- Debug drawing, wanted in the API of scripts too.
- Several edits as one step of undo; saving by itself, undecided because a terrain is written whole.
- A debugger of the views of a game: a snapshot of its interface with a tree and the properties.
- Translation: `tr()` and plugins of texts, once the interface settles.

**The release needs**

- CI, signed builds, updates, the portal and the registry of plugins, in use by people
  (`infrastructure.md`).
- An API reference generated from the headers, on the site and as help in the editor.
- Example games of production quality: few and good. Plugins, themes, tutorials.
- The other languages on Windows, and whether a release carries them (`bindings.md`, "What is ahead").

**The engine itself**

- What the engine still decides in place of a project: the rights of a project shader, the fog, the
  vegetation, the window of a game (`handover.md`).
- Vulkan: not needed for export or phones.
- A build of a game for its developer, apart from `PND_EDITOR`.
