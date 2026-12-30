#include <rp6502.h>
#include <stdint.h>
#include "galaxy.h"
#include "tables.h"
#include "constants.h"

#define SCALE 60 // Screen scale factor

// Globals
static int16_t t;
uint8_t galaxy_speed = 5; // How much t grows in a frame: 0.02 in 8.8 fixed point

// Angles are 0-255 for a full turn: 1 radian is about 41 (256 / 2PI)
#define RAD_SCALE 41

// RP6502 Color Format: BBBBB GGGGG A RRRRR
// Bits: 15-11 (Blue), 10-6 (Green), 5 (Alpha), 4-0 (Red)
#define COLOR_FROM_RGB8(r,g,b) (((b>>3)<<11)|((g>>3)<<6)|(r>>3))
#define COLOR_ALPHA_MASK (1u<<5)

// Red, green and blue for 16 levels of the first stream, then of the second
static const uint8_t palettes[PALETTES][2][3][16] = {
    { // Hubble: gold and azure
        {
            {0, 40, 60, 80, 100, 130, 160, 190, 210, 225, 235, 245, 250, 252, 255, 255},
            {0, 10, 20, 30, 45, 60, 80, 100, 120, 140, 160, 180, 200, 220, 240, 255},
            {0, 0, 0, 5, 10, 15, 25, 35, 50, 65, 85, 105, 130, 160, 190, 220},
        },
        {
            {0, 0, 0, 0, 5, 10, 20, 30, 45, 60, 80, 100, 130, 160, 190, 220},
            {0, 15, 30, 50, 70, 90, 110, 130, 150, 170, 190, 210, 225, 235, 245, 255},
            {0, 40, 60, 80, 100, 125, 150, 175, 200, 215, 225, 235, 245, 250, 252, 255},
        },
    },
    { // Aurora: green and violet
        {
            {0, 4, 8, 11, 15, 19, 22, 26, 30, 58, 86, 114, 141, 169, 197, 225},
            {0, 33, 58, 84, 109, 134, 160, 185, 210, 216, 223, 229, 236, 242, 249, 255},
            {0, 17, 30, 44, 57, 70, 84, 97, 110, 126, 143, 159, 176, 192, 209, 225},
        },
        {
            {0, 23, 40, 56, 73, 90, 106, 123, 140, 155, 170, 185, 200, 215, 230, 245},
            {0, 8, 15, 22, 30, 38, 45, 52, 60, 83, 106, 129, 151, 174, 197, 220},
            {0, 41, 68, 95, 122, 149, 176, 203, 230, 234, 237, 241, 244, 248, 251, 255},
        },
    },
    { // Ember: red and orange
        {
            {0, 40, 67, 93, 120, 146, 172, 199, 225, 229, 234, 238, 242, 246, 251, 255},
            {0, 6, 11, 17, 22, 28, 34, 39, 45, 69, 94, 118, 142, 166, 191, 215},
            {0, 2, 5, 8, 10, 12, 15, 18, 20, 41, 63, 84, 106, 127, 149, 170},
        },
        {
            {0, 32, 56, 80, 104, 128, 152, 176, 200, 208, 216, 224, 231, 239, 247, 255},
            {0, 18, 32, 47, 62, 76, 91, 105, 120, 138, 156, 174, 191, 209, 227, 245},
            {0, 2, 5, 8, 10, 12, 15, 18, 20, 46, 71, 97, 123, 149, 174, 200},
        },
    },
    { // Ice: blue and white
        {
            {0, 5, 10, 15, 20, 25, 30, 35, 40, 64, 89, 113, 137, 161, 186, 210},
            {0, 13, 24, 35, 46, 57, 68, 79, 90, 110, 130, 150, 170, 190, 210, 230},
            {0, 39, 66, 94, 121, 148, 176, 203, 230, 234, 237, 241, 244, 248, 251, 255},
        },
        {
            {0, 18, 32, 47, 62, 76, 91, 105, 120, 139, 159, 178, 197, 216, 236, 255},
            {0, 23, 41, 59, 78, 96, 114, 132, 150, 165, 180, 195, 210, 225, 240, 255},
            {0, 28, 48, 69, 89, 109, 130, 150, 170, 182, 194, 206, 219, 231, 243, 255},
        },
    },
};

void galaxy_palette(uint8_t which) {
    const uint8_t (*one)[16] = palettes[which][0], (*two)[16] = palettes[which][1];
    RIA.addr0 = PALETTE_ADDR;
    RIA.step0 = 1;
    uint8_t i = 0;
    do {
        // Where the streams meet, their light adds up
        uint8_t rgb[3];
        for (uint8_t c = 0; c < 3; c++) {
            uint16_t sum = one[c][i >> 4] + two[c][i & 15];
            rgb[c] = sum > 255 ? 255 : sum;
        }
        uint16_t color = COLOR_FROM_RGB8(rgb[0], rgb[1], rgb[2]) | COLOR_ALPHA_MASK;
        RIA.rw0 = color & 0xFF;
        RIA.rw0 = color >> 8;
    } while (++i);
}

#define N 80 // N * N points a frame

static uint8_t part_i, part_j; // The point that is next

// ---- Tables for points.s ----
// u and v are sums of two sines, each of them -256 to 256. Everything that
// depends on one of them is looked up, with 512 added to make it 0 to 1024.

