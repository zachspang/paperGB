#include <iostream>
#include <SDL.h>
#include "gb.h"
#include "SharedBool.h"
#include "TextureBuffer.h"
#include <atomic>
#include <thread>
#include <chrono>
#include "3d.h"

#ifdef NO_3D
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#endif

Cartridge* cart = new Cartridge();

#ifdef NO_3D
//Opens a file dialog to choose a ROM. Returns false if cancelled.
bool promptForRom(char* path, DWORD pathSize) {
	path[0] = '\0';
	OPENFILENAMEA ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.lpstrFilter = "Game Boy ROMs (*.gb;*.gbc)\0*.gb;*.gbc\0All Files (*.*)\0*.*\0";
	ofn.lpstrFile = path;
	ofn.nMaxFile = pathSize;
	ofn.lpstrTitle = "Select a ROM";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	return GetOpenFileNameA(&ofn);
}
#endif

//Fills texture buffer with default green color
void resetTexBuffer(TextureBuffer* emuScreenTexBuffer) {
	std::lock_guard<std::mutex> lock(emuScreenTexBuffer->mutex);

	for (size_t i = 0; i < emuScreenTexBuffer->pixels.size(); i += 4)
	{
		emuScreenTexBuffer->pixels[i + 0] = 155;
		emuScreenTexBuffer->pixels[i + 1] = 188;
		emuScreenTexBuffer->pixels[i + 2] = 15;
		emuScreenTexBuffer->pixels[i + 3] = 255;
	}
	emuScreenTexBuffer->dirty = true;
}

int main(int argc, char* argv[]) {
	//TODO: cleanup SDL in APU, PPU and IO
	atexit(SDL_Quit);

	//TextureBuffer used by the emulator and 3d renderer
	TextureBuffer emuScreenTexBuffer;
	//Set size to screen w * h * 4 bytes for RGBA
	emuScreenTexBuffer.pixels.resize(160 * 144 * 4);
	emuScreenTexBuffer.width = 160;
	emuScreenTexBuffer.height = 144;
	resetTexBuffer(&emuScreenTexBuffer);

	//Shared emulator power state
	SharedBool isPowerOn;
	isPowerOn.value = false;

#ifdef NO_3D
	//No 3D window: pick a ROM and run the emulator on this thread in the PPU's SDL window
	char romPath[MAX_PATH];
	if (argc > 1) {
		strncpy_s(romPath, argv[1], _TRUNCATE);
	}
	else if (!promptForRom(romPath, MAX_PATH)) {
		return 0;
	}

	if (!cart->load_rom(romPath)) {
		return 1;
	}
	isPowerOn.value = true;
	GB* gameboy = new GB(*cart, &emuScreenTexBuffer, &isPowerOn);
	gameboy->run();
	delete gameboy;
	return 0;
#endif


	//Set when the 3d window closes
	std::atomic<bool> quit = false;

	// Emulator thread
	std::thread emu([&]() {
		while (!quit) {
			if (isPowerOn.value) {

				//Allocate Cartridge and GB on heap since they are large	
				//TODO: ability to select roms with spaces
				cart->load_rom(argv[1]);
				GB* gameboy = new GB(*cart, &emuScreenTexBuffer, &isPowerOn);
				gameboy->run();

				//Clear out texture buffer
				resetTexBuffer(&emuScreenTexBuffer);
			}
			else {
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
			}
		}
	});

	// 3d renderer thread
	std::thread renderer([&]() {
		run3d(&emuScreenTexBuffer, &isPowerOn);
	});
	renderer.join();

	//Window closed: power off so the running game saves and stops, then end the emulator thread
	{
		std::lock_guard<std::mutex> lock(isPowerOn.mutex);
		isPowerOn.value = false;
	}
	quit = true;
	emu.join();
	return 0;
}