project(PandaParticles)

set(CMAKE_CXX_STANDARD 20)

# Particles — an engine module (context/plugins.md, context/particles.md), built from scratch on the
# registries without edits to the core. panda_package() (cmake/modules.cmake): STATIC
# `PandaParticles` (the engine part: component, system, resources, shaders from
# engine/resources/particles-shaders) and `PandaParticlesEditor` (an inspector section on
# PandaEditorKit).
panda_package(STATIC_TARGET PandaParticles EDITOR_STATIC_TARGET PandaParticlesEditor)
