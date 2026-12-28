import Foundation
import PackagePlugin

/// Adds to the scripts of a project the source that tells the engine of them: ListScriptsTool
/// writes it, anew when a source changes.
@main
struct ListScripts: BuildToolPlugin {
    func createBuildCommands(context: PluginContext, target: Target) throws -> [Command] {
        guard let target = target as? SourceModuleTarget else { return [] }
        let sources = target.sourceFiles(withSuffix: "swift").map(\.url)
        let list = context.pluginWorkDirectoryURL.appending(path: "Scripts.swift")
        return [
            .buildCommand(
                displayName: "Listing the scripts of \(target.name)",
                executable: try context.tool(named: "ListScriptsTool").url,
                arguments: [list.path] + sources.map(\.path),
                inputFiles: sources,
                outputFiles: [list]
            )
        ]
    }
}
