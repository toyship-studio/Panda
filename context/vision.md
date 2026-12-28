# Vision: what Panda is

The position of the engine, stated by its author (November 2026; the languages — December 2026).
It is the lens for every decision in this repository: when two approaches both work, the one that
fits this page wins. Read it before proposing or building anything that changes what the engine
offers or how it is configured.

## The position

**Panda is a lightweight engine — a "tiny Unity".** It is to Unity and Unreal what VS Code is to
Visual Studio and Zed to IntelliJ IDEA or CLion: a small, fast tool that does exactly what the
developer of a particular game needs, nothing more, and is pleasant to live in.

- **Simple.** Few concepts, each carried through: entities and components, assets, worlds,
  modules, scripts. No two systems for one thing.
- **Configured by text.** Everything about a project can be read and edited as text: worlds,
  materials and settings are JSON, shaders are HLSL, builds are plain CMake, or a plain package in
  Swift. A tool is never the only way to say something: the editor is a fast front end over the
  files and takes what changes on the disk.
- **Fast because it is lean.** A project enables exactly what its game needs, and what is off
  costs nothing: not loaded, not computed, not uploaded, not compiled into the shaders. This is
  the main source of speed: a cheap engine for one game beats a universal one that runs every
  feature for everyone. The same goes for startup, builds and iteration.
- **Scripts in a language the developer knows.** Game logic is native code over one API, Bamboo.
  C++ comes first — the engine is written in it; a project may be in C, Swift, Rust or Zig
  instead, one language for the whole of it, with the same API and at no cost to the others.
  There is no scripting language of our own and there will be none: a second compiler, a second
  standard library and one more thing to learn, paid for with speed and tools.

Such an engine is going to exist; it is a matter of time. Godot grows on simplicity and openness
against the giants, but stands elsewhere and carries a language of its own. Panda takes the lean,
text-first, native place.

## What follows for decisions

- **Fewer concepts.** Prefer removing one to adding one, and a mechanism that covers the cases to
  several special ones. Substantial complexity is a reason to stop and discuss.
- **Mechanisms in the engine, looks in the projects.** The starter project is minimal, and nothing
  in it is decided for the artist or the developer for good. A look or a behaviour — a model of
  the sky, falling leaves, a style of shading — is built by a project, in PandaExamples first,
  from general mechanisms: shaders, materials, scripts, and what the engine grows for such
  content. The engine keeps only what a project cannot express, such as the passes of a frame,
  and gives its choices as settings or as includes a project can replace.
- **Opt-in.** A capability is switched on per project and is free when it is off. Defaults exist
  so that a new project works; the switches are in sight and honest about the cost.
- **Text is the contract.** A new setting, asset or feature gets its JSON shape and its page in
  `PandaSDK/docs/` in the same change; the UI of the editor follows the file.
- **The editor is thin.** Its panels read the engine directly, and what it does can be done by a
  command and a file.
- **Plain formats.** glTF, PNG, JSON, HLSL, CMake: nothing of our own where a plain one does.
