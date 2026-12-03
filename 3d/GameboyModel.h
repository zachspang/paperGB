#pragma once

#include <filament/Box.h>
#include <filament/TransformManager.h>
#include <math/mat4.h>
#include <utils/Entity.h>

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "../src/TextureBuffer.h"

namespace filament
{
class Engine;
class Material;
class MaterialInstance;
class Scene;
class Texture;
namespace gltfio
{
class Animator;
class AssetLoader;
class FilamentAsset;
class MaterialProvider;
class ResourceLoader;
class TextureProvider;
}
}
namespace utils
{
class NameComponentManager;
}

// The Game Boy glTF model: its entities, animation clips and the emulator screen texture.
class GameboyModel
{
public:
    // glTF nodes of the emulator screen and the cartridge.
    static constexpr std::string_view SCREEN_NODE = "emuScreen.001";
    static constexpr std::string_view CARTRIDGE_NODE = "chip_low_Cartridge_0";

    GameboyModel(filament::Engine& engine, filament::Scene& scene, const std::string& path,
        int screenWidth, int screenHeight);
    ~GameboyModel();

    GameboyModel(const GameboyModel&) = delete;
    GameboyModel& operator=(const GameboyModel&) = delete;

    // Starts a clip from startTime, or restarts it if it is already active. Clips that finish
    // hold their last pose until stopped. Later clips win where they animate the same nodes.
    void play(std::string_view clip, float startTime = 0.0f, bool loop = false);
    // Removes a clip; the nodes it animated return to their rest pose.
    void stop(std::string_view clip);
    // Replaces an active clip with another, blending from the old clip's current pose over the
    // given time.
    void crossFade(std::string_view from, std::string_view to, float startTime, float seconds);
    // Plays an active clip backwards to its start over the given time, then removes it.
    void rewind(std::string_view clip, float seconds);
    // True while a clip is posing the model, including when it holds its last pose.
    bool isActive(std::string_view clip) const { return findActive(clip) != nullptr; }
    // True while an active clip has time left (always true for a looping clip).
    bool isPlaying(std::string_view clip) const;
    // Seconds until an active clip reaches its end, or 0 if it isn't active.
    float timeLeft(std::string_view clip) const;
    void setLooping(std::string_view clip, bool loop);
    void setSpeed(std::string_view clip, float speed);

    // Advances active clips and poses the model.
    void update(float dt);

    // Rotates the whole model around its center (radians).
    void setRotation(float yaw, float pitch);

    // Copies new emulator pixels to the screen texture.
    void uploadScreen(TextureBuffer& buffer);

    // Box around the whole model. Rotation happens around its center, so the center never moves.
    filament::Aabb bounds() const { return boundingBox; }
    // World-space box around the whole model at its current rotation.
    filament::Aabb rotatedBounds() const;
    // Current world position of the center of a node's mesh, or of the model if it has none.
    filament::math::float3 partCenter(std::string_view nodeName) const;
    // glTF node name of an entity, or "" if it has none.
    std::string_view nodeName(utils::Entity entity) const;

private:
    // Pose of a replaced clip that a new clip blends away from.
    struct Fade
    {
        size_t fromIndex;
        float fromTime;
        float elapsed;
        float duration;
    };
    struct ActiveClip
    {
        size_t index;
        float time;
        float speed;
        bool loop;
        std::optional<Fade> fade;
    };
    struct RestPose
    {
        utils::Entity entity;
        filament::math::mat4f transform;
    };

    std::optional<size_t> clipIndex(std::string_view clip) const;
    const ActiveClip* findActive(std::string_view clip) const;
    ActiveClip* findActive(std::string_view clip);
    float duration(const ActiveClip& clip) const;
    void setUpScreen(int width, int height);

    filament::Engine& engine;
    filament::Scene& scene;

    utils::NameComponentManager* names = nullptr;
    filament::gltfio::MaterialProvider* materials = nullptr;
    filament::gltfio::AssetLoader* assetLoader = nullptr;
    filament::gltfio::ResourceLoader* resourceLoader = nullptr;
    filament::gltfio::TextureProvider* textureDecoder = nullptr;
    filament::gltfio::FilamentAsset* asset = nullptr;
    filament::gltfio::Animator* animator = nullptr;

    filament::Aabb boundingBox;
    std::vector<RestPose> restPoses;
    std::unordered_map<std::string, size_t> clipIndices;
    std::vector<ActiveClip> activeClips;

    filament::Texture* screenTexture = nullptr;
    filament::Material* screenMaterialDefinition = nullptr;
    filament::MaterialInstance* screenMaterial = nullptr;
};
