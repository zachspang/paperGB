#include "ppu.h"
#include "cstring"
#include "gb.h"

//If true ppu will start up its own SDL window to display the emulator
//Enabled by the No3D build configuration
#ifdef NO_3D
bool NO_3D_MODE = true;
#else
bool NO_3D_MODE = false;
#endif

PPU::PPU(GB* in_gb, TextureBuffer* in_tex_buffer) :
	gb(in_gb),
	emuScreenTexBuffer(in_tex_buffer){
	if (NO_3D_MODE) {
		init_SDL();
	}
	//Set size to screen w * h * 4 bytes for RGBA
	pixels.resize(160 * 144 * 4);

	//Init pixels with green color
	for (size_t i = 0; i < pixels.size(); i += 4)
	{
		pixels[i + 0] = 155;
		pixels[i + 1] = 188;
		pixels[i + 2] = 15;
		pixels[i + 3] = 255;
	}


	current_mode = VBlank;
	dot_count = 0;
	frame_done = false;
	lcd_control = 0x91;
	lcd_status = 0x85;
	bg_viewport_y = 0;
	bg_viewport_x = 0;
	ly = 0;
	ly_comp = 0;
	bg_palette = 0xFC;
	obj_palette0 = 0;
	obj_palette1 = 0;
	win_y = 0;
	win_x = 0;
	win_line_counter = 0;
	wy_equals_ly = false;
	memset(OAM, 0, sizeof(OAM));
	memset(VRAM0, 0, sizeof(VRAM0));
	memset(VRAM1, 0, sizeof(VRAM1));
	active_VRAM_Bank = VRAM0;
	VDMA_SRC_HIGH = 0xFF;
	VDMA_SRC_LOW = 0xFF;
	VDMA_DEST_HIGH = 0xFF;
	VDMA_DEST_LOW = 0xFF;
	VDMA_LEN = 0xFF;
	HDMA_Pending = false;
	remaining_VDMA_blocks = 0;
	VBK = 0xFE;
	memset(bg_palette_ram, 0xFF, sizeof(bg_palette_ram));
	memset(object_palette_ram, 0, sizeof(object_palette_ram));
	BGPI = 0xFF;
	OBPI = 0xFF;
	stat_line = false;

	if (gb->get_cgb_mode()) {
		OPRI = 0b11111110;
	}
	else {
		OPRI = 0b11111111;
	}
}

void PPU::init_SDL() {
	//Initialize SDL Video
	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		LOG_ERROR("Unable to initialize SDL: %s", SDL_GetError());
		return;
	}

	SDL_Window* window = SDL_CreateWindow(
		"paperGB",
		SDL_WINDOWPOS_CENTERED,
		SDL_WINDOWPOS_CENTERED,
		160 * WINDOW_SCALE_FACTOR,
		144 * WINDOW_SCALE_FACTOR,
		0
	);

	renderer = SDL_CreateRenderer(window, -1, 0);
}

void PPU::set_pixel_color(int id, uint8_t palette, int x, int y) {
	if (x < 0 || x >= 160) return;

	int color = (palette >> (id * 2)) & 0b11;
	int index = (y * 160 + x) * 4;

	switch (color) {
	case 0:
		pixels[index + 0] = 155;
		pixels[index + 1] = 188;
		pixels[index + 2] = 15;
		pixels[index + 3] = 255;
		break;
	case 1:
		pixels[index + 0] = 139;
		pixels[index + 1] = 172;
		pixels[index + 2] = 15;
		pixels[index + 3] = 255;
		break;
	case 2:
		pixels[index + 0] = 48;
		pixels[index + 1] = 98;
		pixels[index + 2] = 48;
		pixels[index + 3] = 255;
		break;
	case 3:
		pixels[index + 0] = 15;
		pixels[index + 1] = 56;
		pixels[index + 2] = 15;
		pixels[index + 3] = 255;
		break;
	}
}

