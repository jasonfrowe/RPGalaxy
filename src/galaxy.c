#include <rp6502.h>
#include <stdint.h>
#include <stdlib.h> // for abs
#include <string.h>
#include "galaxy.h"
#include "tables.h"
#include "constants.h"
#include "sprites.h" // For enemies/workers

#define SCALE 60 // Screen scale factor
#define T_INC 5 // 0.02 in 8.8 fixed point

// Globals
static int16_t t;

// Explosion State
static bool exp_active = false;
static int16_t exp_x = 0;
static int16_t exp_y = 0;
static uint8_t exp_type = 0;
static uint8_t exp_timer = 0;

void galaxy_explosion(int16_t x, int16_t y, uint8_t type) {
    if (exp_active) return; // Only one active at a time for simplicity
    exp_active = true;
    exp_x = x;
    exp_y = y;
    exp_type = type;
    exp_timer = 20; // Last for 20 frames
}

// Angles are 0-255 for a full turn: 1 radian is about 41 (256 / 2PI)
#define RAD_SCALE 41

// RP6502 Color Format: BBBBB GGGGG A RRRRR
// Bits: 15-11 (Blue), 10-6 (Green), 5 (Alpha), 4-0 (Red)
#define COLOR_FROM_RGB8(r,g,b) (((b>>3)<<11)|((g>>3)<<6)|(r>>3))
#define COLOR_ALPHA_MASK (1u<<5)

static void setup_palette(void) {
    RIA.addr0 = PALETTE_ADDR;
    RIA.step0 = 1;
    
    // Hubble Palette (Teal & Gold)
    
    // Channel 1 (Pink var): Gold/Hydrogen (Rust -> Gold -> Pale Yellow)
    const uint8_t P_R[] = {20, 40, 60, 80, 100, 130, 160, 190, 210, 225, 235, 245, 250, 252, 255, 255};
    const uint8_t P_G[] = {5,  10, 20, 30,  45,  60,  80, 100, 120, 140, 160, 180, 200, 220, 240, 255};
    const uint8_t P_B[] = {0,   0,  0,  5,  10,  15,  25,  35,  50,  65,  85, 105, 130, 160, 190, 220};

    // Channel 2 (Cyan var): Azure/Oxygen (Deep Blue -> Teal -> Ice Blue)
    const uint8_t C_R[] = {0,   0,  0,  0,   5,  10,  20,  30,  45,  60,  80, 100, 130, 160, 190, 220};
    const uint8_t C_G[] = {5,  15, 30, 50,  70,  90, 110, 130, 150, 170, 190, 210, 225, 235, 245, 255};
    const uint8_t C_B[] = {20, 40, 60, 80, 100, 125, 150, 175, 200, 215, 225, 235, 245, 250, 252, 255};

    for (int i = 0; i < 256; i++) {
        uint8_t pink = (i >> 4) & 0x0F;
        uint8_t cyan = i & 0x0F;
        
        // Additive Mixing
        uint16_t r_sum = P_R[pink] + C_R[cyan];
        uint16_t g_sum = P_G[pink] + C_G[cyan];
        uint16_t b_sum = P_B[pink] + C_B[cyan];
        
        uint8_t r = (r_sum > 255) ? 255 : (uint8_t)r_sum;
        uint8_t g = (g_sum > 255) ? 255 : (uint8_t)g_sum;
        uint8_t b = (b_sum > 255) ? 255 : (uint8_t)b_sum;
        
        // Convert to RP6502 format with Alpha set
        // Index 0 must be transparent for Sprites
        uint16_t color = COLOR_FROM_RGB8(r, g, b);
        if (i > 0) color |= COLOR_ALPHA_MASK;
        
        // Write Little Endian
        RIA.rw0 = color & 0xFF;
        RIA.rw0 = (color >> 8) & 0xFF;
    }
}

#define N 80 // N * N points a frame

// Particle State: 0 = Normal, 1 = Infected (Cyan Only), 2 = Enriched (Gold Only)
static uint8_t particle_state[N];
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
// Who is near a column or a row: a bit for each. In both, they're near the point
PAGES(enemy_x)[256];
PAGES(enemy_y)[256];
PAGES(gardener_x)[256];
PAGES(gardener_y)[256];
// What a pixel becomes: for gold, cyan, infected and enriched matter,
// around the point and in the middle
PAGES(brighter)[4][2][256];

extern uint8_t pt_i, pt_ri, pt_x, pt_y, pt_sx, pt_sy, pt_state, pt_shock;
extern uint8_t *pt_edge, *pt_core;
void points_draw(uint8_t count);

static uint8_t angle(int16_t v) {
    return (uint16_t)(v * RAD_SCALE) >> 8;
}

