// Run by the plugin ListScripts: writes the source that tells the engine of the scripts of a project.
//
//     ListScriptsTool <the source to write> <a source of the project>…
//
// A script is a class of the sources that derives from Script, or from a class that is one:
// `final class Rotator: Script`. It is found by its declaration, wherever that stands in a file.

import Foundation

struct Declaration {
    let name: String
    let base: String

    /// The classes a source declares with a base.
    static func all(in source: String) -> [Declaration] {
        let tokens = SourceText(source).tokens
        return tokens.indices.compactMap { index in
            guard tokens[index] == "class", index + 3 < tokens.count, tokens[index + 2] == ":" else { return nil }
            var base = tokens[index + 3]
            var next = index + 4
            while next + 1 < tokens.count, tokens[next] == "." {
                base += "." + tokens[next + 1]
                next += 2
            }
            return Declaration(name: tokens[index + 1], base: base)
        }
    }
}

let arguments = Array(CommandLine.arguments.dropFirst())
let declarations = try arguments.dropFirst().flatMap { path in
    Declaration.all(in: try String(contentsOfFile: path, encoding: .utf8))
}

// From Script down: a class is a script when its base is one.
var scripts: Set<String> = []
var found = [""]
while !found.isEmpty {
    found = declarations.filter { declaration in
        !scripts.contains(declaration.name)
            && (["Script", "Bamboo.Script"].contains(declaration.base) || scripts.contains(declaration.base))
    }.map(\.name)
    scripts.formUnion(found)
}

let list = """
    // Written by the build of the scripts (the plugin ListScripts of the PandaSDK): the script classes of
    // the project, told to the engine when it takes the library. Not edited by hand.

    import Bamboo

    @_cdecl("pandaRegisterScripts")
    public func _pandaRegisterScripts() {
        MainActor.assumeIsolated {
    \(scripts.sorted().map { "        Script.register(\($0).self)\n" }.joined())    }
    }

    """
// Written when it is another one: what is compiled from it is left alone otherwise.
if (try? String(contentsOfFile: arguments[0], encoding: .utf8)) != list {
    try list.write(toFile: arguments[0], atomically: true, encoding: .utf8)
}
