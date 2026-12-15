#include "Project/Documents/WorldFile.hpp"
#include "Project/Documents/FileDocuments.hpp"

#include <Panda/GameLogic/GameContext.hpp>
#include <Fern/Files/AtomicWrite.hpp>
#include <Panda/Instances/Instances.hpp>

#include <fstream>
#include <sstream>

namespace Panda {

WorldFile::WorldFile(FileDocuments &owner, uint32_t id)
    : m_owner(owner)
    , m_id(id) {}

std::string WorldFile::name() const {
    return m_path.empty() ? "Untitled World" : m_path.filename().string();
}

std::string WorldFile::title() const {
    return m_path.empty() ? "the new world" : titleOf(m_path);
}

std::string WorldFile::titleOf(const path_t &path) {
    if (path.empty()) { return "the new world"; }
    return "world \"" + path.stem().string() + "\"";
}

Entity WorldFile::root() {
    Entity root = m_world.getById(m_root);
    if (root.isValid() && !root.getParent().isValid()) { return root; }
    const std::vector<UUID> roots = m_world.orderedChildren(UUID(0));
    m_root = roots.empty() ? UUID(0) : roots.front();
    return m_world.getById(m_root);
}

// What follows a write or a read for the project (the start world, the asset registry, the panels
// of the active world) is the collection's.
bool WorldFile::save() {
    return m_owner.saveWorld(*this);
}

bool WorldFile::reload() {
    return m_owner.reloadWorld(*this);
}

namespace {

    bool readText(const path_t &path, std::string &text) {
        std::ifstream file(path);
        if (!file.is_open()) { return false; }
        std::stringstream content;
        content << file.rdbuf();
        text = content.str();
        return true;
    }

    // A world from the text of its file, the way the editor holds a world: the instances of
    // worlds the file holds become entities (context/instances.md), a file without one root gets
    // one — the world is then changed, its next save writes the root — and the script containers
    // follow the loaded script build (classes and fields by its manifest). `source` is what the
    // message names. Broken JSON leaves the world untouched.
    bool loadWorld(World &world, const std::string &text, const path_t &path, const path_t &source) {
        if (!Instances::load(world, text, path.empty() ? std::string("World") : path.stem().string())) {
            LOG_ERROR_EDITOR("The file %s is not valid JSON and was not loaded.", source.string().c_str());
            return false;
        }
        ScriptEngine *scripts = GameContext::getScriptEngine();
        if (scripts && scripts->isLoaded()) {
            const bool changed = world.isChanged();
            world.updateScriptsAndFields();
            world.setChanged(changed);
        }
        return true;
    }

} // namespace

bool WorldFile::readInto(World &world, const path_t &path) {
    std::string text;
    if (!readText(path, text)) {
        LOG_ERROR_EDITOR("World file not found: %s", path.string().c_str());
        return false;
    }
    return loadWorld(world, text, path, path);
}

bool WorldFile::read(const path_t &path) {
    std::string text;
    if (!readText(path, text)) {
        LOG_ERROR_EDITOR("World file not found: %s", path.string().c_str());
        return false;
    }
    if (!load(text, path, path)) { return false; }
    m_stamp.sync(path);
    LOG_TRACE("Loaded world %s", path.string().c_str());
    return true;
}

bool WorldFile::restore(const path_t &copy, const path_t &path, int64_t stamp) {
    std::string text;
    if (!readText(copy, text)) {
        LOG_ERROR_EDITOR("The backup %s is not there.", copy.string().c_str());
        return false;
    }
    if (!load(text, path, copy)) { return false; }
    m_stamp.setTicks(stamp);
    m_world.setChanged(); // edits the file does not have: Save writes them, Don't Save drops them
    return true;
}

bool WorldFile::load(const std::string &text, const path_t &path, const path_t &source) {
    // Broken JSON: the world in memory and its path are NOT touched — fix the file and repeat
    // Reload; an accidental Save does not silently overwrite the broken file.
    if (!loadWorld(m_world, text, path, source)) { return false; }
    m_path = path;
    m_root = 0;
    root();
    return true;
}

std::string WorldFile::text() {
    return Instances::save(m_world);
}

bool WorldFile::write(const path_t &path) {
    const std::string text = Instances::save(m_world);
    std::string error;
    if (!Fern::writeFileAtomically(path, text, &error)) {
        LOG_ERROR_EDITOR("Not saved: %s.", error.c_str());
        return false;
    }
    m_world.setChanged(false);
    m_path = path;
    m_stamp.sync(path);
    return true;
}

} // namespace Panda
