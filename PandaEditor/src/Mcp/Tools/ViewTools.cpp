#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"
#include "Project/Loader/AssetHandlerEditor.hpp"
#include "Project/System/SystemTools.hpp"
#include "UI/EditorController.hpp"

namespace Panda::McpTools {

namespace {

    Mcp::PendingResult camera(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor)) { return noProject(); }
        CameraController &controller = editor.viewports().cameraController();
        double values[3];
        if (arguments.find("position") != nullptr) {
            if (!Mcp::numbersArgument(arguments, "position", values, 3)) {
                return fail("position is an array of three numbers: [x, y, z]");
            }
            controller.setPosition(glm::vec3(values[0], values[1], values[2]));
        }
        if (arguments.find("target") != nullptr) {
            if (!Mcp::numbersArgument(arguments, "target", values, 3)) {
                return fail("target is an array of three numbers: [x, y, z]");
            }
            controller.lookAt(glm::vec3(values[0], values[1], values[2]));
        }
        return reply(Rain::writeJson(cameraValue(editor)));
    }

    Mcp::PendingResult showSettings(Editor::EditorController &controller, const std::string &page) {
        if (page == "close") {
            controller.closeAuxiliaryWindow();
            return reply("The second window is closed.");
        }
        if (page == "project") {
            controller.openSettings(SettingsScope::Project);
        } else if (page == "editor") {
            controller.openSettings(SettingsScope::Editor);
        } else if (page == "keymap") {
            controller.openKeymap();
        } else {
            return fail("settings is \"project\", \"editor\", \"keymap\" or \"close\"");
        }
        return reply("The Settings window is open: shoot it with the `settings` view.");
    }

    Mcp::PendingResult showAsset(EditorLayer &editor, const path_t &file) {
        auto *handler = AssetHandlerEditor::current();
        const AssetId id = handler != nullptr ? handler->getAssetId(file) : AssetId(0);
        if (!id) {
            return fail("Not an asset of the project: " + file.string() + " (a new file becomes one after `reload`)");
        }
        editor.controller()->openAsset(id);
        return reply("The asset is open in its tab.");
    }

    Mcp::PendingResult showEntity(EditorLayer &editor, const std::string &name) {
        Entity found = editor.shownWorld()->findByTag(name.c_str());
        if (!found.isValid()) { return fail("No entity is named " + name); }
        editor.controller()->selectEntity(found.getId());
        return reply("The entity is selected: the inspector of the world tab shows it.");
    }

    Mcp::PendingResult show(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor) || !editor.controller()) { return noProject(); }
        SystemTools::Unattended unattended;
        if (const std::string panel = Mcp::stringArgument(arguments, "panel"); !panel.empty()) {
            if (!editor.controller()->showPanel(panel)) { return fail("No such panel: " + panel); }
            return reply("The panel is in front.");
        }
        if (const std::string page = Mcp::stringArgument(arguments, "settings"); !page.empty()) {
            return showSettings(*editor.controller(), page);
        }
        if (const std::string asset = Mcp::stringArgument(arguments, "asset"); !asset.empty()) {
            return showAsset(editor, inProject(editor, asset));
        }
        if (const std::string entity = Mcp::stringArgument(arguments, "entity"); !entity.empty()) {
            return showEntity(editor, entity);
        }
        return fail("Say what to show: panel, settings, asset or entity");
    }

} // namespace

void addViewTools(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "camera",
        "The editor camera of the World view. Without arguments answers where it is; `position` moves it, `target` "
        "turns it to look at a point. World space, meters, Y up. The camera of the game is an entity of the world: it "
        "is edited in the world file.",
        R"({"type":"object","properties":{)"
        R"("position":{"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3,"description":"[x, y, z] of the camera."},)"
        R"("target":{"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3,"description":"[x, y, z] of the point to look at."}}})",
        [&editor](const Rain::Value &arguments) { return camera(editor, arguments); },
    });
    server.addTool({
        "show",
        "Brings a part of the editor in front, as a click of the user would, so that a `screenshot` of the `window` "
        "shows it. One of: `panel` — a panel by its id (hierarchy and inspector are the columns of the world tab); "
        "`settings` — the settings; `asset` — opens an asset as a double click does: a world in its world tab, an "
        "asset with a form in its tab (a material with its preview, a texture, a mesh); `entity` — selects an entity "
        "of the active world by its name: the inspector of the world tab shows it.",
        R"({"type":"object","properties":{)"
        R"("panel":{"type":"string","enum":["hierarchy","inspector","contentBrowser","output","build","statistics","profiler"]},)"
        R"("settings":{"type":"string","enum":["project","editor","keymap","close"],"description":"project, editor, keymap: a page of the Settings window (a window of its own). close: closes the second window of the editor — Settings or Export Game (the command export.open opens that one)."},)"
        R"("asset":{"type":"string","description":"The file of the asset, relative to the project folder (Assets/Materials/gold.mat)."},)"
        R"("entity":{"type":"string","description":"The name of the entity."}}})",
        [&editor](const Rain::Value &arguments) { return show(editor, arguments); },
    });
}

} // namespace Panda::McpTools
