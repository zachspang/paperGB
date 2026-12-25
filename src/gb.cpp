#include "gb.h"
#include <chrono>
#include <thread>

GB::GB(Cartridge in_cart, TextureBuffer* emuScreenTexBuffer, SharedBool* isPowerOn) :
	cart(in_cart),
	cpu(this),
	ppu(this, emuScreenTexBuffer),
	apu(),
	mmu(this),
	timer(this),
	input(),
	isPowerOn(isPowerOn)
{
	if (get_cgb_mode()) {
		OAM_DMA = 0xFF;
		KEY1 = 0x7E;
	}
	else {
		OAM_DMA = 0;
		KEY1 = 0xFF;
	}
	double_speed_enabled = false;
	vdma_stall = 0;

	t_cycle_count = 0;
	speed_switch_halt = 0;
}

// Backwards-compatible constructor for tests that don't pass a SharedBool.
GB::GB(Cartridge in_cart, TextureBuffer* emuScreenTexBuffer) :
    GB(in_cart, emuScreenTexBuffer, nullptr)
{
}

void GB::tick_other_components() {
	t_cycle_count += 4;

	int ppu_ticks = 4;
	if (double_speed_enabled) {
		ppu_ticks = 2;
	}
	for (int i = 0; i < ppu_ticks; i++) {
		ppu.tick();
	}
	
	if (double_speed_enabled) {
		if (t_cycle_count % 8 == 0) {
			apu.tick();
		}
	}
	else {
		apu.tick();
	}
	

	if (speed_switch_halt == 0) {
		timer.tick();
	}
}

int GB::get_t_cycle_count() {
	return t_cycle_count;
}

bool GB::get_cgb_mode() {
	return cart.cgb_mode;
}

void GB::run() {
	const double TARGET_FPS = 59.737;
	auto target_ns = std::chrono::nanoseconds(static_cast<long long>(1e9 / TARGET_FPS));
	//Sleep happen for duration - sleep_buffer to give time for OS sleep inconsistency
	const auto sleep_buffer = std::chrono::milliseconds(2); 

	auto last_frame_timestamp = std::chrono::steady_clock::now();
	auto next_frame_time = last_frame_timestamp + target_ns;

	double total_frametime = 0;
	int frame_count = 0;
	std::chrono::duration<double> frametime;

	while (isPowerOn->value && !ppu.window_closed) {
		//Run CPU until PPU finishes a frame
		while (!ppu.frame_done) {
			cpu.tick();
		}

		//Frame completed
		auto now = std::chrono::steady_clock::now();
		frametime = now - last_frame_timestamp;
		total_frametime += frametime.count();

		frame_count++;
		if (frame_count % 60 == 0) {
			//LOG("AVG FRAMETIME: %f", total_frametime / 60);
			total_frametime = 0;
		}

		//Save SRAM every minute (60 fps * 60 sec = 3600 frames)
		if (frame_count == 3600) {
			frame_count = 0;
			cart.save();
		}

		last_frame_timestamp = now;
		ppu.frame_done = false;

		//Schedule next frame
		next_frame_time += target_ns;
		now = std::chrono::steady_clock::now();
		if (now + sleep_buffer < next_frame_time) {
			//Sleep until shortly before the deadline
			std::this_thread::sleep_until(next_frame_time - sleep_buffer);
		}

		//Busy-wait after waking until enough time has passed
		while (std::chrono::steady_clock::now() < next_frame_time) {
			// spin
		}

		now = std::chrono::steady_clock::now();

		//If 5 frames behind schedule next frame to now
		// Without this in a scenario where there is a large stutter emulation would speed up
		// as fast as possible to catch back up to the schedule. This lets the stutter happen
		// then emulation will stay normal speed after.
		if (now > next_frame_time + (target_ns * 5)) {
			next_frame_time = now;
		}
	}

	//Save sram 1 final time before stopping emulation
	cart.save();
}

uint8_t GB::read_no_tick(uint16_t addr) {
	return mmu.read_no_tick(addr);
}

void GB::int_vblank() {
	cpu.interrupt_flag |= 0b1;
}
void GB::int_stat() {
	cpu.interrupt_flag |= 0b10;
}
void GB::int_timer() {
	cpu.interrupt_flag |= 0b100;
}
void GB::int_serial() {
	cpu.interrupt_flag |= 0b1000;
}
void GB::GB::int_joypad() {
	cpu.interrupt_flag |= 0b10000;
}