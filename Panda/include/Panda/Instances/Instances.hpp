#pragma once

// Instances on the authoring side (context/instances.md): a world placed in another world. The
// two forms of an instance — an entry of a file, entities of a world — and everything that
// follows from "an instance is its world plus what differs". Compiled with the editor API only: a
// game is cooked from expanded worlds and has no instances to read.
#ifdef PND_EDITOR

#    include "Panda/GameLogic/World.hpp"
#    include "Panda/Assets/WorldAsset.hpp"

#    include <Rain/Value.hpp>

#    include <functional>
#    include <string>
#    include <vector>

namespace Panda::Instances {

// The form of the files: an entity, an entry, a patch — JSON values of Rain.
using Json = Rain::Value;

// ---- The files ------------------------------------------------------------------------------

// A world from the text of its file: the instances the file holds become entities, and the world
// has one root (giveOneRoot, named `rootName` when it is made). false — the text is not JSON, the
// world is untouched. `madeRoot` — the file had no root of its own: the world differs from it.
bool load(World &world, const std::string &text, const std::string &rootName, bool *madeRoot = nullptr);
// A world file has one root, and under it any number of entities: a world without an entity gets
// one, a world with several at the top — a file a tool wrote — gets one over them, named `name`,
// with the same id at every read of the file. true — the root was made.
bool giveOneRoot(World &world, const std::string &name);
// The text of the file of a world: its instances become entries again, each with what it
// differs in from its world. With `root` — the tree of that entity alone, as the root of the
// text (what Save as World and Apply write).
std::string save(World &world, Entity root = Entity());
// The template of a world from the text of its file, into the world of its asset (the asset
// handler of the editor, when the template is first asked for). A world that holds itself,
// directly or through another, is refused: the instance of itself stays a lone entity.
void loadTemplate(AssetId placed, const std::string &text, const std::string &rootName, World &world);

// The same as text → text, for a file that is read without the editor around it (a tool, a
// check). expand: false — not JSON. The expanded text names the entities of an instance, in the
// references between them, by the ids of the world: `load` is what brings them to the world.
bool expand(const std::string &file, std::string &expanded);
std::string collapse(const std::string &expanded);

// What the text of a world file says of its world without the world being read: whether the file
// holds a main camera — an entity of it is one, or an instance of it is made one — and the worlds
// it places. A placed world gives its main camera to a world that has none, so a world has a
// camera for the game when its file holds one or a world it places has one. For what the editor
// shows of a file it has not opened: a world with a camera of its own is told from a part of
// other worlds. false — the text is not JSON.
struct FileSummary final {
    bool mainCamera = false;
    std::vector<AssetId> placed; // each once, ascending
};
bool summarize(const std::string &file, FileSummary &summary);

// ---- The patch of an object -----------------------------------------------------------------
// What an instance differs in from its world is a patch of the object a world file would hold
// for the entity. An object is compared key by key (a key of the patch replaces or adds, null
// removes); an object of `x`, `y`, `z`, `w` is one value; an array of objects with different
// `name`s is compared by name and written in the patch as an object by name; any other array
// is one value.

// false — the two are the same and `patch` is untouched.
bool diff(const Json &base, const Json &value, Json &patch);
void merge(Json &target, const Json &patch);

// ---- An instance in a world -----------------------------------------------------------------

// The root entity of the instance the entity is a part of; invalid — it is a part of none.
Entity instanceRoot(Entity entity);
// The world of the instance the entity is a part of; 0 — none.
AssetId worldOf(Entity entity);

// An entity of the world that stands under an entity of an instance without being a part of it —
// a plain entity, or an instance of another world, put there in the world: the instance differs
// from its world by it, as by an override. `instance` — the root of the instance it was added
// to, `top` — the topmost added entity on its way up, the one that goes with everything under it
// (what Apply and Revert act on). Invalid — the entity is not added to an instance.
struct Addition final {
    Entity instance;
    Entity top;
};
Addition additionOf(Entity entity);

// The entry a world file holds for the instance — the world and what the instance differs in —
// as JSON text. Empty — `root` is not the root of an instance whose world is there.
std::string entryOf(Entity root);
// The instance becomes what an entry says, in place: its entities keep their ids, one that the
// entry does not have any more stays in the world as a tombstone (the undo history may hold
// it), one that is back is the same entity again. The dirty flag of the world is not the
// business of this call.
void setEntry(Entity root, const std::string &entry);

// A part of what an instance differs in: all of it (an invalid entity), one entity of it, one
// component of that entity (the name of its type), or one place of that component — `field`, a
// path of keys with `/` between them: `intensity`, `camera/fieldOfView`,
// `scripts/Enemy/scriptFields/speed`. The component `parent` names a move: the entity stands
// under another one than its world says (taking it back takes the transform of the move too).
struct Scope final {
    Entity entity;
    std::string component;
    std::string field;
};

// What an entity of an instance differs in from its world, as the editor shows it.
struct ComponentDifference final {
    enum class Kind { Changed, Added, Removed };
    std::string component;           // the name of the type
    Kind kind = Kind::Changed;
    std::vector<std::string> fields; // of a changed one: the places that differ (Scope::field)
};
struct RemovedEntity final {
    UUID source = 0; // its id in the world
    std::string name;
};
struct AddedEntity final {
    UUID id = 0; // in the world: the topmost entity of an addition
    std::string name;
};
struct Difference final {
    bool isPart = false; // the entity is a part of an instance whose world is there
    std::vector<ComponentDifference> components;
    bool moved = false;                // it stands under another entity than its world says
    std::vector<RemovedEntity> removed; // asked of a root: the entities of the world the instance has no more
    std::vector<AddedEntity> added;     // asked of a root: what was added to the instance (Addition::top)

