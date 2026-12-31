# Infrastructure

What this repository has of it: the workflows, the releases, the documentation site, the update of the
editor, the Plugins tab, the mirrors of the libraries. The portal, its API, the server and the launch
plan are in the private `panda-portal`: `docs/api.md` is the contract, `docs/launch.md` the order of
work.

Downloads have to work everywhere, and no single place guarantees it: GitHub is unreliable in some
countries, a hosting there is blocked from others. So every build lives in two storages.

## What the portal gives the engine

All under `/api/v1`: the manifest of a channel, the catalog of plugins and the versions compatible with an
engine, feedback, telemetry. `/dl/{channel}/{os}/{arch}` is the counted download of a build. The release
workflow registers a build with a service token.

A plugin id `io.github.<login>.*` belongs to the account with that GitHub login; other domains to verified
publishers.

## Engine CI and releases

- `ci.yml`: the engine on macOS, Windows and Linux at every push. Only the Macs have a GPU, so only they
  run `PandaSmoke`. What needs none runs on all three: the files, the layouts of PandaUI.
- `languages.yml`: the languages of a project (`bindings.md`), when something they are made of changed.
  On Windows it runs by hand until it has passed once. Scripts in Play and in a game need a window and
  stay with a developer machine.
- `release.yml`: by hand, for the preview channel. The work is in `scripts/release/`, so each step also
  runs on a developer machine.
- `docs.yml`, `mirrors.yml`: below.
- Code of strangers never runs on a machine of ours.

A release:

- A build is the editor with the SDK inside. The version is edited by hand in `Panda/Base/Version.hpp`; the
  build number and the commit come from the run.
- macOS: every tool, then the bundle, signed with the hardened runtime, the image notarized. The editor
  loads the scripts it builds, so library validation is off. Without the secrets the image is unsigned.
- Windows: a zip, not signed yet. Linux: built on Ubuntu 22.04, the oldest system supported, with the
  portable cmake of Kitware, because it ships inside the editor.
- `cmake/sync_panda_sdk.cmake` does not touch a file whose bytes are the same, so a build of the editor
  does not make the scripts of projects recompile.

### The preview channel is rolling

It keeps no history. The build number only grows, even for an older commit, so going back looks like an
update. Every build names its commit. `stable`, with versions by tags, comes later and changes the
workflow only.

### Two storages

The object storage (`builds/<channel>/`) and the rolling release of `toyship-studio/panda-builds`. The order
is: files, manifests, then the build before the previous one goes. So a manifest never names a file that
is not there. If one storage fails, the manifest names the other.

### Manifest

One JSON per channel in each storage, with the version, the build, the commit, the notes, and per file its
size, its hash and its addresses. The editor and the site know only the address of the manifest, so the
storage can change without an update of the clients.

### Documentation

- The pages are `PandaSDK/docs/`, the same that ship in the SDK. mdBook builds them with
  `PandaSDK/theme`; `docs.yml` puts them into the storage, and the portal serves them at `/docs/`.
- **A page answers one question and is taken in at a glance**: a sentence, then a picture, a few lines of
  code or a small table, then links. What does not fit is another page.
- The theme reads three things besides Markdown: `<div class="langs">` around code in several languages,
  `<div class="cards">`, and `<figure class="tour">`, a picture with numbers.

## Mirrors

The libraries useful by themselves — PandaAsync, Rain, Fern, Miren, PandaUI — have read-only mirrors,
`toyship-studio/<Folder>`. Issues and pull requests go to the engine.

- `scripts/mirrors.sh build` copies each folder out of the tree and builds it alone. `publish` pushes the
  history of the folders from one commit, and only when all of them built.
- **A library builds alone**: `cmake -S <Folder> -B build`. A neighbor comes from its mirror under
  `if (NOT TARGET X)`, third-party code from its own `Vendor` or a pinned tag. It calls a helper of the
  engine's CMake only under `if (COMMAND …)`.
- What joins two libraries is a target of its own that nobody gets without asking.
- Foundation has no mirror: nobody would take it for its own sake. It lives in Fern.
- Rain is published. The others wait for a token that covers their repositories.

## Plugins in the editor

A plugin is found, installed, updated and removed in the Plugins tab, without a restart, as in Zed.

- `PluginStore` is the only code that changes the folders of plugins. The tab is a view over it.
- `<userdata>/Panda/Plugins/<id>` holds one version, and its `plugin.json` is the truth: there is no list of
  what is installed.
- An install downloads into `.staging`, checks the size and the hash, the names in the archive and the
  manifest, and only then swaps the folder.
- A dev plugin is a link to the folder of its author. It takes the place of the installed one and is not
  updated.
- The last catalog is kept and shown when the portal does not answer.
- After every operation the theme and the icons are applied again. A removed theme falls back to the
  built-in one, and the setting keeps its id.
- The range `engine` of a package is compared with `ENGINE_VERSION`; the preview suffix of the engine is
  ignored.

## Editor auto-update

`PandaEditor/src/App/EditorUpdater`, the model of Zed: a check at start and every hour, the download and the
unpacking in the background, "Restart to update".

- **A build knows its channel and number.** A local build has neither and never updates.
- The manifest comes from the portal, or from `panda-builds` when the portal does not answer; the file from
  the counted address, then from the addresses of the manifest.
- **The install folder is swapped when the editor exits**, so a running editor never reads files of
  another version. A failed swap is rolled back. Windows cannot move a running program:
  `PandaUpdateHelper` does it after the exit.
- A manual check says "up to date" and shows errors; an automatic one is silent.
- A build that crashes at start cannot update itself: its user downloads the next one by hand.

## What the editor reports

Nothing that identifies a person: the counted downloads, the running version and the platform with a check
for updates, and how the last download ended. Telemetry is opt-in, in daily sums.

## Decisions

The numbers are used from other repositories.

1. Signing for macOS is a Developer ID certificate and a key for notarization, in the secrets.
2. Signing for Windows comes later. Without it SmartScreen warns.
3. The public repository began as one commit: the old history holds files that may not be given away.
4. Examples for people live in `PandaExamples`, the projects the engine is tested on in `PandaTests`.
5. Two storages from the first release: an editor that cannot reach its only source cannot learn of a
   second one.
6. The preview channel is rolling; `stable` keeps history.
7. Modules and libraries stay in this repository. The tree tool of the studio is a private repository that
   builds the engine as a part of itself (`PANDA_PATH`). It is GPL, because its model of growth derives
   from The Grove, so the engine carries nothing of it and it is not given away.
8. The fonts are Inter Display and JetBrains Mono (SIL OFL).
9. The documentation is a static site built here; the portal only serves it.
10. The decisions of the portal are in its own `docs/architecture.md`.
11. **The license is the Panda Engine License 1.0**: the Apache License 2.0 with one condition added, that
    the engine is not sold as an engine. Games, extensions, free forks and paid services are free. The
    names and logos are not part of it. It is not OSI-approved, so the site says "source available".
    Contributions come under the same license, without a CLA. A game carries `THIRD_PARTY_NOTICES.txt`
    and needs nothing more.
12. One repository and no submodules. The libraries with mirrors are MIT; Foundation is under the license
    of Fern.
13. PandaUI carries its backends and examples in its folder and links none of them (`pandaui.md`,
    "Backends"). The gallery is shown in the editor too, so its own backend is tried every day.
