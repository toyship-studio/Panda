#include "Panda/Renderer/Atmosphere.hpp"

#include "Panda/Assets/Base/AssetImporterBase.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Renderer/FullscreenQuad.hpp"

#include <Miren/Miren.hpp>

#include <algorithm>
#include <cmath>

namespace Panda {

namespace {

    // The air of the Earth, kilometers: the twin of panda/atmosphere.hlsli, where the numbers
    // are told about.
    constexpr double GROUND = 6360.0;
    constexpr double TOP = 6460.0;
    const glm::dvec3 RAYLEIGH(5.802e-3, 13.558e-3, 33.1e-3);
    constexpr double RAYLEIGH_HEIGHT = 8.0;
    constexpr double MIE_SCATTERING = 3.996e-3;
    constexpr double MIE_ABSORPTION = 4.40e-3;
    constexpr double MIE_HEIGHT = 1.2;
    const glm::dvec3 OZONE(0.650e-3, 1.881e-3, 0.085e-3);
    constexpr double OZONE_CENTER = 25.0;
    constexpr double OZONE_HALF_WIDTH = 15.0;
    // Half of the disc of the sun, radians: the light of a setting sun goes out over its height.
    constexpr float SUN_RADIUS = 0.004625f;

    // The air along a ray from the eye to the top of the air: how many kilometers of the air of
    // the ground it amounts to, of each kind.
    struct Columns {
        double molecules = 0.0;
        double haze = 0.0;
        double ozone = 0.0;
    };

    // sine — of the height of the ray over the horizon. The eye stands over the ground, so a ray
    // a little under the horizon still passes over the land.
    Columns columnsAlong(double sine) {
        const double r = GROUND + Atmosphere::EYE_HEIGHT;
        const double toTop = -r * sine + std::sqrt(std::max(r * r * (sine * sine - 1.0) + TOP * TOP, 0.0));
        constexpr int STEPS = 48;
        const double stride = toTop / STEPS;
        Columns columns;
        for (int index = 0; index < STEPS; ++index) {
            const double way = (index + 0.5) * stride;
            const double height = std::max(std::sqrt(r * r + way * way + 2.0 * r * sine * way) - GROUND, 0.0);
            columns.molecules += std::exp(-height / RAYLEIGH_HEIGHT) * stride;
            columns.haze += std::exp(-height / MIE_HEIGHT) * stride;
            columns.ozone += std::max(1.0 - std::abs(height - OZONE_CENTER) / OZONE_HALF_WIDTH, 0.0) * stride;
        }
        return columns;
    }

    glm::vec3 transmittance(const Columns &columns, double haze) {
        const glm::dvec3 depth = RAYLEIGH * columns.molecules +
                                 glm::dvec3((MIE_SCATTERING + MIE_ABSORPTION) * haze * columns.haze) + OZONE * columns.ozone;
        return glm::vec3(glm::exp(-depth));
    }

    float luminance(const glm::vec3 &color) {
        return glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
    }

    // How much of the disc of the sun stands over the horizon.
    float shownOf(const glm::vec3 &toSun) {
        return glm::smoothstep(-SUN_RADIUS, SUN_RADIUS, std::asin(glm::clamp(toSun.y, -1.f, 1.f)));
    }

} // namespace

float Atmosphere::sunAboveAir() {
    static const float scale = 1.f / luminance(transmittance(columnsAlong(1.0), 1.0));
    return scale;
}

glm::vec3 Atmosphere::sunThroughAir(const AtmosphereSettings &settings, const glm::vec3 &toSun) {
    const float shown = shownOf(toSun);
    if (shown <= 0.f) { return glm::vec3(0.f); }
    const double sine = glm::clamp(toSun.y, -1.f, 1.f);
    return transmittance(columnsAlong(sine), std::max(settings.haze, 0.f)) * (shown * sunAboveAir());
}

glm::vec3 Atmosphere::groundLight(const AtmosphereSettings &settings, const glm::vec3 &toSun, const glm::vec3 &light) {
    const float sine = glm::clamp(toSun.y, -1.f, 1.f);
    if (sine <= 0.f) { return glm::vec3(0.f); }
    const double haze = std::max(settings.haze, 0.f);
    const Columns columns = columnsAlong(sine);
    // The sky over the land is the share of the sunlight the air scattered on its way and sent
    // down: half of what the molecules scattered, most of what the haze did — it scatters
    // forward (the clear sky of Bird and Hulstrom). What the ozone and the haze took for
    // themselves is gone from it.
    const glm::vec3 byMolecules = glm::vec3(1.0 - glm::exp(-RAYLEIGH * columns.molecules));
    const float byHaze = static_cast<float>(1.0 - std::exp(-MIE_SCATTERING * haze * columns.haze));
    const glm::vec3 kept = glm::vec3(glm::exp(-(OZONE * columns.ozone + glm::dvec3(MIE_ABSORPTION * haze * columns.haze))));
    const glm::vec3 sky = kept * (0.5f * byMolecules + 0.84f * byHaze) * sunAboveAir();
    const glm::vec3 ground = glm::clamp(glm::vec3(settings.ground.r, settings.ground.g, settings.ground.b), 0.f, 1.f);
    return ground * light * (sunThroughAir(settings, toSun) + sky) * sine;
}

namespace {

