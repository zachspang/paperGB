#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#include "3d.h"

#include "Assets.h"
#include "Controls.h"
#include "GameboyModel.h"
#include "Lighting.h"

#include <filament/Camera.h>
#include <filament/Engine.h>
#include <filament/Renderer.h>
#include <filament/Scene.h>
#include <filament/SwapChain.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <utils/EntityManager.h>

#include <SDL.h>
#include <SDL_syswm.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <optional>

using namespace filament;

static constexpr int WINDOW_WIDTH = 1280;
static constexpr int WINDOW_HEIGHT = 720;
static constexpr double FOV_DEGREES = 45.0;
static constexpr double FRAMING = 1.05;  // camera distance multiplier; larger leaves more margin
static constexpr Uint32 MIN_FRAME_MS = 1000 / 60;  // caps the frame rate at about 60 fps
static constexpr float MAX_FRAME_SECONDS = 0.1f;
static constexpr double CAMERA_EASE_RATE = 8.0;  // higher settles camera moves faster

static constexpr const char* MODEL_FILE = "gameboy.glb";

static SDL_Window* createWindow()
{
    return SDL_CreateWindow("paperGB",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        WINDOW_WIDTH, WINDOW_HEIGHT,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
}

static void* nativeHandle(SDL_Window* window)
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    return SDL_GetWindowWMInfo(window, &info) ? info.info.win.window : nullptr;
}

// Same keys the emulator reads in src/input.cpp.
static std::optional<Button> buttonForKey(SDL_Keycode key)
{
    switch (key)
    {
    case SDLK_w:     return Button::Up;
    case SDLK_s:     return Button::Down;
    case SDLK_a:     return Button::Left;
    case SDLK_d:     return Button::Right;
    case SDLK_SPACE: return Button::A;
    case SDLK_e:     return Button::B;
    default:         return std::nullopt;
    }
}

// Camera look-at point and distance multiple, eased toward the controls' aim each frame.
struct CameraMotion
{
    math::double3 target;
    double distance = 1.0;
    bool started = false;
};

// Points the camera at the model from the front. At distance 1 the camera is far enough back
// that the model stays fully in view at any rotation. Target and distance glide toward the aim
// instead of jumping, and the camera never gets closer than the front of the rotated model.
static void updateCamera(Camera& camera, CameraMotion& motion, const GameboyModel& model,
    const CameraAim& aim, const Viewport& viewport, float dt)
{
    const Aabb bounds = model.bounds();
    const double radius = length(bounds.extent());
    if (radius <= 0.0 || viewport.width == 0 || viewport.height == 0)
        return;

    const math::double3 aimTarget = mix(math::double3(bounds.center()),
        math::double3(model.partCenter(aim.focusPart)), double(aim.focus));
    if (!motion.started)
    {
        motion = { aimTarget, aim.distance, true };
    }
    else
    {
        const double ease = 1.0 - std::exp(-CAMERA_EASE_RATE * dt);
        motion.target = mix(motion.target, aimTarget, ease);
        motion.distance += (aim.distance - motion.distance) * ease;
    }

    const double aspect = double(viewport.width) / viewport.height;
    const double halfFovY = FOV_DEGREES * 0.5 * (3.14159265358979 / 180.0);
    const double halfFovX = std::atan(std::tan(halfFovY) * aspect);
    const double fullDistance = radius / std::sin(std::min(halfFovX, halfFovY)) * FRAMING;
    const double nearPlane = radius * 0.05;

    // The camera looks down -Z, so the model's front is its largest z.
    const double modelFront = model.rotatedBounds().max.z;
    const double distance = std::max(fullDistance * motion.distance,
        modelFront + nearPlane * 2.0 - motion.target.z);

    camera.setProjection(FOV_DEGREES, aspect, nearPlane, distance + radius * 2.0,
        Camera::Fov::VERTICAL);
    camera.lookAt(motion.target + math::double3{ 0.0, 0.0, distance }, motion.target,
        { 0.0, 1.0, 0.0 });
}

