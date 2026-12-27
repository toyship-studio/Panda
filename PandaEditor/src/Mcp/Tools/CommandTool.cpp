#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"
#include "Mcp/Window/Input.hpp"

#include "App/EditorLayer.hpp"
#include "Project/System/SystemTools.hpp"

namespace Panda::McpTools {

namespace {

    Mcp::PendingResult command(EditorLayer &editor, const Rain::Value &arguments) {
        Editor::Commands &commands = editor.commands();
        const std::string id = Mcp::stringArgument(arguments, "id");
        if (id.empty()) {
            Rain::Value list = Rain::Value::array();
            for (const Editor::Commands::Command &entry : commands.all()) {
                Rain::Value keys = Rain::Value::array();
                for (const Editor::KeyChord &chord : entry.chords) { keys.push(chord.name()); }
                Rain::Value item = Rain::Value::object();
                item.add("id", entry.id);
                item.add("name", entry.group + ": " + entry.label);
                item.add("keys", std::move(keys));
                if (entry.scope == Editor::CommandScope::World) { item.add("where", "world view, hierarchy"); }
                if (entry.customized) { item.add("user", true); }
                list.push(std::move(item));
            }
            return reply(Rain::writeJson(list));
        }
        if (commands.find(id) == nullptr) { return fail("No such command: " + id); }
        if (Mcp::boolArgument(arguments, "reset", false)) {
            commands.resetBinding(id);
            return reply("The default keys: " + commands.keys(id));
        }
        if (arguments.isObject() && arguments.find("keys") != nullptr && arguments.find("keys")->isArray()) {
            std::vector<Editor::KeyChord> chords;
            for (const auto &item : arguments.find("keys")->items()) {
                const Editor::KeyChord chord =
                    item.isString() ? Editor::KeyChord::parse(item.getString()) : Editor::KeyChord();
                if (!chord.isSet()) { return fail("Not a key chord: write it as \"cmd-shift-p\", \"f5\""); }
                chords.push_back(chord);
            }
            commands.bind(id, std::move(chords));
            return reply("Bound and written to " + commands.keymapPath().string());
        }
        SystemTools::Unattended unattended;
        if (!commands.run(id)) { return fail("The command does not apply now: nothing to act on"); }
        // What the command set off (a tab, a dialog) is laid out and drawn before the answer.
        return playInput(editor, {InputStep{}, InputStep{}});
    }

} // namespace

void addCommandTool(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "command",
        "The commands of the editor (what the menus, the command palette and the keys run). Without arguments: the "
        "list — id, group, name, the keys, where the key works. With `id`: runs the command the way the palette does, "
        "whatever has the keyboard (`file.save`, `world.play`, `entity.duplicate`, `keymap.open`, …) — prefer it to "
        "pressing keys. With `id` and `keys` (chords as keymap.json writes them: \"cmd-shift-p\", \"f5\"; an empty "
        "array unbinds) or `reset`: changes the keymap instead of running.",
        R"({"type":"object","properties":{)"
        R"("id":{"type":"string"},)"
        R"("keys":{"type":"array","items":{"type":"string"},"description":"Bind these chords to the command."},)"
        R"("reset":{"type":"boolean","description":"Return the command to its default keys."}}})",
        [&editor](const Rain::Value &arguments) { return command(editor, arguments); },
    });
}

} // namespace Panda::McpTools
