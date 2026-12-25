#include "timer.h"
#include "gb.h"

Timer::Timer(GB* in_gb) :
	gb(in_gb) {
	DIV = 0xAB;
	TIMA = 0;
	TMA = 0;
	TAC = 0xF8;
	div_cycle_counter = DIV << 6;
	overflow_pending = false;
	reload_cycle = false;
}

//TIMA is a wire not a real register, this returns the state of that wire, 0 or 1
bool Timer::tima_signal() {
	int bit = 0;
	switch (TAC & 0b11) {
	case 0: bit = 7; break;
	case 1: bit = 1; break;
	case 2: bit = 3; break;
	case 3: bit = 5; break;
	}
	return ((TAC >> 2) & 1) && ((div_cycle_counter >> bit) & 1);
}

void Timer::inc_tima() {
	TIMA++;
	//TIMA reads 0 for one M-cycle, the reload and interrupt happen on the next tick
	if (TIMA == 0) {
		overflow_pending = true;
	}
}

void Timer::tick() {
	reload_cycle = false;
	if (overflow_pending) {
		overflow_pending = false;
		TIMA = TMA;
		gb->int_timer();
		reload_cycle = true;
	}

	bool old_signal = tima_signal();
	div_cycle_counter++;
	DIV = div_cycle_counter >> 6;

	//Falling edge
	if (old_signal && !tima_signal()) {
		inc_tima();
	}
}

void Timer::reset_div() {
	bool old_signal = tima_signal();
	div_cycle_counter = 0;
	DIV = 0;

	//the signal fell from 1 to 0
	if (old_signal) inc_tima();
}

void Timer::write_TIMA(uint8_t byte) {
	//ignored during the reload cycle
	if (reload_cycle) return;
	TIMA = byte;

	//a write during the 0 cycle cancels the reload and interrupt
	overflow_pending = false;     
}

void Timer::write_TMA(uint8_t byte) {
	TMA = byte;
	if (reload_cycle) TIMA = byte;
}

void Timer::write_TAC(uint8_t byte) {
	bool old_signal = tima_signal();
	TAC = byte | 0xF8;
	if (old_signal && !tima_signal()) inc_tima();
}