void PPU::set_pixel_color_cgb(bool is_obj, uint8_t palette_num, uint8_t color_id, int x, int y) {
	if (x < 0 || x >= 160) return;

	int index = (y * 160 + x) * 4;
	const uint8_t* ram = is_obj ? object_palette_ram : bg_palette_ram;
	int offset = ((palette_num & 7) * 8) + ((color_id & 3) * 2);
	uint16_t color = ram[offset] | (ram[offset + 1] << 8);

	uint8_t r = color & 0x1F;
	uint8_t g = (color >> 5) & 0x1F;
	uint8_t b = (color >> 10) & 0x1F;

	//5 bit rgb expanded to 8 bit with (c << 3) | (c >> 2)
	pixels[index + 0] = (r << 3) | (r >> 2);
	pixels[index + 1] = (g << 3) | (g >> 2);
	pixels[index + 2] = (b << 3) | (b >> 2);
	pixels[index + 3] = 255;
}

void PPU::lcd_status_write(uint8_t byte) {
	lcd_status = (byte & 0b01111000) | (lcd_status & 0b10000111);
}
void PPU::lcd_control_write(uint8_t byte) {
	lcd_control = byte;
}

void PPU::lcd_status_write_bit(uint8_t bit_index, bool bit) {
	if (bit) {
		lcd_status |= (1 << bit_index);
	}
	else {
		lcd_status &= ~(1 << bit_index);
	}
}
void PPU::lcd_control_write_bit(uint8_t bit_index, bool bit) {
	if (bit) {
		lcd_control |= (1 << bit_index);
	}
	else {
		lcd_control &= ~(1 << bit_index);
	}
}

bool PPU::lcd_status_read_bit(uint8_t bit_index) {
	return (lcd_status >> bit_index) & 1;
}
bool PPU::lcd_control_read_bit(uint8_t bit_index) {
	return (lcd_control >> bit_index) & 1;
}

void PPU::ly_write(uint8_t value) {
	ly = value;
	if (ly == ly_comp && lcd_status_read_bit(6)) {
		lcd_status_write_bit(2, 1);
		check_stat();
	}
	else {
		lcd_status_write_bit(2, 0);
	}
}
void PPU::ly_comp_write(uint8_t value) {
	ly_comp = value;
	if (ly == ly_comp && lcd_status_read_bit(6)) {
		lcd_status_write_bit(2, 1);
		check_stat();
	}
	else {
		lcd_status_write_bit(2, 0);
	}
}

uint8_t PPU::read_OAM(uint16_t addr) {
	//Block if mode 2 or 3 
	if ((current_mode == OAM_scan || current_mode == Draw) && lcd_control_read_bit(7)) {
		return 0xFF;
	}

	addr -= 0xFE00;
	return OAM[addr];
}

void PPU::write_OAM(uint16_t addr, uint8_t byte){
	//Block if mode 2 or 3 
	if ((current_mode == OAM_scan || current_mode == Draw) && lcd_control_read_bit(7)) {
		return;
	}

	addr -= 0xFE00;
	OAM[addr] = byte;
}

uint8_t PPU::read_VRAM(uint16_t addr) {
	//Block if mode 3 
	if (current_mode == Draw && lcd_control_read_bit(7)) {
		return 0xFF;
	}

	addr -= 0x8000;
	return active_VRAM_Bank[addr];
}

void PPU::write_VRAM(uint16_t addr, uint8_t byte) {
	//Block if mode 3 
	if (current_mode == Draw && lcd_control_read_bit(7)) {
		return;
	}

	addr -= 0x8000;
	active_VRAM_Bank[addr] = byte;
}

uint8_t PPU::read_palette_ram(uint16_t addr, bool is_bg) {
	if (current_mode == Draw && lcd_control_read_bit(7)) {
		return 0xFF;
	}

	if (is_bg) {
		return bg_palette_ram[addr & 0b111111];
	} 
	return object_palette_ram[addr & 0b111111];
}

