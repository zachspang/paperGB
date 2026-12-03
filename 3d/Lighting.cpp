#include "Lighting.h"

#include "Assets.h"

#include <filament/ColorGrading.h>
#include <filament/Engine.h>
#include <filament/IndirectLight.h>
#include <filament/LightManager.h>
#include <filament/Scene.h>
#include <filament/Skybox.h>
#include <filament/Texture.h>
#include <filament/ToneMapper.h>
#include <filament/View.h>
#include <image/Ktx1Bundle.h>
#include <ktxreader/Ktx1Reader.h>
#include <utils/EntityManager.h>

#include <iostream>

using namespace filament;
using namespace filament::math;

static constexpr const char* IBL_FILE = "studio_ibl.ktx";

Lighting::Lighting(Engine& engine, Scene& scene, View& view, const LightingSettings& settings)
    : engine(engine), scene(scene), view(view)
{
    // Environment lighting from a prefiltered cubemap with spherical harmonics for irradiance.
    std::vector<uint8_t> iblData = readFile(assetPath(IBL_FILE));
    if (!iblData.empty())
    {
        auto* bundle = new image::Ktx1Bundle(iblData.data(), (uint32_t)iblData.size());
        float3 harmonics[9];
        bool hasHarmonics = bundle->getSphericalHarmonics(harmonics);

        // createTexture takes ownership of the bundle.
        iblTexture = ktxreader::Ktx1Reader::createTexture(&engine, bundle, false);

        IndirectLight::Builder builder;
        builder.reflections(iblTexture).intensity(settings.iblIntensity);
        if (hasHarmonics)
            builder.irradiance(3, harmonics);
        indirectLight = builder.build(engine);
        scene.setIndirectLight(indirectLight);
    }
    else
    {
        std::cerr << "Missing environment map: " << assetPath(IBL_FILE) << "\n";
    }

    // Shadow-casting key light.
    sun = utils::EntityManager::get().create();
    LightManager::ShadowOptions shadowOptions;
    shadowOptions.mapSize = settings.shadowMapSize;
    LightManager::Builder(LightManager::Type::SUN)
        .direction(normalize(settings.sunDirection))
        .color(settings.sunColor)
        .intensity(settings.sunIntensity)
        .castShadows(true)
        .shadowOptions(shadowOptions)
        .build(engine, sun);
    scene.addEntity(sun);

    skybox = Skybox::Builder()
        .color({ settings.backgroundColor, 1.0f })
        .build(engine);
    scene.setSkybox(skybox);

    // PBR Neutral keeps material and emulator screen colors close to their source values.
    PBRNeutralToneMapper toneMapper;
    colorGrading = ColorGrading::Builder().toneMapper(&toneMapper).build(engine);
    view.setColorGrading(colorGrading);

    View::AmbientOcclusionOptions ambientOcclusion;
    ambientOcclusion.enabled = settings.ambientOcclusion;
    ambientOcclusion.radius = settings.ambientOcclusionRadius;
    view.setAmbientOcclusionOptions(ambientOcclusion);

    View::MultiSampleAntiAliasingOptions msaa;
    msaa.enabled = settings.msaaSamples > 1;
    msaa.sampleCount = (uint8_t)settings.msaaSamples;
    view.setMultiSampleAntiAliasingOptions(msaa);
}

Lighting::~Lighting()
{
    view.setColorGrading(nullptr);
    scene.setSkybox(nullptr);
    scene.setIndirectLight(nullptr);
    scene.remove(sun);

    engine.destroy(colorGrading);
    engine.destroy(skybox);
    if (indirectLight)
    {
        engine.destroy(indirectLight);
        engine.destroy(iblTexture);
    }
    engine.destroy(sun);
    utils::EntityManager::get().destroy(sun);
}