static uint8_t brighten(uint8_t old, uint8_t kind, uint8_t add) {
    uint8_t pink = old >> 4, cyan = old & 0x0F;
    if (kind == 2) pink = 0; // Infected: no gold left
    if (kind == 3) cyan = 0; // Enriched: no cyan
    uint8_t *c = kind == 0 || kind == 3 ? &pink : &cyan;
    *c = *c < 15 - add ? *c + add : 15;
    return pink << 4 | cyan;
}

static void make_tables(void) {
    uint8_t i = 0;
    do {
        uint16_t s = SIN_LUT[i] + 256, c = SIN_LUT[(uint8_t)(i + 64)] + 256;
        sin_low[i] = s;
        sin_high[i] = s >> 8;
        cos_low[i] = c;
        cos_high[i] = c >> 8;
        for (uint8_t kind = 0; kind < 4; kind++) {
            brighter[kind][0][i] = brighten(i, kind, 2);
            brighter[kind][1][i] = brighten(i, kind, 6);
        }
    } while (++i);
    for (uint16_t k = 0; k < SUMS; k++) {
        int16_t sum = k - 512;
        int16_t offset = (sum * SCALE) >> 8; // -120 to 120
        x_angle[1][k] = offset + SCREEN_WIDTH / 2 - BITMAP_X;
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

// Sets a bit from center - (radius - 1) to center + (radius - 1)
static void mark(uint8_t *table, uint8_t bit, int16_t center, uint8_t radius, int16_t low, int16_t high) {
    int16_t from = center - (radius - 1), to = center + (radius - 1);
    if (from < low) from = low;
    if (to > high) to = high;
    for (; from <= to; from++) table[(uint8_t)from] |= bit;
}

static void mark_both(uint8_t *columns, uint8_t *rows, uint8_t bit, int16_t x, int16_t y, uint8_t radius) {
    // 12.4 fixed point, and the center is 8 pixels on
    mark(columns, bit, (x >> 4) + 8 - BITMAP_X, radius, 0, BITMAP_WIDTH - 1);
    mark(rows, bit, (y >> 4) + 8, radius, -30, 210);
}

static void find_neighbors(void) {
    memset(enemy_x, 0, 256);
    memset(enemy_y, 0, 256);
    memset(gardener_x, 0, 256);
    memset(gardener_y, 0, 256);
    for (uint8_t e = 0; e < MAX_ENEMIES; e++)
        if (enemies[e].active) mark_both(enemy_x, enemy_y, 1 << e, enemies[e].x, enemies[e].y, 16);
    for (uint8_t w = 0; w < MAX_WORKERS; w++)
        if (workers[w].active && workers[w].type == 1) mark_both(gardener_x, gardener_y, 1 << w, workers[w].x, workers[w].y, 8);
}

// Which colors the current particle draws with
static void set_colors(void) {
    uint8_t kind = pt_state ? pt_state + 1 : part_i >= N / 2;
    pt_edge = brighter[kind][0];
    pt_core = brighter[kind][1];
}

// From points.s, for each point while there's an explosion
__attribute__((used)) void points_shock(void) {
    static const int8_t nudge[16] = {-1, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1};
    int16_t sx = pt_sx + BITMAP_X, sy = pt_sy > 220 ? pt_sy - 256 : pt_sy;
    if (abs(sx - exp_x) >= 32 || abs(sy - exp_y) >= 32) return;
    pt_state = exp_type == 0 ? 1 : 2; // Blue/Cyan, or Red/Gold
    set_colors();
    // Perturb the simulation to create a "shockwave"
    uint8_t r = rand();
    pt_x += nudge[r & 15];
    pt_y += nudge[r >> 4 & 15];
}

void galaxy_init(void)
{
    t = 0;
    setup_palette();
    make_tables();

    // Clear screen
    RIA.addr0 = PIXEL_DATA_ADDR;
    RIA.step0 = 1;
    for (uint16_t k = 0; k < BITMAP_SIZE; k++) {
        RIA.rw0 = 0;
    }
    memset(particle_state, 0, sizeof(particle_state));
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
    pt_state = particle_state[part_i];
    set_colors();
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
            t += T_INC;

            // Explosion Timer
            if (exp_active) {
                if (exp_timer > 0) exp_timer--;
                else exp_active = false;
            }

            make_x_angles();
            find_neighbors();
            part_i = 0;
            part_j = 0;
            start_particle();
            g_state = STATE_PARTICLES;
            return false;

        case STATE_PARTICLES:
            pt_shock = exp_active;
            RIA.step0 = 1;
            RIA.step1 = 1;
            points_draw(POINTS_PER_TICK);
            part_j += POINTS_PER_TICK;
            if (part_j == N) {
                part_j = 0;
                particle_state[part_i] = pt_state;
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
