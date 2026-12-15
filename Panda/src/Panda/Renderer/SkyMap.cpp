#include "Panda/Renderer/SkyMap.hpp"

#include "Panda/Assets/MaterialAsset.hpp"
#include "Panda/Assets/StaticResources.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Renderer/ShaderInterface/ShaderBlocks.hpp"

#include <Foundation/GraphicsAPI.hpp>
#include <Miren/Miren.hpp>

#include <algorithm>

namespace Panda {

namespace {

    // A texel of the map is a third of a degree: what a mirror shows of the sky (a view shows the
    // sky itself, at the size of its pixels). The last mip is 4 × 2.
    constexpr uint16_t MAP_WIDTH = 1024;
    constexpr uint16_t MAP_HEIGHT = 512;
    constexpr uint8_t MAP_MIPS = 8;

    // How far the sun goes before the map is drawn again (the chord between the two directions:
    // a twentieth of a degree), and before the light of a high sun is baked again (half a
    // degree). Under LOW_SUN (the sine of 10 degrees) the sky changes fast: its light follows
    // every redraw.
    constexpr float SKY_STEP = 0.00087f;
    constexpr float LIGHT_STEP = 0.0087f;
    constexpr float LOW_SUN = 0.17f;

    // A color that is not the other one any more: by half a percent of the brighter of the two.
    bool differs(const glm::vec3 &a, const glm::vec3 &b) {
        const glm::vec3 scale = glm::max(glm::abs(a), glm::abs(b));
        return glm::any(glm::greaterThan(glm::abs(a - b), scale * 0.005f + 1.0e-6f));
    }

    // The quad the map is drawn with: its corners are (u, v, 0) of the map, the vertex of a sky
    // (panda/sky.hlsli) passes them on as the ray, and the matrix of the pass puts them where
    // that place of the map is in the target — at the top on D3D and Metal, at the bottom on GL.
    glm::mat4 mapToTarget() {
        const float flip = Foundation::ACTIVE_GRAPHICS_TRAITS.originBottomLeft ? 1.f : -1.f;
        glm::mat4 matrix(1.f);
        matrix[0][0] = 2.f;
        matrix[1][1] = 2.f * flip;
        matrix[3][0] = -1.f;
        matrix[3][1] = -flip;
        matrix[3][2] = 0.5f;
        return matrix;
    }

} // namespace

struct SkyMap::Target {
    AssetRef<TextureAsset> map;
    Miren::FrameBufferHandle frameBuffer;
    Miren::VertexBufferHandle vertexBuffer;
    Miren::IndexBufferHandle indexBuffer;
    // What the map holds.
    bool drawn = false;
    uint64_t material = 0; // its serial
    uint64_t stamp = 0;
    SkySunData sun;
    glm::vec3 litSun = glm::vec3(0.f, 1.f, 0.f); // the sun the light of the map was last told to follow
    bool pendingLight = false;                    // drawn in this frame: its light is baked in the next one
    uint32_t lightVersion = 0;

    Target() {
        Miren::TextureCreate create;
        create.m_width = MAP_WIDTH;
        create.m_height = MAP_HEIGHT;
        create.m_numMips = MAP_MIPS;
        create.m_format = Miren::TextureFormat::RGBA16F;
        create.m_minFiltering = Miren::LINEAR_MIPMAP_LINEAR;
        create.m_magFiltering = Miren::LINEAR;
        create.m_wrap = Miren::REPEAT; // the seam of an environment map is along u
        map = GameContext::getAssetHandler()->createRuntimeAsset<TextureAsset>(create);
        Miren::FrameBufferAttachment attachments[] = {map->getMirenHandle()};
        frameBuffer = Miren::createFrameBuffer(Miren::FrameBufferSpecification(attachments, 1));

        Miren::VertexBufferLayoutData layoutData;
        layoutData.pushVec3(); // the position of a sky vertex (SkyVertex of panda/sky.hlsli)
        const Miren::VertexLayoutHandle layout = Miren::createVertexLayout(layoutData);
        const float corners[12] = {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 1.f, 0.f, 0.f, 1.f, 0.f};
        const uint32_t indices[6] = {0, 1, 2, 2, 3, 0};
        vertexBuffer =
            Miren::createVertexBuffer(Foundation::Memory::copying(corners, sizeof(corners)), sizeof(corners), layout);
        indexBuffer = Miren::createIndexBuffer(
            Foundation::Memory::copying(indices, sizeof(indices)), Miren::BufferElementType::UnsignedInt, 6
        );
    }

