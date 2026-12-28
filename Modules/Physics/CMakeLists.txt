project(PandaPhysics)

set(CMAKE_CXX_STANDARD 20)

# Physics — an engine module (context/plugins.md, context/physics.md): the 2D (box2d) and 3D
# (box3d) worlds as world systems, the body/collider/joint components, the script table and the
# kinematic character. panda_package() (cmake/modules.cmake): STATIC `PandaPhysics` (the engine
# part), `PandaPhysicsEditor` (the inspector sections, the collider outlines and the editor
# settings on PandaEditorKit) and the SDK part (Bamboo/Physics3DAPI.hpp and the rest). The vendored
# solvers are the module's dependencies.
panda_package(STATIC_TARGET PandaPhysics EDITOR_STATIC_TARGET PandaPhysicsEditor)
target_link_libraries(PandaPhysics PUBLIC box2d box3d)