// Forwards one SDL event to the controls. Returns false when the window should close.
static bool handleEvent(const SDL_Event& event, Controls& controls)
{
    switch (event.type)
    {
    case SDL_QUIT:
        return false;

    case SDL_MOUSEBUTTONDOWN:
        if (event.button.button == SDL_BUTTON_LEFT)
            controls.onPointerDown(event.button.x, event.button.y);
        break;

    case SDL_MOUSEBUTTONUP:
        if (event.button.button == SDL_BUTTON_LEFT)
            controls.onPointerUp();
        break;

    case SDL_MOUSEMOTION:
        controls.onPointerMove(event.motion.x, event.motion.y);
        break;

    case SDL_MOUSEWHEEL:
        controls.onScroll(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
            ? -event.wheel.preciseY : event.wheel.preciseY);
        break;

    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (!event.key.repeat)
        {
            if (std::optional<Button> button = buttonForKey(event.key.keysym.sym))
                controls.onButton(*button, event.type == SDL_KEYDOWN);
        }
        break;
    }
    return true;
}

int run3d(TextureBuffer* emuScreenTexBuffer, SharedBool* isPowerOn)
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* window = createWindow();
    if (!window)
    {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        return 1;
    }
    void* hwnd = nativeHandle(window);
    if (!hwnd)
    {
        std::cerr << "SDL_GetWindowWMInfo failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        return 1;
    }

    Engine* engine = Engine::create(Engine::Backend::OPENGL);
    if (!engine)
    {
        std::cerr << "Failed to create the Filament engine\n";
        SDL_DestroyWindow(window);
        return 1;
    }
    SwapChain* swapChain = engine->createSwapChain(hwnd);
    Renderer* renderer = engine->createRenderer();
    Scene* scene = engine->createScene();
    View* view = engine->createView();
    utils::Entity cameraEntity = utils::EntityManager::get().create();
    Camera* camera = engine->createCamera(cameraEntity);
    view->setScene(scene);
    view->setCamera(camera);

    {
        Lighting lighting(*engine, *scene, *view, LightingSettings{});
        GameboyModel model(*engine, *scene, assetPath(MODEL_FILE),
            emuScreenTexBuffer->width, emuScreenTexBuffer->height);
        Controls controls(model, *view, *isPowerOn, hwnd);

        CameraMotion cameraMotion;
        Uint64 lastTick = SDL_GetPerformanceCounter();
        bool running = true;
        while (running)
        {
            const Uint32 frameStart = SDL_GetTicks();

            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                if (!handleEvent(event, controls))
                    running = false;
            }

            int width = 0;
            int height = 0;
            SDL_GetWindowSize(window, &width, &height);
            view->setViewport({ 0, 0, (uint32_t)std::max(width, 0), (uint32_t)std::max(height, 0) });

            const Uint64 now = SDL_GetPerformanceCounter();
            const float dt = std::min(
                float(now - lastTick) / float(SDL_GetPerformanceFrequency()), MAX_FRAME_SECONDS);
            lastTick = now;

            controls.update();
            model.setRotation(controls.yaw(), controls.pitch());
            model.update(dt);
            model.uploadScreen(*emuScreenTexBuffer);
            updateCamera(*camera, cameraMotion, model, controls.cameraAim(), view->getViewport(), dt);

            if (renderer->beginFrame(swapChain))
            {
                renderer->render(view);
                renderer->endFrame();
            }

            const Uint32 elapsed = SDL_GetTicks() - frameStart;
            if (elapsed < MIN_FRAME_MS)
                SDL_Delay(MIN_FRAME_MS - elapsed);
        }

        // Deliver pending pick results while Controls still exists.
        engine->flushAndWait();
        engine->pumpMessageQueues();
    }

    engine->destroy(cameraEntity);
    utils::EntityManager::get().destroy(cameraEntity);
    engine->destroy(view);
    engine->destroy(scene);
    engine->destroy(renderer);
    engine->destroy(swapChain);
    Engine::destroy(&engine);

    SDL_DestroyWindow(window);
    return 0;
}
