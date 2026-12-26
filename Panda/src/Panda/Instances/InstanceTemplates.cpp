// Instances (Instances.hpp): the templates — a world as its instances are compared with it — and what
// follows a world that changed.

#include "Panda/Instances/Instances.hpp"

#ifdef PND_EDITOR

#    include "Panda/Instances/InstancesInternal.hpp"

namespace Panda::Instances::Detail {

namespace {

    std::unordered_map<AssetId, std::unique_ptr<Template>> s_templates;

    // The worlds being read right now: one that asks for itself on the way holds itself.
    std::vector<AssetId> s_loading;

    // worldChanged: the worlds to be read again when next asked for, and who reads them.
    std::unordered_set<AssetId> s_stale;

    const std::function<void(AssetId)> *s_reload = nullptr;

} // namespace

/* ------------------------------ Templates ------------------------------ */

bool isBeingRead(AssetId placed) {
    return std::find(s_loading.begin(), s_loading.end(), placed) != s_loading.end();
}

const Template *templateOf(AssetId placed) {
    if (placed == AssetId(0)) { return nullptr; }
    if (isBeingRead(placed)) { return nullptr; } // it holds itself: whoever asked says so
    if (s_stale.erase(placed) > 0) {
        s_templates.erase(placed);
        if (s_reload != nullptr) { (*s_reload)(placed); }
    }
    const auto cached = s_templates.find(placed);
    if (cached != s_templates.end()) { return cached->second.get(); }
    AssetHandler *assets = GameContext::getAssetHandler();
    if (assets == nullptr || !assets->hasAsset(placed)) { return nullptr; }
    AssetRef<WorldAsset> reference(placed);
    WorldAsset *asset = reference.get();
    if (asset == nullptr) { return nullptr; } // an asset of another kind
    Entity root = asset->root();
    if (!root.isValid()) { return nullptr; }

    auto made = std::make_unique<Template>();
    made->id = placed;
    made->asset = reference;
    made->root = root.getId();
    made->document = WorldMapper::saveTree(asset->world(), root);
    const Json *entities = made->document.find(ENTITIES);
    if (entities == nullptr || !entities->isArray()) { return nullptr; }
    for (const Json &object : entities->items()) {
        const UUID id = idIn(object, ID);
        made->ids.push_back(id);
        made->objects[id] = &object;
        made->parents[id] = id == made->root ? UUID(0) : parentOf(object);
        if (const Json *link = object.find(INSTANCE_LINK_KEY)) {
            Template::Link nested;
            nested.instance = idIn(*link, "instance");
            nested.source = idIn(*link, "source");
            nested.world = idIn(*link, "world");
            made->links[id] = nested;
            made->parts[{nested.instance, nested.source}] = id;
            if (nested.world != AssetId(0)) { made->nested.insert(nested.world); }
        }
    }
    std::sort(made->ids.begin(), made->ids.end());
    return (s_templates[placed] = std::move(made)).get();
}

bool pathOf(const Template &tmpl, UUID entity, std::vector<UUID> &path) {
    const auto link = tmpl.links.find(entity);
    if (link == tmpl.links.end() || link->second.instance == entity) {
        path.push_back(entity);
        return tmpl.objects.contains(entity);
    }
    const auto root = tmpl.links.find(link->second.instance);
    const Template *nested = root != tmpl.links.end() ? templateOf(root->second.world) : nullptr;
    path.push_back(link->second.instance);
    return nested != nullptr && pathOf(*nested, link->second.source, path);
}

UUID resolvePath(const Template &tmpl, const std::vector<UUID> &path, size_t from) {
    if (from >= path.size()) { return UUID(0); }
    if (from + 1 == path.size()) { return tmpl.objects.contains(path[from]) ? path[from] : UUID(0); }
    const auto root = tmpl.links.find(path[from]);
    const Template *nested = root != tmpl.links.end() ? templateOf(root->second.world) : nullptr;
    if (nested == nullptr) { return UUID(0); }
    const UUID inner = resolvePath(*nested, path, from + 1);
    const auto part = tmpl.parts.find({static_cast<uint32_t>(path[from]), static_cast<uint32_t>(inner)});
    return inner != UUID(0) && part != tmpl.parts.end() ? part->second : UUID(0);
}

Json pathJson(const std::vector<UUID> &path) {
    if (path.size() == 1) { return Json(static_cast<uint32_t>(path.front())); }
    Json array = Json::array();
    for (UUID id : path) { array.push(static_cast<uint32_t>(id)); }
    return array;
}

std::vector<UUID> pathFrom(const Json &value) {
    std::vector<UUID> path;
    if (value.isUint()) {
        path.push_back(UUID(value.getUint()));
    } else if (value.isArray()) {
        for (const Json &item : value.items()) { path.push_back(idOf(item)); }
    }
    return path;
}

} // namespace Panda::Instances::Detail

