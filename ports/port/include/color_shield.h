#ifndef COLOR_SHIELD_H
#define COLOR_SHIELD_H

#include <stdint.h>
#include "fighter.h"

/* Captain America's shield has its own blue and red ramps. Follow the suit
   unless the player has edited that shield swatch independently. Resolve
   on a display copy so a linked color never becomes a saved override. */
static inline uint16_t shield_swatch(int fighter, int banks, const uint16_t *base,
                                     const uint16_t *body, int dst) {
    static const int suit[16] = {0, 1, 2, 3, 4, 5, 6, 0, 0, 0, 0, 8, 9, 10, 11, 15};
    if (fighter != PL_CAPTAIN_AMERICA || banks != 2 || dst < 16) return body[dst];
    int src = suit[dst - 16];
    if (src && body[src] != base[src] && body[dst] == base[dst] && (base[dst] & 0xf000))
        return (base[dst] & 0xf000) | (body[src] & 0xfff);
    return body[dst];
}

static inline void color_shield(int fighter, int banks, const uint16_t *base, uint16_t *body) {
    if (fighter == PL_CAPTAIN_AMERICA && banks == 2)
        for (int i = 17; i < 32; ++i) body[i] = shield_swatch(fighter, banks, base, body, i);
}
#endif
