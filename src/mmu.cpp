#include "mmu.h"
#include "gb.h"
#include "cstring"

MMU::MMU(GB* in_gb) :
	gb(in_gb)
{

	memset(WRAM0, 0, sizeof(WRAM0));
	memset(WRAM1, 0, sizeof(WRAM1));
	memset(WRAM2, 0, sizeof(WRAM2));
	memset(WRAM3, 0, sizeof(WRAM3));
	memset(WRAM4, 0, sizeof(WRAM4));
	memset(WRAM5, 0, sizeof(WRAM5));
	memset(WRAM6, 0, sizeof(WRAM6));
	memset(WRAM7, 0, sizeof(WRAM7));
	memset(HRAM, 0, sizeof(HRAM));
	WBK = 0xF8;
	WRAMBankNum = WBK & 0b00000111;;
}

uint8_t MMU::read(uint16_t addr) {
	gb->tick_other_components();
	return read_no_tick(addr);
}

uint8_t MMU::read_no_tick(uint16_t addr) {
	if (addr >= 0x0000 && addr <= 0x7FFF) {
		return gb->cart.read_ROM(addr);
	}
	else if (addr >= 0x8000 && addr <= 0x9FFF) {
		return gb->ppu.read_VRAM(addr);
	}
	else if (addr >= 0xA000 && addr <= 0xBFFF) {
		return gb->cart.read_RAM(addr);
	}
	else if (addr >= 0xC000 && addr <= 0xCFFF) {
		return WRAM0[addr - 0xC000];
	}
	else if (addr >= 0xD000 && addr <= 0xDFFF) {
		if (gb->get_cgb_mode()) {
			switch (WRAMBankNum) {
			case 0:
			case 1:
				break;
			case 2:
				return WRAM2[addr - 0xD000];
			case 3:
				return WRAM3[addr - 0xD000];
			case 4:
				return WRAM4[addr - 0xD000];
			case 5:
				return WRAM5[addr - 0xD000];
			case 6:
				return WRAM6[addr - 0xD000];
			case 7:
				return WRAM7[addr - 0xD000];
			}
		}
		return WRAM1[addr - 0xD000];
	}
	else if (addr >= 0xE000 && addr <= 0xFDFF) {
		//Echo ram unimplemented
		return 0xFF;
	}
	else if (addr >= 0xFE00 && addr <= 0xFE9F) {
		return gb->ppu.read_OAM(addr);
	}
	else if (addr >= 0xFEA0 && addr <= 0xFEFF) {
		//Should return 0xFF during OAM block
		return 0xFF;
	}
	else if (addr == 0xFF00) {
		return gb->input.read_joypad();
	}
	else if (addr == 0xFF04) {
		return gb->timer.DIV;
	}
	else if (addr == 0xFF05) {
		return gb->timer.TIMA;
	}
	else if (addr == 0xFF06) {
		return gb->timer.TMA;
	}
	else if (addr == 0xFF07) {
		return gb->timer.TAC;
	}
	else if (addr == 0xFF0F) {
		return gb->cpu.interrupt_flag;
	}
	else if (addr == 0xFF10) {
		return gb->apu.NR10;
	}
	else if (addr == 0xFF11) {
		return gb->apu.NR11;
	}
	else if (addr == 0xFF12) {
		return gb->apu.NR12;
	}
	else if (addr == 0xFF13) {
		return gb->apu.NR13;
	}
	else if (addr == 0xFF14) {
		return gb->apu.NR14;
	}
	else if (addr == 0xFF16) {
		return gb->apu.NR21;
	}
	else if (addr == 0xFF17) {
		return gb->apu.NR22;
	}
	else if (addr == 0xFF18) {
		return gb->apu.NR23;
	}
	else if (addr == 0xFF19) {
		return gb->apu.NR24;
	}
	else if (addr == 0xFF1A) {
		return gb->apu.NR30;
	}
	else if (addr == 0xFF1B) {
		return gb->apu.NR31;
	}
	else if (addr == 0xFF1C) {
		return gb->apu.NR32;
	}
	else if (addr == 0xFF1D) {
		return gb->apu.NR33;
	}
	else if (addr == 0xFF1E) {
		return gb->apu.NR34;
	}
	else if (addr == 0xFF20) {
		return gb->apu.NR41;
	}
	else if (addr == 0xFF21) {
		return gb->apu.NR42;
	}
	else if (addr == 0xFF22) {
		return gb->apu.NR43;
	}
	else if (addr == 0xFF23) {
		return gb->apu.NR44;
	}
	else if (addr == 0xFF24) {
		return gb->apu.NR50;
	}
	else if (addr == 0xFF25) {
		return gb->apu.NR51;
	}
	else if (addr == 0xFF26) {
		return gb->apu.NR52;
	}
	else if (addr >= 0xFF30 && addr <= 0xFF3F) {
		return gb->apu.wave[addr - 0xFF30];
	}
	else if (addr == 0xFF40) {
		return gb->ppu.lcd_control;
	}
	else if (addr == 0xFF41) {
		return gb->ppu.lcd_status;
	}
	else if (addr == 0xFF42) {
		return gb->ppu.bg_viewport_y;
	}
	else if (addr == 0xFF43) {
		return gb->ppu.bg_viewport_x;
	}
	else if (addr == 0xFF44) {
		return gb->ppu.ly;
	}
	else if (addr == 0xFF45) {
		return gb->ppu.ly_comp;
	}
	else if (addr == 0xFF46) {
		return gb->OAM_DMA;
	}
	else if (addr == 0xFF47) {
		return gb->ppu.bg_palette;
	}
	else if (addr == 0xFF48) {
		return gb->ppu.obj_palette0;
	}
	else if (addr == 0xFF49) {
		return gb->ppu.obj_palette1;
	}
	else if (addr == 0xFF4A) {
		return gb->ppu.win_y;
	}
	else if (addr == 0xFF4B) {
		return gb->ppu.win_x;
	}
	else if (addr == 0xFF4C) {
		if (gb->get_cgb_mode()) {
			return 0b11111011;
		}
		return 0xFF;
	}
	else if (addr == 0xFF4D) {
		if (gb->get_cgb_mode()) {
			return gb->KEY1;
		}
		return 0xFF;
	}
	else if (addr == 0xFF4F) {
		if (gb->get_cgb_mode()) {
			return gb->ppu.VBK;
		}
		return 0xFE;
	}
	//VDMA SRC/DEST 0xFF51-0xFF54 write only
	else if (addr == 0xFF55) {
		if (gb->get_cgb_mode()) {
			return gb->ppu.VDMA_LEN;
		}
		return 0xFF;
	}
	else if (addr == 0xFF68) {
		if (gb->get_cgb_mode()) {
			return gb->ppu.BGPI;
		}
		return 0xFF;
	}
	else if (addr == 0xFF69) {
		if (gb->get_cgb_mode()) {
			return gb->ppu.read_palette_ram(gb->ppu.BGPI, true);
		}
		return 0xFF;
	}
	else if (addr == 0xFF6A) {
		if (gb->get_cgb_mode()) {
			return gb->ppu.OBPI;
		}
		return 0xFF;
	}
	else if (addr == 0xFF6B) {
		if (gb->get_cgb_mode()) {
			return gb->ppu.read_palette_ram(gb->ppu.OBPI, false);
		}
		return 0xFF;
	}
	else if (addr == 0xFF6C) {
		if (gb->get_cgb_mode()) {
			return gb->ppu.OPRI;
		}
		return 0xFF;
	}
	else if (addr == 0xFF70) {
		if (gb->get_cgb_mode()) {
			return WBK;
		}
		return 0xFF;
	}
	else if (addr >= 0xFF80 && addr <= 0xFFFE) {
		return HRAM[addr - 0xFF80];
	}
	else if (addr == 0xFFFF) {
		return gb->cpu.interrupt_enable;
	}
	else {
		//Unmapped addresss
		//LOG_WARN("Invalid read at addr: 0x%X", addr);
		return 0xFF;
	}
}

