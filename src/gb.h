#pragma once

#include "common.h"
#include "cartridge.h"
#include "cpu.h"
#include "ppu.h"
#include "apu.h"
#include "mmu.h"
#include "timer.h"
#include "input.h"
#include "TextureBuffer.h"
#include "SharedBool.h"

class GB {
public: 
	friend class MMU;
	friend class CPU;

	//Initialize GB object with a game cartridge 
	//TODO: and optionally a save state
	GB(Cartridge in_cart, TextureBuffer* emuScreenTexBuffer, SharedBool* isPowerOn);
    // Backwards-compatible constructor used by tests (no SharedBool)
    GB(Cartridge in_cart, TextureBuffer* emuScreenTexBuffer);

	//Start emulator loop
	void run();

	//Tick the PPU, APU, and Timer. Called once per M-Cycle
	void tick_other_components();

	int get_t_cycle_count();

	bool get_cgb_mode();

	bool double_speed_enabled;
	
	//How many m cycles to stall cpu for VDMA
	int vdma_stall;

	//Forwarded MMU::read_no_tick used for VDMA
	uint8_t read_no_tick(uint16_t addr);

	//Request vblank interrupt
	void int_vblank();

	//Request stat interrupt
	void int_stat();
	
	//Request timer interrupt
	void int_timer();

	//Request serial interrupt
	void int_serial();

	//Request joypad interrupt
	void int_joypad();

private: 
	SharedBool* isPowerOn;

	Cartridge cart;

	CPU cpu;

	PPU ppu;

	APU apu;

	MMU mmu;

	Timer timer;

	Input input;

	uint8_t OAM_DMA;

	uint8_t KEY1;

	//After a speed switch the cpu is halted for 2050 m-cycyles. This counter keeps track of how many cycles are left in that state
	int speed_switch_halt;

	int t_cycle_count;
};