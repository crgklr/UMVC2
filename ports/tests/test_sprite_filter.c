#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "sprite_filter.h"

int main(void) {
    uint32_t colors[1024] = {[256] = 0x00ffffff, [257] = 0xff444444, [258] = 0xffaaaaaa};
    uint8_t indices[32 * 32] = {0};
    RD_TEXTURE tile = {.width = 32, .height = 32, .format = RD_PAL4, .texels = indices};
    RD_STATE s = {.tex = &tile, .palette = 256, .fighter_tile = 8, .origin = RD_SPRITE};
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
            indices[y * 32 + x] = x + y < 6 ? 0 : x + y < 10 ? 1 : 2;
    assert(sprite_filter(&s, colors, 1) == &tile);
    sprite_filter_set("scalefx", 0, 0);
    s.origin = RD_SCENE;
    assert(sprite_filter(&s, colors, 1) == &tile);
    s.origin = RD_FRONT;
    assert(sprite_filter(&s, colors, 1) == &tile);
    s.origin = RD_SPRITE;
    s.palette = 16;
    assert(sprite_filter(&s, colors, 1) == &tile);
    s.palette = 256;
    const RD_TEXTURE *modes[3];
    const char *names[] = {"scalefx", "xbr", "omniscale"};
    for (int i = 0; i < 3; ++i) {
        sprite_filter_set(names[i], 0, 0);
        modes[i] = sprite_filter(&s, colors, 1);
        assert(modes[i]->width == 96 && modes[i]->height == 96 && modes[i]->format == RD_ARGB4444);
        const uint16_t *out = modes[i]->texels;
        assert(out[0] == 0 && out[22 * 96 + 22] == 0xfaaa);
        assert(out[7 * 96 + 10] == 0 && out[8 * 96 + 11] != 0);
        for (int j = 0; j < i; ++j) assert(memcmp(out, modes[j]->texels, 96 * 24 * 2));
        tile.serial++;
        assert(sprite_filter(&s, colors, 2) == modes[i]);
    }
    sprite_filter_set("omniscale", 1, 0);
    const RD_TEXTURE *smooth = sprite_filter(&s, colors, 2);
    assert(memcmp(smooth->texels, modes[2]->texels, 96 * 24 * 2));
    sprite_filter_set("omniscale", 0, 1);
    const RD_TEXTURE *sharp = sprite_filter(&s, colors, 2);
    assert(memcmp(sharp->texels, modes[2]->texels, 96 * 24 * 2));
    colors[258] = 0xffff0000;
    const RD_TEXTURE *red = sprite_filter(&s, colors, 2);
    assert(((uint16_t *)red->texels)[22 * 96 + 22] == 0xff00);
    assert(((uint16_t *)sharp->texels)[22 * 96 + 22] == 0xfaaa);
    assert(s.tex == &tile && indices[0] == 0 && indices[7 * 32 + 7] == 2);
    sprite_filter_set("invalid", 1, 1);
    assert(sprite_filter(&s, colors, 3) == &tile);
    sprite_filter_clear();
    return 0;
}