void PPU::write_palette_ram(uint16_t addr, uint8_t byte, bool is_bg) {
	bool blocked = (current_mode == Draw && lcd_control_read_bit(7));
	uint8_t& index_reg = is_bg ? BGPI : OBPI;
	uint8_t* ram = is_bg ? bg_palette_ram : object_palette_ram;

	if (!blocked) ram[addr & 0b111111] = byte;

	//auto increment
	if (index_reg & 0x80) {
		index_reg = (index_reg & 0xC0) | ((index_reg + 1) & 0x3F);
	}
}

void PPU::do_VDMA_transfer() {
	uint16_t src = VDMA_SRC_HIGH << 8 | VDMA_SRC_LOW;
	src &= 0xFFF0;
	uint16_t dest = VDMA_DEST_HIGH << 8 | VDMA_DEST_LOW;
	dest &= 0x1FF0;
	bool stop = false;

	if (src <= 0x7FF0 || (src >= 0xA000 && src <= 0xDFF0)) {
		//Transfer 1 block
		for (int i = 0; i < 16; i++) {
			active_VRAM_Bank[dest] = gb->read_no_tick(src);
			src += 1;
			dest += 1;
		}

		if (gb->double_speed_enabled) {
			gb->vdma_stall += 16;
		}
		else {
			gb->vdma_stall += 8;
		}

		remaining_VDMA_blocks -= 1;
		VDMA_LEN = (remaining_VDMA_blocks - 1) & 0x7F;
		stop = (dest >= 0x2000) || (remaining_VDMA_blocks == 0);
	}
	else {
		stop = true;
	}

	if (stop) {
		HDMA_Pending = false;
		VDMA_LEN = 0xFF;
		remaining_VDMA_blocks = 0;
	}

	VDMA_SRC_HIGH = src >> 8;
	VDMA_SRC_LOW = src & 0xFF;
	VDMA_DEST_HIGH = dest >> 8;
	VDMA_DEST_LOW = dest & 0xFF;
}

void PPU::update_bg_viewports() {
	bg_viewport_x = temp_bg_viewport_x;
	bg_viewport_y = temp_bg_viewport_y;
}

void PPU::tick() {
	//If ppu disabled ly should be 0 and ppu should be in hblank
	//With the way modes here are implemented this would skip ly = 0 when enabling the ppu
	// so lcd_status is set as HBlank incase the game wants to check the mode but current_mode 
	// is set to the last dot of VBlank so OAM_scan will start at ly = 0 when ppu is enabled
	if (!lcd_control_read_bit(7)) {
		ly_write(0);
		dot_count = 4560;
		lcd_status_write_bit(0, 0);
		lcd_status_write_bit(1, 0);
		current_mode = VBlank;
		return;
	}

	dot_count++;

	//When a mode should be done, its entire duration is executed in one cycle instead of executing each dot individually
	switch (current_mode) {
	case OAM_scan:
		if (dot_count > DOTS_PER_OAM_SCAN) {
			dot_count = 0;
			lcd_status_write_bit(0, 1);
			lcd_status_write_bit(1, 1);
			current_mode = Draw;
		}
		break;
	case Draw:
		if (dot_count > DOTS_PER_DRAW) {
			update_bg_viewports();
			draw_line();

			if (HDMA_Pending) {
				do_VDMA_transfer();
			}

			dot_count = 0;
			lcd_status_write_bit(0, 0);
			lcd_status_write_bit(1, 0);
			current_mode = HBlank;
		}
		break;
	case HBlank:
		if (dot_count > DOTS_PER_HBLANK) {
			ly_write(ly + 1);
			dot_count = 0;

			if (ly == 144) {
				win_line_counter = 0;
				wy_equals_ly = false;
				lcd_status_write_bit(0, 1);
				lcd_status_write_bit(1, 0);
				current_mode = VBlank;
				gb->int_vblank();
			}
			else {
				lcd_status_write_bit(0, 0);
				lcd_status_write_bit(1, 1);
				if (win_y == ly) wy_equals_ly = true;
				current_mode = OAM_scan;
			}
		}
		break;
	case VBlank:
		//During vblank 10 invisible lines are drawn
		if (dot_count % 456 == 0) {
			ly_write(ly + 1);
		}
		if (dot_count > DOTS_PER_VBLANK) {
			render_frame();
			ly_write(0);

			dot_count = 0;
			lcd_status_write_bit(0, 0);
			lcd_status_write_bit(1, 1);
			if(win_y == ly) wy_equals_ly = true;
			current_mode = OAM_scan;
		}
		break;
	}

	check_stat();
}