#define SUMS 1025
#define PAGES(n) __attribute__((aligned(256))) uint8_t n
PAGES(sin_low)[256];
PAGES(sin_high)[256];
PAGES(cos_low)[256];
PAGES(cos_high)[256];
// The second one of each pair has to be 5 pages after the first
PAGES(x_angle)[2][1280]; // u + t as an angle, for each t anew; and the column
PAGES(y_angle)[2][1280]; // v as an angle; and the row
// What a pixel becomes: for the first and the second stream, around the point
// and in the middle
PAGES(brighter)[2][2][256];

extern uint8_t pt_i, pt_ri, pt_x, pt_y;
extern uint8_t *pt_edge, *pt_core;
void points_draw(uint8_t count);

static uint8_t angle(int16_t v) {
    return (uint16_t)(v * RAD_SCALE) >> 8;
}

// A pixel has 4 bits for each stream
static uint8_t brighten(uint8_t old, uint8_t stream, uint8_t add) {
    uint8_t one = old >> 4, two = old & 0x0F;
    uint8_t *c = stream ? &two : &one;
    *c = *c < 15 - add ? *c + add : 15;
    return one << 4 | two;
}

static void make_tables(void) {
    uint8_t i = 0;
    do {
        uint16_t s = SIN_LUT[i] + 256, c = SIN_LUT[(uint8_t)(i + 64)] + 256;
        sin_low[i] = s;
        sin_high[i] = s >> 8;
        cos_low[i] = c;
        cos_high[i] = c >> 8;
        for (uint8_t stream = 0; stream < 2; stream++) {
            brighter[stream][0][i] = brighten(i, stream, 2);
            brighter[stream][1][i] = brighten(i, stream, 6);
        }
    } while (++i);
    for (uint16_t k = 0; k < SUMS; k++) {
        int16_t sum = k - 512;
        int16_t offset = (sum * SCALE) >> 8; // -120 to 120
        x_angle[1][k] = offset + SCREEN_WIDTH / 2 - BITMAP_X - 1; // The left one of 3 pixels
        y_angle[0][k] = angle(sum);
        y_angle[1][k] = offset + SCREEN_HEIGHT / 2; // Those above the top wrap to 226-255
    }
}

// u + t, for this frame's t
static void make_x_angles(void) {
    uint8_t *to = x_angle[0];
    uint16_t a = (uint16_t)(t - 512) * RAD_SCALE;
    for (uint16_t k = SUMS; k; k--) {
        *to++ = a >> 8;
        a += RAD_SCALE;
    }
}

void galaxy_init(void)
{
    t = 0;
    galaxy_palette(0);
    make_tables();

    // Clear screen
    RIA.addr0 = PIXEL_DATA_ADDR;
    RIA.step0 = 1;
    for (uint16_t k = 0; k < BITMAP_SIZE; k++) {
        RIA.rw0 = 0;
    }
}

void galaxy_randomize(uint16_t seed)
{
    // Simple LCG
    pt_x = angle(seed);
    pt_y = angle(seed * 3 + 12345);
    t = seed * 7 + 54321;
}

// A frame is done in small pieces, so that music and input can go on:
// 45 for the decay, 1 for the tables, and 400 with 16 points in each
#define ROWS_PER_TICK 4
#define POINTS_PER_TICK 16

typedef enum {
    STATE_DECAY,
    STATE_TIME,
    STATE_PARTICLES
} galaxy_state_t;

static galaxy_state_t g_state = STATE_DECAY;
static uint8_t decay_row = 0;
static uint8_t decay_pass = 0; // Every other column decays, in turns

static void start_particle(void) {
    pt_i = part_i * RAD_SCALE;
    pt_ri = part_i * 4;
    // The first half of them is one stream, the second half the other
    uint8_t stream = part_i >= N / 2;
    pt_edge = brighter[stream][0];
    pt_core = brighter[stream][1];
}

// Return true if frame completed
// Return false if work still pending for this frame
bool galaxy_tick(void)
{
    switch (g_state) {
        case STATE_DECAY:
            RIA.step0 = 2;
            RIA.step1 = 2;
            for (uint8_t n = ROWS_PER_TICK; n; n--) {
                // Points are never drawn left of column 7 or right of 249
                uint16_t at = PIXEL_DATA_ADDR + ((uint16_t)decay_row << 8) + 4 + decay_pass;
                RIA.addr0 = at;
                RIA.addr1 = at;
                // Exponential Decay: both colors are divided by 2
                for (uint8_t k = 248 / 2 / 4; k; k--) {
                    RIA.rw1 = RIA.rw0 >> 1 & 0x77;
                    RIA.rw1 = RIA.rw0 >> 1 & 0x77;
                    RIA.rw1 = RIA.rw0 >> 1 & 0x77;
                    RIA.rw1 = RIA.rw0 >> 1 & 0x77;
                }
                decay_row++;
            }
            if (decay_row == SCREEN_HEIGHT) {
                decay_row = 0;
                decay_pass ^= 1;
                g_state = STATE_TIME;
            }
            return false;

        case STATE_TIME:
            // Update time once per frame
            if (t > 1608) t -= 1608;
            t += galaxy_speed;

            make_x_angles();
            part_i = 0;
            part_j = 0;
            start_particle();
            g_state = STATE_PARTICLES;
            return false;

        case STATE_PARTICLES:
            RIA.step0 = 1;
            RIA.step1 = 1;
            points_draw(POINTS_PER_TICK);
            part_j += POINTS_PER_TICK;
            if (part_j == N) {
                part_j = 0;
                if (++part_i == N) {
                    g_state = STATE_DECAY;
                    return true; // Frame Completed
                }
                start_particle();
            }
            return false;
    }
    return false;
}