    ~Target() {
        Miren::deleteFrameBuffer(frameBuffer);
        Miren::deleteVertexBuffer(vertexBuffer);
        Miren::deleteIndexBuffer(indexBuffer);
    }

    // The sky draws every texel of the map with its own fields and the sun; of the scene it gets
    // no map and no light (the map is what it draws).
    void draw(MaterialAsset &sky, Miren::ProgramHandle program, const SkySunData &light) {
        const Miren::ViewId view = Miren::addView({
            .frameBuffer = frameBuffer,
            .viewport = Miren::Rect(0, 0, MAP_WIDTH, MAP_HEIGHT),
        });
        Miren::setState(0);
        sky.bindFields();
        bindBlock(DrawUbo{mapToTarget(), glm::mat4(1.f)});
        bindBlock(SkyUbo::from(light, true));
        bindBlock(EnvironmentUbo{});
        Miren::addInputTexture("environmentMap", StaticResources::blackTexture->getMirenHandle());
        Miren::addInputTexture("environmentLighting", StaticResources::blackTexture->getMirenHandle());
        Miren::setVertexBuffer(vertexBuffer);
        Miren::setIndexBuffer(indexBuffer, 0, 6);
        Miren::submit(view, program);
        map->generateMips(); // after the frame: the next one bakes its light
    }
};

SkyMap::SkyMap() = default;
SkyMap::~SkyMap() = default;

void SkyMap::release() {
    m_target.reset();
}

const AssetRef<TextureAsset> &SkyMap::map() const {
    static const AssetRef<TextureAsset> none;
    return m_target ? m_target->map : none;
}

uint32_t SkyMap::lightVersion() const {
    return m_target ? m_target->lightVersion : 0;
}

void SkyMap::update(MaterialAsset &material, const SkySunData &sun) {
    if (!m_target) { m_target = std::make_unique<Target>(); }
    Target &target = *m_target;
    // The map drawn in the last frame has its mips now: its light may be baked.
    if (target.pendingLight) {
        target.pendingLight = false;
        target.lightVersion++;
    }
    AssetRef<ShaderAsset> shader = material.getShaderAsset();
    const Miren::ProgramHandle program = shader ? shader->getMirenHandle() : Miren::ProgramHandle();
    if (!program.isValid()) { return; } // a shader that did not compile: the map stays what it was
    const uint64_t stamp = material.drawStamp();
    const bool skyChanged = !target.drawn || target.material != material.serial() || target.stamp != stamp;
    const bool sunChanged = sun.present != target.sun.present || differs(sun.light, target.sun.light) ||
                            differs(glm::vec3(sun.intensity), glm::vec3(target.sun.intensity));
    if (!skyChanged && !sunChanged && glm::distance(sun.direction, target.sun.direction) <= SKY_STEP) { return; }
    target.draw(material, program, sun);
    target.drawn = true;
    target.material = material.serial();
    target.stamp = stamp;
    target.sun = sun;
    const float step = sun.direction.y < LOW_SUN ? SKY_STEP : LIGHT_STEP;
    if (skyChanged || sunChanged || glm::distance(sun.direction, target.litSun) > step) {
        target.litSun = sun.direction;
        target.pendingLight = true;
    }
}

} // namespace Panda
