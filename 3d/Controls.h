#pragma once

#include <utils/Entity.h>

#include <future>
#include <string>
#include <string_view>

#include "../src/SharedBool.h"

class GameboyModel;
namespace filament
{
class View;
}

// Game Boy buttons that have a press animation on the model.
enum class Button { Up, Down, Left, Right, A, B };

// Where the camera should point. distance is a multiple of the starting distance; focus moves
// the view's center from the model's center (0) to the center of focusPart (1).
struct CameraAim
{
    std::string_view focusPart;
    float focus;
    float distance;
};

// Turns pointer and button input into model rotation, part animations and power/cartridge
// actions. Coordinates are window pixels with the origin at the top left.
class Controls
{
public:
    // dialogOwner is the native window that owns the ROM file dialog.
    Controls(GameboyModel& model, filament::View& view, SharedBool& power, void* dialogOwner);

    void onPointerDown(int x, int y);
    void onPointerMove(int x, int y);
    void onPointerUp();
    // Positive notches zoom in toward the screen, negative zoom back out. Ignored while the
    // camera is following the cartridge.
    void onScroll(float notches);
    void onButton(Button button, bool pressed);

    // Advances the cartridge sequence. Call once per frame.
    void update();

    // Model rotation in radians.
    float yaw() const { return yawAngle; }
    float pitch() const { return pitchAngle; }
    CameraAim cameraAim() const;

private:
    enum class CartState { Idle, Ejecting, Choosing, Inserting };

    bool followingCartridge() const;
    void onPicked(utils::Entity entity);
    void togglePower();
    void startEject();
    void pressFaceButton(std::string_view clip, bool pressed);
    void updateDpad();

    GameboyModel& model;
    filament::View& view;
    SharedBool& power;
    void* dialogOwner;

    float yawAngle = 0.0f;
    float pitchAngle = 0.0f;
    float zoomDistance = 1.0f;
    bool pointerDown = false;
    bool dragging = false;
    int lastX = 0;
    int lastY = 0;

    bool upHeld = false;
    bool downHeld = false;
    bool leftHeld = false;
    bool rightHeld = false;
    std::string_view dpadClip;       // clip for the held d-pad direction, empty when released
    std::string_view releasingClip;  // clip easing the pad back to neutral after release

    CartState cartState = CartState::Idle;
    std::future<std::string> romChoice;  // path picked in the ROM dialog, empty if cancelled
};
