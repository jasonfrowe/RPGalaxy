#ifndef GALAXY_H
#define GALAXY_H

#include <stdbool.h>
#include <stdint.h>

#define PALETTES 4

extern uint8_t galaxy_speed;

void galaxy_init(void);
void galaxy_randomize(uint16_t seed);
void galaxy_palette(uint8_t which);
bool galaxy_tick(void); // Does a small piece. Returns true when a full frame is completed

#endif // GALAXY_H
