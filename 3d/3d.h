#pragma once

#include "../src/SharedBool.h"
#include "../src/TextureBuffer.h"

// Opens the 3D Game Boy window and runs it until closed. Shows the emulator output from
// emuScreenTexBuffer and toggles isPowerOn from the power switch.
int run3d(TextureBuffer* emuScreenTexBuffer, SharedBool* isPowerOn);
