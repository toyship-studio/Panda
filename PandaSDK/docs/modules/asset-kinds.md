# A kind of file

A file of a module's own that the editor opens and the game reads.

```cpp
AssetKind kind;
kind.name = "route";
kind.type = AssetKind::idOf("route"); // stands in every .pmeta: never changes
kind.displayName = "Route";
kind.folder = "Routes";
kind.extensions = {".route"};
kind.load = loadRoute;
kind.placeholder = emptyRoute; // instead of a file that cannot be read
kind.save = saveRoute;
extensions.assetKinds.add(std::move(kind));
```

```cpp
Asset *loadRoute(Foundation::AllocatorI *allocator, const path_t &path) {
    const std::unique_ptr<std::istream> file = GameFiles::open(path);
    if (file == nullptr) { return nullptr; }
    return F_NEW(allocator, RouteAsset)(*file);
}
```

- **`GameFiles`**, not `std::ifstream`: in a game the file is inside the pack.
- **The file names other assets?** `encodeReferences` lists them. Without it the game goes out without them.
- The export takes the file as it is. The same `load` reads it there.
- A script changes the asset while the game runs? `GameContext::markRuntimeMutatedAsset(id)`: Stop brings
  the file back.

How it looks in the editor: [Tabs and tools](editor-tools.md).