//Stat interrupt is only requested when stat_line goes from false to true
void PPU::check_stat() {
	bool starting_stat_line = stat_line;
	if ((lcd_status_read_bit(6) && ly == ly_comp) || 
		(lcd_status_read_bit(5) && current_mode == 2) || 
		(lcd_status_read_bit(4) && current_mode == 1) ||
		(lcd_status_read_bit(3) && current_mode == 0))
	{
		stat_line = true;
	}
	else {
		stat_line = false;
	}
	
	if (starting_stat_line == false && stat_line == true) {
		gb->int_stat();
	}
}

void PPU::draw_line() {
	bool cgb = gb->get_cgb_mode();

	//Info about the BG/window layer for each screen pixel (x 0-159), used for object priority
	int bg_color_ids[160];
	bool bg_prio_flags[160];
	memset(bg_color_ids, 0, sizeof(bg_color_ids));
	memset(bg_prio_flags, 0, sizeof(bg_prio_flags));

	//If PPU enabled and bg/window enabled
	if (lcd_control_read_bit(7) && (cgb || lcd_control_read_bit(0))) {
		//Has the window conditions been true this scanline
		bool win_drawn = false;
		//Internal counter for what tile the window is on
		uint8_t win_tile_x = 0;

		//Which tilemap to use. Used to calculate map_address
		bool tilemap;

		//map_address == 0b11 (1 bit bg_tilemap) (5 bits tile y) (5 bits tile x)
		//This also adjusts for the viewport scrolling
		uint16_t map_address;

		//BG map attributes (CGB only, VRAM bank 1 at the same address as the tile index)
		//bit 7 priority, bit 6 y flip, bit 5 x flip, bit 3 tile data bank, bits 0-2 palette
		uint8_t bg_attr;
		uint8_t palette_num;

		//Index of current tile
		uint16_t tile_index;
		//Row of the tile that is on this scanline (0-7), before any y flip
		int tile_row;

		//2 bytes that represent 8 pixels of the current scanline
		uint8_t byte1;
		uint8_t byte2;

		for (int tile_x = 0; tile_x < 32; tile_x++) {
			if (win_drawn || (lcd_control_read_bit(5) && wy_equals_ly && win_x <= 166 && (tile_x * 8) + 7 >= win_x)) {
				//Draw window

				win_drawn = true;
				tilemap = lcd_control_read_bit(6);
				map_address = 0b1100000000000 | (tilemap << 10) | (((win_line_counter / 8) % 32) << 5) | win_tile_x;
				tile_row = win_line_counter % 8;
			}
			else {
				//Draw backround

				tilemap = lcd_control_read_bit(3);
				map_address = 0b1100000000000 | (tilemap << 10) | ((((ly + bg_viewport_y) / 8) % 32) << 5) | ((tile_x + (bg_viewport_x / 8)) % 32);
				tile_row = (ly + bg_viewport_y) % 8;
			}

			//The tile index is always read from bank 0, the attributes from bank 1
			tile_index = VRAM0[map_address];
			bg_attr = cgb ? VRAM1[map_address] : 0;
			palette_num = bg_attr & 0b111;

			if (!lcd_control_read_bit(4) && tile_index < 128) {
				tile_index += 256;
			}

			//Y flip mirrors the row inside the tile
			if (bg_attr & 0b01000000) {
				tile_row = 7 - tile_row;
			}

			//Bit 3 picks which VRAM bank the tile data is fetched from
			const uint8_t* tile_bank = (bg_attr & 0b00001000) ? VRAM1 : VRAM0;
			bool xflip = (bg_attr & 0b00100000) != 0;
			bool bg_prio = (bg_attr & 0b10000000) != 0;

			byte1 = tile_bank[(tile_index * 0x10) + (tile_row * 2)];
			byte2 = tile_bank[(tile_index * 0x10) + (tile_row * 2) + 1];

			//Draw 8 pixels of this tile
			//pixel_x is the x value of the pixel within the tile 0-7
			//internal_x is the internal x value of the pixel, can be beyond the screen bound
			//screen_x is the position of the pixel on the screen
			for (int pixel_x = 0; pixel_x < 8; pixel_x++) {
				int internal_x = (tile_x * 8) + pixel_x;
				int screen_x = (internal_x - (bg_viewport_x % 8));

				//X flip reverses which bit of the tile row each pixel reads
				int bit = xflip ? pixel_x : (7 - pixel_x);
				int color_id = (((byte2 >> bit) & 1) << 1) | ((byte1 >> bit) & 1);

				// Store by screen position so the sprite pass can look it up directly
				if (screen_x >= 0 && screen_x < 160) {
					bg_color_ids[screen_x] = color_id;
					bg_prio_flags[screen_x] = bg_prio;
				}

				if (cgb) set_pixel_color_cgb(false, palette_num, color_id, screen_x, ly);
				else     set_pixel_color(color_id, bg_palette, screen_x, ly);
			}
			if (win_drawn) win_tile_x++;
		}

		if (win_drawn) win_line_counter++;
	}

	//If PPU and objects are enabled
	if (lcd_control_read_bit(7) && lcd_control_read_bit(1)) {
		//Draw objects

		//OPRI bit 0: 1 = DMG style (smaller x wins), 0 = CGB style (earlier OAM entry wins)
		//Non CGB games have OPRI set to 0xFF so they always use the DMG rule
		bool dmg_obj_priority = (OPRI & 1) != 0;

		//Objects are resolved against each other first (this pass), and only the winning object
		//pixel at each x is then compared to the BG (second pass).
		//obj_color[x] == 0 means no object has an opaque pixel at x
		int obj_color[160];
		uint8_t obj_flags_at[160];
		int obj_x_at[160];
		memset(obj_color, 0, sizeof(obj_color));
		memset(obj_flags_at, 0, sizeof(obj_flags_at));
		memset(obj_x_at, 0, sizeof(obj_x_at));

		int obj_this_scanline = 0;

		int obj_height = 8;
		if (lcd_control_read_bit(2)) {
			obj_height = 16;
		}

		for (int object_id = 0; object_id < 40; object_id++) {
			uint8_t obj_y = OAM[object_id * 4];
			//The line of the obj tile that will be drawn,
			// if this is less than 0 or greater than or equal to the object height this object is not on this scanline
			int obj_tile_y = ly - (obj_y - 16);

			//If object is not on this scanline continue
			if (obj_tile_y < 0 || obj_tile_y >= obj_height) {
				continue;
			}

			obj_this_scanline++;
			//If 10 objects have already been drawn this scanline stop drawing objects
			if (obj_this_scanline > 10) {
				break;
			}

			uint8_t obj_x = OAM[(object_id * 4) + 1];
			uint8_t obj_tile_index = OAM[(object_id * 4) + 2];
			uint8_t obj_flags = OAM[(object_id * 4) + 3];

			bool xflip = false;
			//X flip
			if ((obj_flags >> 5) & 1) {
				xflip = true;
			}

			//Y flip
			if ((obj_flags >> 6) & 1) {
				if (obj_height == 16) {
					obj_tile_y = 15 - obj_tile_y;
				}
				else {
					obj_tile_y = 7 - obj_tile_y;
				}
			}

			//In 8x16 mode lsb is ignored, in the lower tile the lsb is always one and in the upper tile the lsb is 0
			if (obj_height == 16) {
				if (obj_tile_y > 7) {
					obj_tile_index |= 0x01;
				}
				else {
					obj_tile_index &= 0xFE;
				}
			}

			//In CGB mode bit 3 picks the VRAM bank the tile data is fetched from
			const uint8_t* obj_bank = (cgb && (obj_flags & 0b00001000)) ? VRAM1 : VRAM0;
			uint8_t byte1 = obj_bank[(obj_tile_index * 0x10) + ((obj_tile_y % 8) * 2)];
			uint8_t byte2 = obj_bank[(obj_tile_index * 0x10) + ((obj_tile_y % 8) * 2) + 1];

			//Find which pixels of this object win against other objects
			for (int i = 0; i < 8; i++) {
				int pixel_x = xflip ? (7 - i) : i;
				int screen_x = obj_x - 8 + i;

				if (screen_x < 0 || screen_x >= 160) continue;

				int color_id = (((byte2 >> (7 - pixel_x)) << 1) & 0b10) | ((byte1 >> (7 - pixel_x)) & 0b1);
				if (color_id == 0) continue;

				//An earlier object already has an opaque pixel here
				if (obj_color[screen_x] != 0) {
					//CGB: the earlier OAM entry always wins
					//DMG: the earlier entry only wins if its x is smaller or equal
					if (!dmg_obj_priority || obj_x >= obj_x_at[screen_x]) continue;
				}

				obj_color[screen_x] = color_id;
				obj_flags_at[screen_x] = obj_flags;
				obj_x_at[screen_x] = obj_x;
			}
		}

		//Compare the winning object pixel at each x to the BG/window and draw it
		for (int x = 0; x < 160; x++) {
			if (obj_color[x] == 0) continue;

			uint8_t obj_flags = obj_flags_at[x];
			bool obj_behind_bg = (obj_flags >> 7) & 1;

			bool bg_wins;
			if (cgb) {
				//BG wins if its color is not 0, LCDC bit 0 is set and either priority bit is set
				bg_wins = bg_color_ids[x] != 0 && lcd_control_read_bit(0) && (bg_prio_flags[x] || obj_behind_bg);
			}
			else {
				bg_wins = obj_behind_bg && bg_color_ids[x] != 0;
			}
			if (bg_wins) continue;

			if (cgb) {
				set_pixel_color_cgb(true, obj_flags & 0b111, obj_color[x], x, ly);
			}
			else {
				uint8_t obj_palette = ((obj_flags >> 4) & 1) ? obj_palette1 : obj_palette0;
				set_pixel_color(obj_color[x], obj_palette, x, ly);
			}
		}
	}
}

void PPU::render_frame() {
	if (NO_3D_MODE) {
		//Rectangle representing a single pixel
		SDL_Rect pixel = SDL_Rect();
		pixel.w = WINDOW_SCALE_FACTOR;
		pixel.h = WINDOW_SCALE_FACTOR;
		for (int i = 0; i < 160 * 144 * 4; i += 4) {
			pixel.x = (i / 4) % 160 * WINDOW_SCALE_FACTOR;
			pixel.y = (i / 4) / 160 * WINDOW_SCALE_FACTOR;
			SDL_SetRenderDrawColor(renderer, pixels[i], pixels[i + 1], pixels[i + 2], pixels[i + 3]);
			SDL_RenderFillRect(renderer, &pixel);
		}
		SDL_PumpEvents();
		if (SDL_QuitRequested()) {
			window_closed = true;
		}
		SDL_RenderPresent(renderer);
		SDL_RenderClear(renderer);
	}
	else {
		std::lock_guard<std::mutex> lock(emuScreenTexBuffer->mutex);
		emuScreenTexBuffer->pixels = pixels;
		emuScreenTexBuffer->dirty = true;
	}
	frame_done = true;
}