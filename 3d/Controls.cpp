#include "Controls.h"

#include "GameboyModel.h"

#include <filament/View.h>
#include <filament/Viewport.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
#include <unordered_map>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>

// Radians of rotation per pixel dragged.
static constexpr float ROTATE_SPEED = 0.01f;
static constexpr float MAX_PITCH = 1.56f;  // just under 90 degrees

// Camera distance as a multiple of the starting distance: each scroll notch scales it by
// ZOOM_PER_NOTCH, between fully zoomed in on the screen and 25% farther out than the start.
static constexpr float ZOOM_PER_NOTCH = 0.9f;
static constexpr float ZOOM_CLOSEST = 0.3f;
static constexpr float ZOOM_FARTHEST = 1.25f;

// Pressing a direction while the pad is already tilted starts the new clip at its 6th keyframe
// and blends from the old tilt over DPAD_SWITCH_FADE_SECONDS.
static constexpr float DPAD_SWITCH_START_TIME = 5.0f / 60.0f;
static constexpr float DPAD_SWITCH_FADE_SECONDS = 0.15f;
// How long the pad takes to tilt back to neutral after all directions are released.
static constexpr float DPAD_RELEASE_SECONDS = 0.5f;

// The cartridge spin finishes at (this + seconds left) times normal speed.
static constexpr float SPIN_FINISH_BASE_SPEED = 2.0f;

enum class PartAction { Rotate, Power, Cartridge };

// What clicking each glTF node does. Nodes not listed ignore clicks.
static const std::unordered_map<std::string_view, PartAction> PARTS = {
    { "base_low_Main_0",             PartAction::Rotate },
    { "battery_low_External_0",      PartAction::Rotate },
    { "backvent_low_External_0",     PartAction::Rotate },
    { "Cylinder010_External_0",      PartAction::Rotate },
    { "dviBox_low_External_0",       PartAction::Rotate },
    { "dviMetal_low_External_0",     PartAction::Rotate },
    { "dviPart_low_External_0",      PartAction::Rotate },
    { "dviSmall_low_External_0",     PartAction::Rotate },
    { GameboyModel::SCREEN_NODE,     PartAction::Rotate },
    { "lock_low_External_0",         PartAction::Rotate },
    { "lockOpen_low_External_0",     PartAction::Rotate },
    { "Plane009_Black Screen_0",     PartAction::Rotate },
    { "screen_low_External_0",       PartAction::Rotate },
    { "screenHolder_low_External_0", PartAction::Rotate },
    { "volumeBox_low_External_0",    PartAction::Rotate },
    { "switch_low_External_0",       PartAction::Power },
    { GameboyModel::CARTRIDGE_NODE,  PartAction::Cartridge },
};

// Shows the ROM file dialog on its own thread so the window keeps rendering while it is open.
// The result is the chosen path, or an empty string if the dialog was cancelled.
static std::future<std::string> chooseRomAsync(void* owner)
{
    std::promise<std::string> promise;
    std::future<std::string> result = promise.get_future();
    std::thread([promise = std::move(promise), owner]() mutable {
        char path[MAX_PATH] = {};
        OPENFILENAMEA dialog = {};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = static_cast<HWND>(owner);
        dialog.lpstrFilter = "Game Boy ROMs\0*.gb\0All Files\0*.*\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = MAX_PATH;
        dialog.lpstrTitle = "Select a Game Boy ROM";
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        promise.set_value(GetOpenFileNameA(&dialog) ? path : "");
    }).detach();
    return result;
}

Controls::Controls(GameboyModel& model, filament::View& view, SharedBool& power, void* dialogOwner)
    : model(model), view(view), power(power), dialogOwner(dialogOwner)
{
}

// ------------------------------------------------------------
// Pointer
// ------------------------------------------------------------

void Controls::onPointerDown(int x, int y)
{
    pointerDown = true;
    lastX = x;
    lastY = y;

    const filament::Viewport& viewport = view.getViewport();
    if (x < 0 || y < 0 || x >= (int)viewport.width || y >= (int)viewport.height)
        return;

    // Filament picks with the origin at the bottom left; the result arrives a frame or two later.
    view.pick((uint32_t)x, viewport.height - 1 - (uint32_t)y,
        [this](const filament::View::PickingQueryResult& result) { onPicked(result.renderable); });
}

void Controls::onPointerMove(int x, int y)
{
    if (!dragging)
        return;

    yawAngle += (x - lastX) * ROTATE_SPEED;
    pitchAngle = std::clamp(pitchAngle + (y - lastY) * ROTATE_SPEED, -MAX_PITCH, MAX_PITCH);
    lastX = x;
    lastY = y;
}

void Controls::onPointerUp()
{
    pointerDown = false;
    dragging = false;
}

void Controls::onScroll(float notches)
{
    if (followingCartridge())
        return;
    zoomDistance = std::clamp(zoomDistance * std::pow(ZOOM_PER_NOTCH, notches),
        ZOOM_CLOSEST, ZOOM_FARTHEST);
}