    bool any() const {
        return !components.empty() || moved || !removed.empty() || !added.empty();
    }
    const ComponentDifference *find(const std::string &component) const;
    // The place of the component differs: itself, something in it, or the component as a whole.
    bool differs(const std::string &component, const std::string &field) const;
};
Difference differenceOf(Entity entity);
// How many entities of the instance differ from the world: the removed ones and the additions
// counted too.
size_t differenceCount(Entity root);

// The entry of the instance without the part of the difference the scope names: what Revert sets.
std::string entryWithout(Entity root, const Scope &scope);
// The entry with a removed entity of the world back.
std::string entryRestoring(Entity root, UUID source);

// What an Apply wrote: the new text of the world file and what it took from the instance.
struct Applied final {
    AssetId world = 0;
    UUID instance = 0;   // the root of the instance it was taken from
    std::string file;    // the text of the world file with the difference in it
    // The places of the world Apply wrote, as Apply Forced takes them out of the other
    // instances: [{"entity": <path in the world>, …a mask of the places}] (stripApplied).
    std::string places;
    // Entities of the world got other ids — an addition became a part of the instance: the undo
    // history speaks of ids that are gone.
    bool reidentified = false;
    // Nothing was applied, and not because nothing differs: the log said why (a world would
    // hold itself).
    bool refused = false;

    bool any() const {
        return !file.empty();
    }
};
// The part of the difference the scope names, written into the world: `file` is the text the
// world file has now. With the whole instance the entities it removed leave the world, the
// components it added or took off come and go there too, the entities it moved stand there as
// they stand in it, and its additions become entities of the world — a plain entity as itself,
// an instance of another world as an instance nested in this one — and parts of the instance.
// A scope that names an addition (any entity of it) applies that addition alone. Nothing differs
// — `any()` is false.
Applied apply(Entity root, const Scope &scope, const std::string &file);
// Apply Forced: the places `applied` wrote, taken out of the other instances of the world in
// the text of a file — the Revert of those places, the one the Revert button does — so they show
// the applied value from now on. An instance of a world that holds the applied one nested, or
// is a variant of it, loses them at the longer path. false — the file holds none of them and
// `result` is untouched.
bool stripApplied(const Applied &applied, const std::string &file, std::string &result);

// The entities of a world become a world: the text of a `.world` file with `root` and
// everything under it, their ids kept.
std::string createFrom(Entity root);
// …and stand in the world as an instance of it: the root keeps its id, the entities under it
// get the ids of an instance, and what named them in the world names them still.
void convertToInstance(Entity root, AssetId placed);
// The instance becomes plain entities: nothing ties them to the world any more. An instance of
// another world nested in it is an instance of its own from now on.
void unpack(Entity root);

// ---- What is open ---------------------------------------------------------------------------

// A world changed — it was saved, its file changed on disk, an Apply wrote it — or is gone.
// `reload` is asked to read a world again (the changed one, and every world that holds it);
// the instances of those in the given worlds are then brought to the new worlds, each keeping
// what it differed in. `forced` — the Apply Forced that made the change: the other instances of
// its world lose the keys it applied first. The dirty flags of the worlds stay as they were —
// their files hold the same entries — except where an Apply took something from an instance.
// The worlds that had such instances are returned: what is shown of them is to be read again.
std::vector<World *> worldChanged(
    AssetId placed,
    const std::vector<World *> &worlds,
    const std::function<void(AssetId)> &reload,
    const Applied *forced = nullptr
);
// The loaded scripts changed: the templates follow their classes like the worlds do.
void scriptsReloaded();
// The project closes: the templates go.
void clear();
// `world` holds `other` in it, directly or through a world it holds — or is it. An instance
// of `world` inside `other` would hold itself.
bool dependsOn(AssetId placed, AssetId other);

} // namespace Panda::Instances

#endif // PND_EDITOR
