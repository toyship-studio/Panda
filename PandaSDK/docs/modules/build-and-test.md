# Check a module

Three builds, and a look at it.

```sh
sh scripts/configure_panda_debug.sh
cmake --build cmake-build-debug --parallel --target PandaEditor PandaSmoke PandaRuntime PandaSDK
```

```sh
# The engine without any module: the core must not know yours.
cmake -S . -B cmake-build-nomodules -DPANDA_MODULES=OFF -DBIN_DIRECTORY=$PWD/bin-nomodules
cmake --build cmake-build-nomodules --parallel --target PandaEditor PandaSmoke
```

```sh
# The package for the games, with every language.
PANDA_SDK_LANGUAGES=all sh scripts/build_panda_sdk_release.sh
```

1. **In the editor**: add the component, Play, Stop, Undo, save, open again.
2. **In a game**: [export](../reference/export.md) a small one that uses it.
3. **With the module off** in **Settings → Project → Modules**: the world opens, saves, and has lost nothing.

`PandaSmoke` runs without a window and is what CI runs. It gets a check only for what no scene shows: that
the data of the module comes back from a file as it went in.