// ------------------------------------------------------------
// Camera
// ------------------------------------------------------------

// True from the eject until the cartridge is fully inserted again.
bool Controls::followingCartridge() const
{
    return cartState != CartState::Idle || model.isPlaying("Insert");
}

CameraAim Controls::cameraAim() const
{
    if (followingCartridge())
        return { GameboyModel::CARTRIDGE_NODE, 1.0f, 1.0f };

    // Zooming in past the start shifts the view toward the screen.
    const float screenFocus = std::clamp((1.0f - zoomDistance) / (1.0f - ZOOM_CLOSEST), 0.0f, 1.0f);
    return { GameboyModel::SCREEN_NODE, screenFocus, zoomDistance };
}

void Controls::onPicked(utils::Entity entity)
{
    auto part = PARTS.find(model.nodeName(entity));
    if (part == PARTS.end())
        return;

    switch (part->second)
    {
    case PartAction::Rotate:
        // Movement since the press is applied on the next move, so no drag distance is lost.
        dragging = pointerDown;
        break;
    case PartAction::Power:
        togglePower();
        break;
    case PartAction::Cartridge:
        if (cartState == CartState::Idle)
            startEject();
        break;
    }
}

// ------------------------------------------------------------
// Buttons
// ------------------------------------------------------------

void Controls::onButton(Button button, bool pressed)
{
    switch (button)
    {
    case Button::Up:    upHeld = pressed;    break;
    case Button::Down:  downHeld = pressed;  break;
    case Button::Left:  leftHeld = pressed;  break;
    case Button::Right: rightHeld = pressed; break;
    case Button::A: pressFaceButton("APress", pressed); return;
    case Button::B: pressFaceButton("BPress", pressed); return;
    }
    updateDpad();
}

// A face button stays down for as long as it is held.
void Controls::pressFaceButton(std::string_view clip, bool pressed)
{
    if (pressed)
        model.play(clip);
    else
        model.stop(clip);
}

// Plays the clip for the held d-pad direction, with diagonals taking priority. Releasing every
// direction eases the pad back to neutral.
void Controls::updateDpad()
{
    std::string_view clip;
    if (upHeld && leftHeld)         clip = "UpLeft";
    else if (upHeld && rightHeld)   clip = "UpRight";
    else if (downHeld && leftHeld)  clip = "DownLeft";
    else if (downHeld && rightHeld) clip = "DownRight";
    else if (upHeld)                clip = "Up";
    else if (downHeld)              clip = "Down";
    else if (rightHeld)             clip = "Right";
    else if (leftHeld)              clip = "Left";

    if (clip == dpadClip)
        return;

    if (clip.empty())
    {
        model.rewind(dpadClip, DPAD_RELEASE_SECONDS);
        releasingClip = dpadClip;
    }
    else
    {
        // The clip tilting the pad right now, held or easing back.
        const std::string_view current = !dpadClip.empty() ? dpadClip : releasingClip;
        releasingClip = {};
        if (model.isActive(current))
            model.crossFade(current, clip, DPAD_SWITCH_START_TIME, DPAD_SWITCH_FADE_SECONDS);
        else
            model.play(clip);
    }
    dpadClip = clip;
}

// ------------------------------------------------------------
// Power and cartridge
// ------------------------------------------------------------

void Controls::togglePower()
{
    bool on;
    {
        std::lock_guard<std::mutex> lock(power.mutex);
        power.value = !power.value;
        on = power.value;
    }
    model.stop(on ? "PowerOff" : "PowerOn");
    model.play(on ? "PowerOn" : "PowerOff");
}

void Controls::startEject()
{
    model.stop("Insert");
    model.stop("CartSpin");
    model.play("Eject");
    cartState = CartState::Ejecting;
}

// Eject -> spin while the ROM dialog is open -> finish the spin quickly -> insert.
void Controls::update()
{
    switch (cartState)
    {
    case CartState::Idle:
        break;

    case CartState::Ejecting:
        if (!model.isPlaying("Eject"))
        {
            model.play("CartSpin", 0.0f, true);
            romChoice = chooseRomAsync(dialogOwner);
            cartState = CartState::Choosing;
        }
        break;

    case CartState::Choosing:
        if (romChoice.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            std::string path = romChoice.get();
            if (!path.empty())
                std::cout << "Selected ROM: " << path << "\n";
            // TODO: load the selected ROM into the emulator
            model.setLooping("CartSpin", false);
            cartState = CartState::Inserting;
        }
        break;

    case CartState::Inserting:
        model.setSpeed("CartSpin", SPIN_FINISH_BASE_SPEED + model.timeLeft("CartSpin"));
        if (!model.isPlaying("CartSpin"))
        {
            model.play("Insert");
            cartState = CartState::Idle;
        }
        break;
    }
}
