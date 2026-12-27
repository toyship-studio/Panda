# In the other languages

You write the API once, in C++. C, Swift, Rust and Zig get it by themselves.

```json
// sdk/bindings.json
{
    "headers": ["Bamboo/BeaconAPI.hpp"],
    "handles": ["RouteHandle"]
}
```

- **`headers`**: every public header of the `sdk` part. A forgotten one stops the build and says its name.
- **`handles`**: the types made by `BAMBOO_ASSET_HANDLE`.

Write a function with what every language has: numbers, `bool`, texts, enums, handles, `Vec3`, a
`std::vector` or a `std::optional` of those, a `std::function`. Another type stops the build too.

Check the headers in seconds, without building anything:

```sh
cmake -S . -B cmake-build-rules -DPANDA_SDK_LANGUAGES=c
cmake --build cmake-build-rules --target BambooApiDescription
```

The rest of the rules: `PandaUI/bindings/api/README.md`.
