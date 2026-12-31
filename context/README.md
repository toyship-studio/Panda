# Context

How the engine is built inside: the contracts of its parts and the plans still open, for whoever changes
the code. Read the document of a part before you change it, and update it in the same change. What a user
of the engine reads is `PandaSDK/docs/`.

Start with `vision.md`, what Panda is and what follows for decisions, then `architecture.md`.

## The engine

| Read | Before you touch |
|---|---|
| `architecture.md` | the libraries and who depends on whom, a build, background jobs; the rules that hold everywhere |
| `platform.md` | windows, input, files, contexts, iOS |
| `world.md` | entities, the frame, the hierarchy, the file of a world |
| `instances.md` | worlds placed in worlds, copies without entities |
| `scripting.md` | the scripts of a game, the ABI, the SDK |
| `bindings.md` | the API for other languages: **read "When the API grows" before you add to a public header** |
| `networking.md` | HTTP, sockets, services of the local network |

## The picture

| Read | Before you touch |
|---|---|
| `rendering.md` | the frame, Miren, textures, shaders, materials |
| `shader-features.md` | what a project switches on and off |
| `lighting.md` | the sun, lamps, shadows, occlusion, fog, the sky |
| `vegetation.md` | crowns, grass, seasons, impostors |
| `particles.md` | the emitter |

## The interface and the editor

| Read | Before you touch |
|---|---|
| `pandaui.md` | the library of the interface: views, text, animation, elements for tests |
| `pandaui-layout.md` | how views are placed: the contract of a layout, Flex, manual, conditions, the pass |
| `editor.md` | the parts of the editor, its window, commands, words for the user |
| `editor-documents.md` | tabs, saving, files changed on the disk, backups |
| `editor-views.md` | the viewports, Play, input of the game, previews |
| `editor-builds.md` | building scripts and games |
| `editor-mcp.md` | the server for agents, UI tests |

## The modules and the way out

| Read | Before you touch |
|---|---|
| `plugins.md` | modules, registries, plugins of the editor |
| `physics.md`, `audio.md`, `terrain.md` | the module |
| `export.md` | the cook, the pack, the check of a game |
| `infrastructure.md` | CI, releases, updates, the documentation site, the mirrors |

## Plans

`roadmap.md` names the large directions; `atmosphere.md` is the plan for the look of a landscape;
`handover.md` is the plan for what the engine still decides in place of a project.

## How to write here

- **What spans several files, what was decided and why, what was rejected, and the traps.** What one header
  says in its comment stays there: name the header.
- Short. The rule first, its reason after it. No history, dates or measured numbers: they live in git.
- A finished plan goes. What it made is a rule here, or nothing.
- A document that no longer reads at one sitting is divided by subject.
- Refer to a heading, never to a number: `` `world.md`, "Copies" ``.
- No example project is named: a document describes the mechanism.
