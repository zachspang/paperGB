#pragma once

#include <math/vec3.h>
#include <utils/Entity.h>

namespace filament
{
class ColorGrading;
class Engine;
class IndirectLight;
class Scene;
class Skybox;
class Texture;
class View;
}

// Every value that controls how the scene looks. Tweak these to change the lighting.
struct LightingSettings
{
    // Studio environment map: soft ambient light and reflections.
    float iblIntensity = 30000.0f;

    // Main directional light, shining from above and slightly left of the camera, about 30
    // degrees off the face, so raised parts cast short shadows down and to the right. The
    // camera looks down -Z, and this direction stays fixed relative to the view while the
    // model spins.
    filament::math::float3 sunDirection = { 0.2f, -0.5f, -1.0f };
    filament::math::float3 sunColor = { 1.0f, 0.97f, 0.92f };
    float sunIntensity = 40000.0f;  // lux
    int shadowMapSize = 2048;

    // Linear RGB background color.
    filament::math::float3 backgroundColor = { 0.02f, 0.02f, 0.025f };

    // Contact shading in creases. The radius is in model units; the Game Boy is about 3.2 tall.
    bool ambientOcclusion = true;
    float ambientOcclusionRadius = 0.04f;
    int msaaSamples = 4;
};

// Owns the lights, background and post-processing for a view.
class Lighting
{
public:
    Lighting(filament::Engine& engine, filament::Scene& scene, filament::View& view,
        const LightingSettings& settings);
    ~Lighting();

    Lighting(const Lighting&) = delete;
    Lighting& operator=(const Lighting&) = delete;

private:
    filament::Engine& engine;
    filament::Scene& scene;
    filament::View& view;
    filament::Texture* iblTexture = nullptr;
    filament::IndirectLight* indirectLight = nullptr;
    filament::Skybox* skybox = nullptr;
    filament::ColorGrading* colorGrading = nullptr;
    utils::Entity sun;
};
