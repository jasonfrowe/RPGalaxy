
#define SCREEN_WIDTH 320U
#define SCREEN_HEIGHT 180U
// The galaxy is a disc 243 pixels wide. With 256 pixels in a row, an address
// is just the row in the high byte and the column in the low one.
#define BITMAP_WIDTH 256U
#define BITMAP_X 32U // Where it is on the screen
#define BITMAP_SIZE (BITMAP_WIDTH * SCREEN_HEIGHT)
#define PALETTE_ADDR 0xE100U      // 512 Bytes (0xE100 - 0xE300)
#define BITMAP_CONFIG_ADDR 0xE300U // 16 Bytes (0xE300 - 0xE310)
#define MENU_CONFIG_ADDR 0xE310U   // 16 Bytes
#define PALETTE_MENU_ADDR 0xE3C0U  // 32 Bytes
#define MENU_TEXT_ADDR 0xE320U     // 5 rows of 16 characters, 2 bytes each
#define PIXEL_DATA_ADDR 0x0000U // Pixel data starts at 0

#define OPL_ADDR        0xFE00  // OPL2 Address port
#define GAMEPAD_INPUT   0xFF78  // XRAM address for gamepad data
#define KEYBOARD_INPUT  0xFFA0  // XRAM address for keyboard data