#pragma once
#include "common.h"

//Forward declaration
class GB;

class MMU {
public:
	MMU(GB* in_gb);
	//Read byte and tick components without ticking a cycle, used for DMA and called by read()
	uint8_t read_no_tick(uint16_t addr);

	//Read byte and tick components other than the cpu 1 M-cycle
	uint8_t read(uint16_t addr);

	//Write byte and tick components other than the cpu 1 M-cycle
	void write(uint16_t addr, uint8_t byte);
private:
	GB* gb;

	//C000-CFFF
	uint8_t WRAM0[4 * 1024];

	//D000-DFFF
	uint8_t WRAM1[4 * 1024];

	//CGB WRAM Banks, bottom 3 bits of WBK select bank 1-7 and it is addressable at D000-DFFF
	uint8_t WRAM2[4 * 1024];
	uint8_t WRAM3[4 * 1024];
	uint8_t WRAM4[4 * 1024];
	uint8_t WRAM5[4 * 1024];
	uint8_t WRAM6[4 * 1024];
	uint8_t WRAM7[4 * 1024];
	
	//FF01-FF02, Serial Transfer registers unimplemented
	//uint8_t serial[2];

	//WRAM bank register
	uint8_t WBK;

	//Bottom 3 bits of WBK
	uint8_t WRAMBankNum;

	//FF80-FFFE
	uint8_t HRAM[127];
};