    constexpr uint16_t TRANSMITTANCE_WIDTH = 256; // ATMOSPHERE_TRANSMITTANCE_SIZE of the include
    constexpr uint16_t TRANSMITTANCE_HEIGHT = 64;
    constexpr uint16_t SCATTERING_SIZE = 32; // ATMOSPHERE_SCATTERING_SIZE
    constexpr uint16_t MAP_WIDTH = 512;
    constexpr uint16_t MAP_HEIGHT = 256;

    // How far the sun goes before the map is drawn again (the chord between the two directions:
    // a twentieth of a degree), and before the light of a high sun is baked again (half a
    // degree). Under LOW_SUN (the sine of 10 degrees) the sky changes fast: its light follows
    // every redraw.
    constexpr float SKY_STEP = 0.00087f;
    constexpr float LIGHT_STEP = 0.0087f;
    constexpr float LOW_SUN = 0.17f;

    // The block of the three passes (atmosphere_*.frag): float4 registers only.
    struct PassUbo {
        glm::vec4 airParams;    // x — the haze, y — the height of the eye over the ground, km
        glm::vec4 groundAlbedo; // rgb — what the ground gives back
        glm::vec4 toSun;        // xyz — toward the sun
        glm::vec4 sunLight;     // rgb — the sun above the air
        glm::vec4 groundLight;  // rgb — what the ground under the horizon sends to the eye
    };

    Miren::TextureHandle makeTable(uint16_t width, uint16_t height) {
        Miren::TextureCreate create;
        create.m_width = width;
        create.m_height = height;
        create.m_format = Miren::TextureFormat::RGBA16F;
        create.m_minFiltering = Miren::LINEAR;
        create.m_magFiltering = Miren::LINEAR;
        create.m_wrap = Miren::CLAMP;
        return Miren::createTexture(create);
    }

    Miren::FrameBufferHandle targetOf(Miren::TextureHandle texture) {
        Miren::FrameBufferAttachment attachments[] = {texture};
        return Miren::createFrameBuffer(Miren::FrameBufferSpecification(attachments, 1));
    }

    Miren::ProgramHandle passProgram(const char *fragment) {
        return Miren::createProgram(AssetImporterBase::loadShaderProgram("default-shaders/postprocess.vert", fragment));
    }

    // A color that is not the other one any more: by half a percent of the brighter of the two.
    bool differs(const glm::vec3 &a, const glm::vec3 &b) {
        const glm::vec3 scale = glm::max(glm::abs(a), glm::abs(b));
        return glm::any(glm::greaterThan(glm::abs(a - b), scale * 0.005f + 1.0e-6f));
    }

} // namespace

struct AtmosphereSky::Sky {
    Miren::ProgramHandle transmittanceProgram = passProgram("default-shaders/atmosphere_transmittance.frag");
    Miren::ProgramHandle scatteringProgram = passProgram("default-shaders/atmosphere_scattering.frag");
    Miren::ProgramHandle mapProgram = passProgram("default-shaders/atmosphere_sky.frag");
    FullscreenQuad quad;
    Miren::TextureHandle transmittance = makeTable(TRANSMITTANCE_WIDTH, TRANSMITTANCE_HEIGHT);
    Miren::TextureHandle scattering = makeTable(SCATTERING_SIZE, SCATTERING_SIZE);
    AssetRef<TextureAsset> map;
    Miren::FrameBufferHandle transmittanceTarget = targetOf(transmittance);
    Miren::FrameBufferHandle scatteringTarget = targetOf(scattering);
    Miren::FrameBufferHandle mapTarget;
    // What the textures hold.
    bool drawn = false;
    float haze = 0.f;
    glm::vec3 ground = glm::vec3(0.f);
    glm::vec3 toSun = glm::vec3(0.f, 1.f, 0.f);
    glm::vec3 light = glm::vec3(0.f);
    glm::vec3 litToSun = glm::vec3(0.f, 1.f, 0.f); // the sun of the map its light was last told to follow
    uint32_t lightVersion = 0;

