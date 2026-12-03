#include "GameboyModel.h"

#include "Assets.h"

#include <filament/Engine.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/RenderableManager.h>
#include <filament/Scene.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <gltfio/Animator.h>
#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/FilamentInstance.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/TextureProvider.h>
#include <gltfio/materials/uberarchive.h>
#include <utils/EntityManager.h>
#include <utils/NameComponentManager.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <utility>

using namespace filament;
using namespace filament::gltfio;
using namespace filament::math;

// Compiled from 3d/materials/emu_screen.mat by the build.
static constexpr const char* SCREEN_MATERIAL_FILE = "emu_screen.filamat";

GameboyModel::GameboyModel(Engine& engine, Scene& scene, const std::string& path,
    int screenWidth, int screenHeight)
    : engine(engine), scene(scene)
{
    std::vector<uint8_t> data = readFile(path);
    if (data.empty())
    {
        std::cerr << "Failed to read model: " << path << "\n";
        return;
    }

    names = new utils::NameComponentManager(utils::EntityManager::get());
    materials = createUbershaderProvider(&engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE);
    assetLoader = AssetLoader::create({ &engine, materials, names });
    asset = assetLoader->createAsset(data.data(), (uint32_t)data.size());
    if (!asset)
    {
        std::cerr << "Failed to parse model: " << path << "\n";
        return;
    }

    ResourceConfiguration resourceConfig = {};
    resourceConfig.engine = &engine;
    resourceConfig.normalizeSkinningWeights = true;
    resourceLoader = new ResourceLoader(resourceConfig);
    textureDecoder = createStbProvider(&engine);
    resourceLoader->addTextureProvider("image/png", textureDecoder);
    resourceLoader->addTextureProvider("image/jpeg", textureDecoder);
    resourceLoader->loadResources(asset);

    // The animator reads the glTF source data, so create it before releasing that data.
    animator = asset->getInstance()->getAnimator();
    for (size_t i = 0; i < animator->getAnimationCount(); ++i)
        clipIndices[animator->getAnimationName(i)] = i;
    asset->releaseSourceData();

    boundingBox = asset->getBoundingBox();

    auto& renderables = engine.getRenderableManager();
    const utils::Entity* renderableEntities = asset->getRenderableEntities();
    for (size_t i = 0; i < asset->getRenderableEntityCount(); ++i)
    {
        auto instance = renderables.getInstance(renderableEntities[i]);
        renderables.setCastShadows(instance, true);
        renderables.setReceiveShadows(instance, true);
    }

    // Record every node's starting transform. The root is excluded because it holds the spin.
    auto& transforms = engine.getTransformManager();
    const utils::Entity root = asset->getRoot();
    const utils::Entity* entities = asset->getEntities();
    for (size_t i = 0; i < asset->getEntityCount(); ++i)
    {
        auto instance = transforms.getInstance(entities[i]);
        if (instance && entities[i] != root)
            restPoses.push_back({ entities[i], transforms.getTransform(instance) });
    }

    setUpScreen(screenWidth, screenHeight);
    scene.addEntities(asset->getEntities(), asset->getEntityCount());
}

GameboyModel::~GameboyModel()
{
    if (asset)
    {
        scene.removeEntities(asset->getEntities(), asset->getEntityCount());
        assetLoader->destroyAsset(asset);
    }
    if (screenMaterial)
        engine.destroy(screenMaterial);
    if (screenMaterialDefinition)
        engine.destroy(screenMaterialDefinition);
    if (screenTexture)
        engine.destroy(screenTexture);
    if (materials)
    {
        materials->destroyMaterials();
        delete materials;
    }
    delete resourceLoader;
    delete textureDecoder;
    if (assetLoader)
        AssetLoader::destroy(&assetLoader);
    delete names;
}

