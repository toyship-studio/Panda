# Saves

A game has one folder of its own. What you write there is there tomorrow.

<div class="langs">

```cpp
const std::string folder = ApplicationAPI::getPersistentDataPath();
std::ofstream(folder + "/best.txt") << best;
```

```c
char path[1024];
BBString folder = bamboo_application_api_get_persistent_data_path();
snprintf(path, sizeof path, "%s/best.txt", folder.bytes);
bamboo_string_release(folder);

FILE *file = fopen(path, "w");
if (file) { fprintf(file, "%d", best), fclose(file); }
```

```swift
let file = ApplicationAPI.getPersistentDataPath() + "/best.txt" // import Foundation
try? String(best).write(toFile: file, atomically: true, encoding: .utf8)
```

```rust
let folder = std::path::PathBuf::from(ApplicationAPI::get_persistent_data_path());
let _ = std::fs::write(folder.join("best.txt"), best.to_string());
```

```zig
const folder = c.bamboo_application_api_get_persistent_data_path();
defer c.bamboo_string_release(folder);
var room: [1024]u8 = undefined;
const path = try std.fmt.bufPrint(&room, "{s}/best.txt", .{folder.bytes[0..folder.length]});

const io = std.Io.Threaded.global_single_threaded.io();
try std.Io.Dir.cwd().writeFile(io, .{ .sub_path = path, .data = best });
```

</div>

| | |
|---|---|
| in the editor | `.Panda/SaveData` of the project |
| macOS | `~/Library/Application Support/<Game>/SaveData` |
| Windows | `%APPDATA%\<Game>\SaveData` |
| iOS | `Documents/SaveData` of the app |

Save when the game is put aside: `onApplicationPause(true)`. A phone may never call `shutdown`.