namespace Panda::Instances {

using namespace Detail;

void loadTemplate(AssetId placed, const std::string &text, const std::string &rootName, World &world) {
    s_loading.push_back(placed);
    if (!load(world, text, rootName)) {
        LOG_ERROR_EDITOR("The world %s (asset %u) is not valid JSON and was not loaded.", rootName.c_str(), static_cast<uint32_t>(placed));
        world.clear();
    }
    s_loading.pop_back();
    // Its scripts follow the loaded classes, like those of an open world: an instance is compared
    // with it field by field.
    ScriptSystem::syncWithManifest(world);
    world.setChanged(false);
    s_templates.erase(placed);
}

/* ------------------------------ What is open ------------------------------ */

bool dependsOn(AssetId placed, AssetId other) {
    if (placed == other) { return true; }
    const Template *tmpl = templateOf(placed);
    if (tmpl == nullptr) { return false; }
    for (AssetId nested : tmpl->nested) {
        if (nested != placed && dependsOn(nested, other)) { return true; }
    }
    return false;
}

std::vector<World *> worldChanged(
    AssetId placed,
    const std::vector<World *> &worlds,
    const std::function<void(AssetId)> &reload,
    const Applied *forced
) {
    // What follows the world: itself and every world that holds it. Their instances are read
    // against the worlds as they were.
    std::unordered_set<AssetId> affected{placed};
    for (auto &[id, tmpl] : s_templates) {
        if (dependsOn(id, placed)) { affected.insert(id); }
    }
    struct Kept {
        World *world = nullptr;
        UUID root = 0;
        std::string entry;
    };
    std::vector<Kept> kept;
    // The dirty flag a world has afterwards: what it had, or set — an instance lost keys to an
    // Apply Forced, and its file holds another entry now.
    std::unordered_map<World *, bool> dirty;
    Json places;
    if (forced != nullptr) { Rain::parseJson(forced->places, places); }
    for (World *world : worlds) {
        dirty[world] = world->isChanged();
        auto view = world->getAllEntitiesWith<InstanceComponent>();
        std::vector<Entity> roots;
        for (auto handle : view) {
            const InstanceComponent &link = view.get<InstanceComponent>(handle);
            Entity entity = world->entity(handle);
            if (world->isValidEntt(handle) && link.instance == entity.getId() && affected.contains(link.world)) { roots.push_back(entity); }
        }
        for (Entity root : roots) {
            Json entry;
            const Template *tmpl = nullptr;
            if (!readEntry(root, entry, tmpl)) { continue; }
            // Apply Forced: the other instances lose what they had at the applied places — the
            // Revert of those places. The one the difference was taken from has nothing to save
            // for it either way: its file holds what the world now has.
            if (forced != nullptr && places.isArray()) {
                if (root.getId() == forced->instance || strip(entry, places, forced->world)) { dirty[world] = true; }
            }
            kept.push_back({world, root.getId(), Rain::writeJson(entry)});
        }
    }
    // The worlds are read again as they are asked for — one that holds another asks for it
    // while it is read, so each is read after what it holds.
    for (AssetId id : affected) { s_stale.insert(id); }
    s_reload = &reload;
    for (AssetId id : affected) { templateOf(id); }
    for (const Kept &instance : kept) {
        Entity root = instance.world->getById(instance.root);
        if (root.isValid()) { setEntry(root, instance.entry); }
    }
    // The file of a world holds the same entries as before: nothing to save, unless said above.
    for (auto &[world, changed] : dirty) { world->setChanged(changed); }
    s_reload = nullptr;
    s_stale.clear();
    std::vector<World *> followed;
    for (const Kept &instance : kept) {
        if (followed.empty() || followed.back() != instance.world) { followed.push_back(instance.world); }
    }
    return followed;
}

void scriptsReloaded() {
    // The objects the instances are compared with are made again. The worlds stay loaded through
    // it: a template holds its world, and a change on disk is looked for among the loaded — of a
    // world let go here the change would never be taken, and at the next save the instances would
    // keep what was there before as their own.
    const auto before = std::exchange(s_templates, {});
    for (const auto &[id, tmpl] : before) {
        if (WorldAsset *asset = tmpl->asset.get()) { ScriptSystem::syncWithManifest(asset->world()); }
    }
    for (const auto &[id, tmpl] : before) { templateOf(id); }
}

void clear() {
    s_templates.clear();
    s_stale.clear();
}

} // namespace Panda::Instances

#endif // PND_EDITOR
