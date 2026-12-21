# Miren

Miren is the renderer of the Panda engine: one small API in C++ over Metal, Direct3D 11 and
OpenGL — resources named by handles, a frame said anew every time as views and the draws
submitted to them, and a render thread that does the work of the graphics API. It draws into the
graphics context of a [Fern](https://github.com/toyship-studio/Fern) window and knows nothing of
scenes, materials or cameras: those belong to who draws.

Miren lives in the [Panda](https://github.com/toyship-studio/Panda) engine repository;
[toyship-studio/Miren](https://github.com/toyship-studio/Miren) is its read-only mirror. Issues and
pull requests go to the engine repository.

<img src="Cube.png" alt="The cube of the example" style="width:720px;"/>

## What is in it

- **Three renderers behind one API** (`Miren/Miren.hpp`): Metal on macOS and iOS, Direct3D 11 on
  Windows, OpenGL 3.3 on every desktop and OpenGL ES 3 on iOS. A build draws with one of them —
  the graphics API its Fern is configured for.
- **Resources by handle**: programs of a vertex and a fragment shader; textures — 2D, cube and
  3D, sRGB, depth with a comparison sampler, BC7, with mips made or given; vertex and index
  buffers that are static, dynamic, or transient for one frame; vertex layouts; framebuffers of
  up to five attachments. The transient buffers are one of each for the whole frame, and an
  allocation is not checked: who may ask for much asks first what is left
  (`availTransientVertexBuffer`, `availTransientIndexBuffer`). Memory given to a creation changes
  hands with the call, also when no handle is left to give.
- **A frame of views**: a view is a pass — its target, its viewport and what entering it erases.
  Views are made every frame and run in the order they were made. A draw is the state, the
  buffers and the inputs set before `submit(view, program)`; nothing is carried over from the
  draw before it.
- **Inputs by name**: a uniform block and a texture are given by the name the shader calls them,
  for one draw or for every draw of a view.
- **Draw state**: the depth test with or without the write, face culling, blending, wireframe,
  no color write, a scissor rectangle, a depth bias, instancing from a second vertex stream.
- **Reading back**: a framebuffer attachment or a texture into memory of the caller, a frame or
  two later, without stopping the renderer.
- **Two threads**: the calls record commands on the thread of the application; `frame()` hands
  them to the render thread and waits for the frame before.

Miren draws no text and no controls: [PandaUI](https://github.com/toyship-studio/PandaUI), the UI
library of the engine, has a backend on Fern and Miren for that (`backends/fern-miren`).

## A frame

```cpp
Fern::initialize();
Fern::Window *window =
    Fern::createWindow("Miren", Fern::Rect(120, 120, 800, 500), Fern::WindowState::WindowStateNormal);
Miren::initialize(window->getDrawingContext());

// Made once: the program, the texture, the layout and the buffers (Examples/Cube.cpp).

while (open) {
    Fern::pollEvents();
    // ... the events of the window ...

    // An invalid framebuffer handle is the back buffer of the window.
    const Miren::ViewId view = Miren::addView({
        .frameBuffer = Miren::FrameBufferHandle(),
        .viewport = Miren::Rect(0, 0, width, height),
        .clearColor = 0x1e2430ff,
    });
    Miren::addInputUniformBuffer("UBO_VERT", &uniforms, sizeof(uniforms));
    Miren::addInputTexture("albedo", texture);
    Miren::setState(MIREN_STATE_DEPTH_TEST | MIREN_STATE_CULL_FACE);
    Miren::setVertexBuffer(vertexBuffer);
    Miren::setIndexBuffer(indexBuffer, 0, indexCount);
    Miren::submit(view, program);

    Miren::frame();
}

Miren::terminate();
Fern::disposeWindow(window);
Fern::terminate();
```

[Examples/Cube.cpp](Examples/Cube.cpp) is the whole program: a turning cube with a texture, a
color per side and a light, and the same frame drawn into a texture and read back into a file.

## Shaders

A program is made of shader text in the language of the graphics API the build draws with: HLSL
for Direct3D 11, which compiles it when the program is made; the Metal Shading Language for
Metal; GLSL 330 for OpenGL and GLSL ES 300 for OpenGL ES. `Foundation::ACTIVE_GRAPHICS_API` says
which one a build needs.

What a shader has to keep to, in every language:

- A vertex attribute takes its place by the order of the layout: the first element pushed into a
  `VertexBufferLayoutData` is the first input the vertex shader declares (location 0).
- A uniform block is found by its name — `cbuffer UBO_VERT` in HLSL is the `"UBO_VERT"` of
  `addInputUniformBuffer`. The bytes given are the block as the shader lays it out: a block of
  `float4` and `float4x4` fields is laid out the same in every language. Matrices are
  column-major and multiply a column vector.
- A texture is found by its name too, and its sampler is called `<name>Sampler`: `Texture2D
  albedo` with `SamplerState albedoSampler`. How it is filtered and wrapped is said when the
  texture is created.
- The front of a triangle is counter-clockwise, and the viewport of a view starts at the bottom
  left, in every API. A view that names no viewport covers its target, as large as the target
  is when the view is drawn — the texture of its framebuffer, or the back buffer of its window
  in pixels — whatever the view before it had. The scissor of a draw is counted the same way —
  in pixels of the target, not of the viewport: whoever draws into a view somebody else made
  asks where its viewport is (`getViewport`). The zero rectangle is no scissor; a draw nothing
  of which is in sight is not submitted. What differs is told by
  `Foundation::ACTIVE_GRAPHICS_TRAITS`: the depth
  after the projection is -1..1 in OpenGL and 0..1 elsewhere, and a texture that was drawn into
  starts at its bottom row in OpenGL and at its top row elsewhere.

The engine writes every shader once, in HLSL, and cooks the rest: slangc makes SPIR-V of it and
SPIRV-Cross makes the GLSL and the MSL (`MirenTools` of the engine repository). The cube of the
example was made so: [Examples/shaders](Examples/shaders) holds the source and what came out of
it, which is also what hand-written text of those languages has to look like to Miren.

## Building

Miren needs CMake 3.22 or newer and a C++20 compiler. The folder builds on its own:
[Fern](https://github.com/toyship-studio/Fern) is fetched from its mirror when it is configured
and brings Foundation (a folder of it), [PandaAsync](https://github.com/toyship-studio/PandaAsync)
and, on Linux, GLFW. Linux also needs
the development packages of X11, OpenGL and libcurl (Debian and Ubuntu: `libx11-dev libxrandr-dev
libxinerama-dev libxcursor-dev libxi-dev libxext-dev libgl1-mesa-dev libcurl4-openssl-dev`).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/Examples/MirenCubeExample
./build/Examples/MirenCubeExample --screenshot cube.bmp
```

In another CMake project, add the folder or fetch the mirror and link the `Miren` target:

```cmake
include(FetchContent)
FetchContent_Declare(Miren GIT_REPOSITORY https://github.com/toyship-studio/Miren.git GIT_TAG main)
FetchContent_MakeAvailable(Miren)
target_link_libraries(MyApp PRIVATE Miren)
```

| Option | What it does | Default |
| --- | --- | --- |
| `FERN_GRAPHICS_API` | The graphics API of the build, an option of Fern: `Metal`, `D3D11` or `OpenGL` | the native one: Metal on Apple systems, D3D11 on Windows, OpenGL on Linux |
| `MIREN_BUILD_EXAMPLES` | Builds `Examples/` | on when the folder is the top-level project |
| `PANDA_MIRROR_REF` | The branch or tag of the neighbour mirrors | `main` |

A project that already has the targets `Fern` or `glad` keeps its own.

## Status

Miren is the renderer the engine and its editor draw with on macOS, iOS, Windows and Linux, and it
grows with them: the API changes when the engine needs it to. Its sizes are fixed when it is
built (`Miren/Config.hpp`: the numbers of buffers, textures, views and draws of a frame). Its smoke
test — a shadow map read through a comparison sampler, a 3D texture — cooks its shaders with the
tools of the engine and lives in the engine repository (`Smoke/` is not built here).

## License

Miren is licensed under the MIT License: [LICENSE.txt](LICENSE.txt). `Vendor/glad` holds the
OpenGL loader generated by glad — public domain, WTFPL or CC0 at the user's choice — with the
platform header of Khronos, whose notice is at its top.