    Sky() {
        Miren::TextureCreate create;
        create.m_width = MAP_WIDTH;
        create.m_height = MAP_HEIGHT;
        create.m_format = Miren::TextureFormat::RGBA16F;
        create.m_minFiltering = Miren::LINEAR;
        create.m_magFiltering = Miren::LINEAR;
        create.m_wrap = Miren::REPEAT; // the seam of an environment map is along u
        map = GameContext::getAssetHandler()->createRuntimeAsset<TextureAsset>(create);
        mapTarget = targetOf(map->getMirenHandle());
    }

    ~Sky() {
        Miren::deleteFrameBuffer(transmittanceTarget);
        Miren::deleteFrameBuffer(scatteringTarget);
        Miren::deleteFrameBuffer(mapTarget);
        Miren::deleteTexture(transmittance);
        Miren::deleteTexture(scattering);
        Miren::deleteProgram(transmittanceProgram);
        Miren::deleteProgram(scatteringProgram);
        Miren::deleteProgram(mapProgram);
    }

    void pass(Miren::FrameBufferHandle target, uint16_t width, uint16_t height, Miren::ProgramHandle program, const PassUbo &block) {
        const Miren::ViewId view = Miren::addView({
            .frameBuffer = target,
            .viewport = Miren::Rect(0, 0, width, height),
        });
        Miren::setState(0);
        Miren::addInputUniformBuffer("ATMOSPHERE_PASS", &block, sizeof(block));
        if (program.id != transmittanceProgram.id) { Miren::addInputTexture("transmittanceTable", transmittance); }
        if (program.id == mapProgram.id) { Miren::addInputTexture("scatteringTable", scattering); }
        quad.submit(view, program);
    }
};

AtmosphereSky::AtmosphereSky() = default;
AtmosphereSky::~AtmosphereSky() = default;

void AtmosphereSky::release() {
    m_sky.reset();
}

const AssetRef<TextureAsset> &AtmosphereSky::map() const {
    static const AssetRef<TextureAsset> none;
    return m_sky ? m_sky->map : none;
}

uint32_t AtmosphereSky::lightVersion() const {
    return m_sky ? m_sky->lightVersion : 0;
}

void AtmosphereSky::update(const AtmosphereSettings &settings, const glm::vec3 &toSun, const glm::vec3 &light) {
    if (!m_sky) { m_sky = std::make_unique<Sky>(); }
    Sky &sky = *m_sky;
    const float haze = std::max(settings.haze, 0.f);
    const glm::vec3 ground = glm::clamp(glm::vec3(settings.ground.r, settings.ground.g, settings.ground.b), 0.f, 1.f);
    const bool hazeChanged = !sky.drawn || haze != sky.haze;
    const bool airChanged = hazeChanged || ground != sky.ground;
    const bool lightChanged = differs(light, sky.light);
    if (!airChanged && !lightChanged && glm::distance(toSun, sky.toSun) <= SKY_STEP) { return; }

    PassUbo block{};
    block.airParams = glm::vec4(haze, Atmosphere::EYE_HEIGHT, 0.f, 0.f);
    block.groundAlbedo = glm::vec4(ground, 0.f);
    block.toSun = glm::vec4(toSun, 0.f);
    block.sunLight = glm::vec4(light * Atmosphere::sunAboveAir(), 0.f);
    block.groundLight = glm::vec4(Atmosphere::groundLight(settings, toSun, light), 0.f);
    // In the order they read one another: the map sums along its rays what the tables hold.
    if (hazeChanged) {
        sky.pass(sky.transmittanceTarget, TRANSMITTANCE_WIDTH, TRANSMITTANCE_HEIGHT, sky.transmittanceProgram, block);
    }
    if (airChanged) { sky.pass(sky.scatteringTarget, SCATTERING_SIZE, SCATTERING_SIZE, sky.scatteringProgram, block); }
    sky.pass(sky.mapTarget, MAP_WIDTH, MAP_HEIGHT, sky.mapProgram, block);
    sky.drawn = true;
    sky.haze = haze;
    sky.ground = ground;
    sky.toSun = toSun;
    sky.light = light;
    if (airChanged || lightChanged || glm::distance(toSun, sky.litToSun) > (toSun.y < LOW_SUN ? SKY_STEP : LIGHT_STEP)) {
        sky.litToSun = toSun;
        sky.lightVersion++;
    }
}

} // namespace Panda
