/* ui_clock.h -- the time in the menus' header (ui_clock.c). */
#ifndef UI_CLOCK_H
#define UI_CLOCK_H

#include <stdint.h>

/* Draws the local time at row y, right-aligned at the header's right edge
 * (x 460), or 14 px left of the `used` px already drawn there (0: none).
 * Returns the width now taken at that edge: `used` unchanged when there is
 * no time to show. */
int ui_clock_draw(int used, int y, uint16_t col);

/* For the next ui_clock_draw only: line 2's right end also holds the online
 * module's network slip showing `label`, so the time goes left of it (the
 * Online page and Find a match). */
void ui_clock_beside_chip(const char *label);

/* For the next ui_clock_draw only: no time (Find a match and Quick match,
 * whose partner cards reach up to line 2). */
void ui_clock_hide(void);

#endif