void MMU::write(uint16_t addr, uint8_t byte) {
	gb->tick_other_components();

	if (addr >= 0x0000 && addr <= 0x7FFF) {
		gb->cart.write_ROM(addr, byte);
	}
	else if (addr >= 0x8000 && addr <= 0x9FFF) {
		gb->ppu.write_VRAM(addr, byte);
	}
	else if (addr >= 0xA000 && addr <= 0xBFFF) {
		gb->cart.write_RAM(addr, byte);
	}
	else if (addr >= 0xC000 && addr <= 0xCFFF) {
		WRAM0[addr - 0xC000] = byte;
	}
	else if (addr >= 0xD000 && addr <= 0xDFFF) {
		if (gb->get_cgb_mode()) {
			switch (WRAMBankNum) {
			case 0:
			case 1:
				break;
			case 2:
				WRAM2[addr - 0xD000] = byte; return;
			case 3:
				WRAM3[addr - 0xD000] = byte; return;
			case 4:
				WRAM4[addr - 0xD000] = byte; return;
			case 5:
				WRAM5[addr - 0xD000] = byte; return;
			case 6:
				WRAM6[addr - 0xD000] = byte; return;
			case 7:
				WRAM7[addr - 0xD000] = byte; return;
			}
		}
		WRAM1[addr - 0xD000] = byte;
	}
	else if (addr >= 0xFE00 && addr <= 0xFE9F) {
		gb->ppu.write_OAM(addr, byte);
	}
	else if (addr >= 0xFEA0 && addr <= 0xFEFF) {
		//Unwritable
	}
	else if (addr == 0xFF00) {
		gb->input.write_joypad(byte);
	}
	else if (addr == 0xFF01) {
		//LOG("SERIAL PORT: %c",byte);
	}
	else if (addr == 0xFF02) {
		//ignore
	}
	else if (addr == 0xFF04) {
		//Writing any byte resets the DIV register
		gb->timer.reset_div();  
	}
	else if (addr == 0xFF05) {
		gb->timer.write_TIMA(byte);
	}
	else if (addr == 0xFF06) {
		gb->timer.write_TMA(byte);
	}
	else if (addr == 0xFF07) {
		gb->timer.write_TAC(byte);
	}
	else if (addr == 0xFF0F) {
		gb->cpu.interrupt_flag = byte | 0b11100000;
	}
	else if (addr == 0xFF10) {
		gb->apu.NR10 = byte;
	}
	else if (addr == 0xFF11) {
		gb->apu.NR11 = byte;
	}
	else if (addr == 0xFF12) {
		gb->apu.NR12 = byte;
	}
	else if (addr == 0xFF13) {
		gb->apu.NR13 = byte;
	}
	else if (addr == 0xFF14) {
		gb->apu.NR14 = byte;
	}
	else if (addr == 0xFF16) {
		gb->apu.NR21 = byte;
	}
	else if (addr == 0xFF17) {
		gb->apu.NR22 = byte;
	}
	else if (addr == 0xFF18) {
		gb->apu.NR23 = byte;
	}
	else if (addr == 0xFF19) {
		gb->apu.NR24 = byte;
	}
	else if (addr == 0xFF1A) {
		gb->apu.NR30 = byte;
	}
	else if (addr == 0xFF1B) {
		gb->apu.NR31 = byte;
	}
	else if (addr == 0xFF1C) {
		gb->apu.NR32 = byte;
	}
	else if (addr == 0xFF1D) {
		gb->apu.NR33 = byte;
	}
	else if (addr == 0xFF1E) {
		gb->apu.NR34 = byte;
	}
	else if (addr == 0xFF20) {
		gb->apu.NR41 = byte;
	}
	else if (addr == 0xFF21) {
		gb->apu.NR42 = byte;
	}
	else if (addr == 0xFF22) {
		gb->apu.NR43 = byte;
	}
	else if (addr == 0xFF23) {
		gb->apu.NR44 = byte;
	}
	else if (addr == 0xFF24) {
		gb->apu.NR50 = byte;
	}
	else if (addr == 0xFF25) {
		gb->apu.NR51 = byte;
	}
	else if (addr == 0xFF26) {
		gb->apu.NR52 = byte;
	}
	else if (addr >= 0xFF30 && addr <= 0xFF3F) {
		gb->apu.wave[addr - 0xFF30] = byte;
	}
	else if (addr == 0xFF40) {
		gb->ppu.lcd_control_write(byte);
	}
	else if (addr == 0xFF41) {
		gb->ppu.lcd_status_write(byte);
	}
	else if (addr == 0xFF42) {
		gb->ppu.temp_bg_viewport_y = byte;
	}
	else if (addr == 0xFF43) {
		gb->ppu.temp_bg_viewport_x = byte;
	}
	else if (addr == 0xFF44) {
		//ly read only
	}
	else if (addr == 0xFF45) {
		gb->ppu.ly_comp_write(byte);
	}
	else if (addr == 0xFF46) {
		gb->OAM_DMA = byte;
		//DMA transfer
		uint16_t src = byte << 8;
		if (!gb->get_cgb_mode() && src >= 0xE000) src -= 0x2000; //DMG: E000-FFFF reads as C000-DFFF
		for (int i = 0; i <= 0x9F; i++) {
			gb->ppu.OAM[i] = read_no_tick(src + i);
		}
	}
	else if (addr == 0xFF47) {
		gb->ppu.bg_palette = byte;
	}
	else if (addr == 0xFF48) {
		gb->ppu.obj_palette0 = byte;
	}
	else if (addr == 0xFF49) {
		gb->ppu.obj_palette1 = byte;
	}
	else if (addr == 0xFF4A) {
		gb->ppu.win_y = byte;
	}
	else if (addr == 0xFF4B) {
		gb->ppu.win_x = byte;
	}
	else if (addr == 0xFF4C) {
		//SYS/KEY0 only writable by cgb bootrom
	}
	else if (addr == 0xFF4D) {
		if (gb->get_cgb_mode()) {
			gb->KEY1 = (gb->KEY1 & 0xFE) | (byte & 1);
		}
	}
	else if (addr == 0xFF4F) {
		if (gb->get_cgb_mode()) {
			gb->ppu.VBK = 0xFE | (byte & 1);
			if (gb->ppu.VBK & 1) {
				gb->ppu.active_VRAM_Bank = gb->ppu.VRAM1;
			}
			else {
				gb->ppu.active_VRAM_Bank = gb->ppu.VRAM0;
			}
		}
	}
	else if (addr == 0xFF51) {
		if (gb->get_cgb_mode()) {
			gb->ppu.VDMA_SRC_HIGH = byte;
		}
	}
	else if (addr == 0xFF52) {
		if (gb->get_cgb_mode()) {
			gb->ppu.VDMA_SRC_LOW = byte;
		}
	}
	else if (addr == 0xFF53) {
		if (gb->get_cgb_mode()) {
			gb->ppu.VDMA_DEST_HIGH = byte;
		}
	}
	else if (addr == 0xFF54) {
		if (gb->get_cgb_mode()) {
			gb->ppu.VDMA_DEST_LOW = byte;
		}
	}
	else if (addr == 0xFF55) {
		if (gb->get_cgb_mode()) {
			//HDMA
			if ((byte >> 7) & 1) {
				gb->ppu.remaining_VDMA_blocks = (byte & 0x7F) + 1;
				gb->ppu.VDMA_LEN = byte & 0x7F;
				gb->ppu.HDMA_Pending = true;
			}
			//Cancel HDMA
			else if (gb->ppu.HDMA_Pending) {
				gb->ppu.HDMA_Pending = false;
				gb->ppu.VDMA_LEN = 0x80 | ((gb->ppu.remaining_VDMA_blocks - 1) & 0x7F);
			}
			//GDMA
			else {
				gb->ppu.remaining_VDMA_blocks = (byte & 0x7F) + 1;
				while(gb->ppu.remaining_VDMA_blocks > 0) { 
					gb->ppu.do_VDMA_transfer();
				}
			}
		}
	}
	else if (addr == 0xFF68) {
		if (gb->get_cgb_mode()) {
			gb->ppu.BGPI = byte;
		}
	}
	else if (addr == 0xFF69) {
		if (gb->get_cgb_mode()) {
			gb->ppu.write_palette_ram(gb->ppu.BGPI, byte, true);
		}
	}
	else if (addr == 0xFF6A) {
		if (gb->get_cgb_mode()) {
			gb->ppu.OBPI = byte;
		}
	}
	else if (addr == 0xFF6B) {
		if (gb->get_cgb_mode()) {
			gb->ppu.write_palette_ram(gb->ppu.OBPI, byte, false);
		}
	}
	else if (addr == 0xFF6C) {
		if (gb->get_cgb_mode()) {
			gb->ppu.OPRI = byte;
		}
	}
	else if (addr == 0xFF70) {
		if (gb->get_cgb_mode()) {
			WBK = byte;
			WRAMBankNum = WBK & 0b00000111;
		}
	}
	else if (addr >= 0xFF80 && addr <= 0xFFFE) {
		HRAM[addr - 0xFF80] = byte;
	}
	else if (addr == 0xFFFF) {
		gb->cpu.interrupt_enable = byte;
	}
	else {
		//Unmapped address
		//LOG_WARN("Write to unmapped address, %X", addr);
	}
}