// Replaces the screen's material with the emu_screen material (3d/materials/emu_screen.mat),
// which shows the emulator texture with sharp pixels.
void GameboyModel::setUpScreen(int width, int height)
{
    auto& renderables = engine.getRenderableManager();
    auto screen = renderables.getInstance(asset->getFirstEntityByName(SCREEN_NODE.data()));
    if (!screen)
    {
        std::cerr << "Model has no '" << SCREEN_NODE << "' mesh; the emulator screen won't show.\n";
        return;
    }

    std::vector<uint8_t> package = readFile(assetPath(SCREEN_MATERIAL_FILE));
    if (package.empty())
    {
        std::cerr << "Missing screen material: " << assetPath(SCREEN_MATERIAL_FILE) << "\n";
        return;
    }
    screenMaterialDefinition = Material::Builder()
        .package(package.data(), package.size())
        .build(engine);

    // Full mip chain so the screen averages its pixels when drawn smaller than 160x144.
    // Anisotropic filtering keeps it sharp when seen at an angle, where only one direction
    // is squeezed.
    const uint8_t mipLevels = uint8_t(std::ilogb(std::max(width, height)) + 1);
    screenTexture = Texture::Builder()
        .width(width)
        .height(height)
        .levels(mipLevels)
        .sampler(Texture::Sampler::SAMPLER_2D)
        .format(Texture::InternalFormat::SRGB8_A8)
        .usage(Texture::Usage::DEFAULT | Texture::Usage::GEN_MIPMAPPABLE)
        .build(engine);

    // The material relies on linear filtering to blend the edges between pixels.
    TextureSampler sampler(TextureSampler::MinFilter::LINEAR_MIPMAP_LINEAR,
        TextureSampler::MagFilter::LINEAR);
    sampler.setAnisotropy(16.0f);

    screenMaterial = screenMaterialDefinition->createInstance();
    screenMaterial->setParameter("screen", screenTexture, sampler);
    screenMaterial->setParameter("screenSize", float2(width, height));
    renderables.setMaterialInstanceAt(screen, 0, screenMaterial);
}

void GameboyModel::uploadScreen(TextureBuffer& buffer)
{
    if (!screenTexture)
        return;

    uint8_t* pixels = nullptr;
    size_t size = 0;
    {
        std::lock_guard<std::mutex> lock(buffer.mutex);
        if (!buffer.dirty)
            return;
        size = buffer.pixels.size();
        pixels = new uint8_t[size];
        std::memcpy(pixels, buffer.pixels.data(), size);
        buffer.dirty = false;
    }

    // Filament uploads asynchronously and frees the copy through the callback when done.
    screenTexture->setImage(engine, 0, Texture::PixelBufferDescriptor(
        pixels, size, Texture::Format::RGBA, Texture::Type::UBYTE,
        [](void* data, size_t, void*) { delete[] static_cast<uint8_t*>(data); }));
    screenTexture->generateMipmaps(engine);
}

Aabb GameboyModel::rotatedBounds() const
{
    if (!asset)
        return boundingBox;
    auto& transforms = engine.getTransformManager();
    return boundingBox.transform(transforms.getWorldTransform(transforms.getInstance(asset->getRoot())));
}

float3 GameboyModel::partCenter(std::string_view nodeName) const
{
    const utils::Entity entity = asset ? asset->getFirstEntityByName(std::string(nodeName).c_str())
                                       : utils::Entity();
    auto& renderables = engine.getRenderableManager();
    auto renderable = renderables.getInstance(entity);
    if (!renderable)
        return boundingBox.center();

    auto& transforms = engine.getTransformManager();
    const Box localBox = renderables.getAxisAlignedBoundingBox(renderable);
    const mat4f world = transforms.getWorldTransform(transforms.getInstance(entity));
    return (world * float4(localBox.center, 1.0f)).xyz;
}

std::string_view GameboyModel::nodeName(utils::Entity entity) const
{
    const char* name = asset ? asset->getName(entity) : nullptr;
    return name ? name : "";
}

void GameboyModel::setRotation(float yaw, float pitch)
{
    if (!asset)
        return;

    const float3 center = boundingBox.center();
    const mat4f spin = mat4f::translation(center)
        * mat4f::rotation(pitch, float3{ 1, 0, 0 })
        * mat4f::rotation(yaw, float3{ 0, 1, 0 })
        * mat4f::translation(-center);

    auto& transforms = engine.getTransformManager();
    transforms.setTransform(transforms.getInstance(asset->getRoot()), spin);
}

// ------------------------------------------------------------
// Animation clips
// ------------------------------------------------------------

