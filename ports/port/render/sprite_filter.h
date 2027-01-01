#ifndef SPRITE_FILTER_H
#define SPRITE_FILTER_H

#include "rd.h"

void sprite_filter_set(const char *name, int smooth, int sharpen);
const RD_TEXTURE *sprite_filter(const RD_STATE *state, const uint32_t *palette, uint32_t frame);
void sprite_filter_clear(void);

#endif