void GameboyModel::play(std::string_view clip, float startTime, bool loop)
{
    std::optional<size_t> index = clipIndex(clip);
    if (!index)
    {
        std::cerr << "Unknown animation: " << clip << "\n";
        return;
    }
    stop(clip);
    activeClips.push_back({ *index, startTime, 1.0f, loop });
}

void GameboyModel::stop(std::string_view clip)
{
    if (std::optional<size_t> index = clipIndex(clip))
        std::erase_if(activeClips, [&](const ActiveClip& active) { return active.index == *index; });
}

void GameboyModel::crossFade(std::string_view from, std::string_view to, float startTime,
    float seconds)
{
    const ActiveClip* previous = findActive(from);
    if (!previous || seconds <= 0.0f)
    {
        stop(from);
        play(to, startTime);
        return;
    }

    const Fade fade = { previous->index, previous->time, 0.0f, seconds };
    stop(from);
    play(to, startTime);
    if (ActiveClip* next = findActive(to))
        next->fade = fade;
}

void GameboyModel::rewind(std::string_view clip, float seconds)
{
    ActiveClip* active = findActive(clip);
    if (!active)
        return;
    if (seconds <= 0.0f || active->time <= 0.0f)
    {
        stop(clip);
        return;
    }
    active->loop = false;
    active->speed = -active->time / seconds;
}

bool GameboyModel::isPlaying(std::string_view clip) const
{
    const ActiveClip* active = findActive(clip);
    return active && (active->loop || active->time < duration(*active));
}

float GameboyModel::timeLeft(std::string_view clip) const
{
    const ActiveClip* active = findActive(clip);
    return active ? duration(*active) - active->time : 0.0f;
}

void GameboyModel::setLooping(std::string_view clip, bool loop)
{
    if (ActiveClip* active = findActive(clip))
        active->loop = loop;
}

void GameboyModel::setSpeed(std::string_view clip, float speed)
{
    if (ActiveClip* active = findActive(clip))
        active->speed = speed;
}

void GameboyModel::update(float dt)
{
    if (!asset)
        return;

    for (ActiveClip& clip : activeClips)
    {
        const float length = duration(clip);
        clip.time += dt * clip.speed;
        clip.time = (clip.loop && length > 0.0f) ? std::fmod(clip.time, length)
                                                 : std::clamp(clip.time, 0.0f, length);
        if (clip.fade)
        {
            clip.fade->elapsed += dt;
            if (clip.fade->elapsed >= clip.fade->duration)
                clip.fade.reset();
        }
    }
    // Clips playing backwards are done once they reach their start.
    std::erase_if(activeClips, [](const ActiveClip& clip) { return clip.speed < 0.0f && clip.time <= 0.0f; });

    // Reset to the rest pose, then layer the active clips on top. Every clip in this model keys
    // translation, rotation and scale together, so no values from earlier clips carry over.
    // Instances are looked up each frame because Filament reorders them over time.
    auto& transforms = engine.getTransformManager();
    for (const RestPose& pose : restPoses)
        transforms.setTransform(transforms.getInstance(pose.entity), pose.transform);
    for (const ActiveClip& clip : activeClips)
    {
        animator->applyAnimation(clip.index, clip.time);
        if (clip.fade)
            animator->applyCrossFade(clip.fade->fromIndex, clip.fade->fromTime,
                clip.fade->elapsed / clip.fade->duration);
    }
}

std::optional<size_t> GameboyModel::clipIndex(std::string_view clip) const
{
    auto it = clipIndices.find(std::string(clip));
    return it != clipIndices.end() ? std::optional<size_t>(it->second) : std::nullopt;
}

const GameboyModel::ActiveClip* GameboyModel::findActive(std::string_view clip) const
{
    std::optional<size_t> index = clipIndex(clip);
    if (!index)
        return nullptr;
    auto active = std::find_if(activeClips.begin(), activeClips.end(),
        [&](const ActiveClip& c) { return c.index == *index; });
    return active != activeClips.end() ? &*active : nullptr;
}

GameboyModel::ActiveClip* GameboyModel::findActive(std::string_view clip)
{
    return const_cast<ActiveClip*>(std::as_const(*this).findActive(clip));
}

float GameboyModel::duration(const ActiveClip& clip) const
{
    return animator->getAnimationDuration(clip.index);
}
