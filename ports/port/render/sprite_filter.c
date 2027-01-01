/* Local 3x tile filters. The GPU still draws the native quads, including
   their depth, clipping, blend modes and subpixel placement. */
#include "sprite_filter.h"

#include <stdlib.h>
#include <string.h>

enum { OFF, SCALEFX, XBR, OMNISCALE };
enum { TILE = 32, STRIDE = TILE * 3, SLOTS = 512 };
static int mode, soften, sharpen;

void sprite_filter_set(const char *name, int smooth, int sharp) {
    mode = !name ? OFF : !strcmp(name, "scalefx") ? SCALEFX : !strcmp(name, "xbr") ? XBR :
           !strcmp(name, "omniscale") ? OMNISCALE : OFF;
    soften = smooth;
    sharpen = sharp;
}

/* The game recycles texture addresses every other frame. Key by visible
   indices and the actual presentation palette, including local edits. Keep
   entries stable until the GPU backend has staged the whole frame. */
typedef struct {
    RD_TEXTURE tex;
    uint32_t hash, used, colors[16];
    int settings;
    uint8_t pixels[TILE * TILE];
    uint16_t out[STRIDE * STRIDE];
} Tile;

static Tile *cache;
static uint32_t serial;

void sprite_filter_clear(void) {
    free(cache);
    cache = NULL;
}

static int clamp(int x, int limit) {
    return x < 0 ? 0 : x > limit ? limit : x;
}

static int distance(int a, int b) {
    int alpha = abs((a >> 12) - (b >> 12));
    int r = ((a >> 8) & 15) - ((b >> 8) & 15);
    int g = ((a >> 4) & 15) - ((b >> 4) & 15);
    int blue = (a & 15) - (b & 15);
    return 16 * alpha + abs(3*r + 6*g + blue) + abs(r - g) + abs(blue - g);
}

/* Blend in proportion to coverage so a transparent neighbor contributes no black. */
static uint16_t blend(int a, int b, int weight) {
    int wa = (a >> 12) * (8 - weight), wb = (b >> 12) * weight, sum = wa + wb;
    if (sum < 4) return 0;
    int result = ((sum + 4) / 8) << 12;
    for (int k = 0; k < 12; k += 4)
        result |= ((((a >> k) & 15) * wa + ((b >> k) & 15) * wb + sum / 2) / sum) << k;
    return (uint16_t)result;
}

/* One oriented corner of a 3x3 output block. p is the center in a padded
   source, u and v point towards the two sides of this corner. */
static void corner(const uint16_t *p, int u, int v, uint16_t *q, int x, int y) {
    int e = *p, f = p[u], h = p[v], i = p[u+v];
    if (e == f || e == h) return;
    int ef = distance(e, f), eh = distance(e, h), fh = distance(f, h);
    int ink = ef <= eh ? f : h;
    int b = p[-v], d = p[-u], c = p[u-v], g = p[v-u];
    int horizontal = distance(h, g) < distance(e, g) && e != d;
    int vertical = distance(f, c) < distance(e, c) && e != b;
    if (mode == XBR) {
        /* Compare the two crossing gradients on a 5x5 stencil. Extend
           shallow or steep diagonals into the adjacent subpixel. */
        int along = 4*fh + distance(e,c) + distance(e,g) + distance(i,p[2*u]) + distance(i,p[2*v]);
        int across = 4*distance(e,i) + distance(f,b) + distance(h,d) +
                     distance(f,p[2*u+v]) + distance(h,p[u+2*v]);
        if (along >= across) return;
        int shallow = 2*distance(f,g) <= distance(h,c) && e != g && d != g;
        int steep = 2*distance(h,c) <= distance(f,g) && e != c && b != c;
        q[x+y] = blend(e, ink, shallow || steep ? 8 : 6);
        if (shallow) q[y] = blend(q[y], ink, 4);
        if (steep) q[x] = blend(q[x], ink, 4);
    } else if (mode == SCALEFX) {
        /* Resolve competing corner strengths before propagating a run.
           Use only palette colors, including at 2:1 staircase edges. */
        int strength = (ef < eh ? ef : eh) - fh;
        if (strength <= 0 || (e == i && b == h && d == f)) return;
        if (distance(b,f) < fh || distance(d,h) < fh) return;
        if (e == i && distance(e,b) >= strength && distance(e,d) >= strength) return;
        q[x+y] = (uint16_t)ink;
        if (horizontal && !vertical && p[-2*u] == e && p[v-2*u] == h) q[y] = h;
        if (vertical && !horizontal && p[-2*v] == e && p[u-2*v] == f) q[x] = f;
    } else {
        /* OmniScale-style quadrant patterns. A diagonal is a straight
           slice, an isolated corner a round cap. Keep checkerboards and
           one-pixel features where there is no continuous edge. */
        if (fh > 24 || fh >= ef || fh >= eh || (e == i && b == h && d == f)) return;
        if (b == h && d == f && i == f) return;
        if (e == i && (b != e || d != e)) return;
        int curve = b == e && d == e && c == f && g == h;
        q[x+y] = blend(e, ink, curve ? 3 : 7);
        if (!curve && horizontal && !vertical) q[y] = blend(q[y], h, 3);
        if (!curve && vertical && !horizontal) q[x] = blend(q[x], f, 3);
    }
}

static void enhance(uint16_t *q, const uint16_t *p, int stride) {
    int center = *p, result = center & 0xf000;
    if (!result) return;
    for (int k = 0; k < 12; k += 4) {
        int value = (center >> k) & 15, delta = 0;
        for (int n = 0; n < 4; ++n) {
            int color = p[n == 0 ? -1 : n == 1 ? 1 : n == 2 ? -stride : stride];
            if (color & 0xf000) delta += ((color >> k) & 15) - value;
        }
        int boost = (abs(delta) + 4) / 8;
        result |= clamp(value + (delta < 0 ? boost : -boost), 15) << k;
    }
    *q = (uint16_t)result;
}

static void scale(Tile *tile, int side) {
    enum { PITCH = TILE + 4 };
    uint16_t padded[PITCH * PITCH], palette[16];
    for (int j = 0; j < 16; ++j) {
        uint32_t c = tile->colors[j];
        palette[j] = (c >> 28) ? ((c >> 16) & 0xf000) | ((c >> 12) & 0xf00) |
                                 ((c >> 8) & 0xf0) | ((c >> 4) & 15) : 0;
    }
    for (int y = -2; y < side+2; ++y)
        for (int x = -2; x < side+2; ++x)
            padded[(y+2)*PITCH+x+2] = palette[tile->pixels[clamp(y,side-1)*side+clamp(x,side-1)] & 15];
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const uint16_t *p = padded + (y+2)*PITCH + x+2;
            uint16_t *q = tile->out + (y*3+1)*STRIDE + x*3+1;
            for (int j = -1; j <= 1; ++j)
                for (int k = -1; k <= 1; ++k) q[j*STRIDE+k] = *p;
            if (*p == p[-1] && *p == p[1] && *p == p[PITCH] && *p == p[-PITCH]) continue;
            for (int j = -1; j <= 1; j += 2)
                for (int k = -1; k <= 1; k += 2)
                    corner(p, k, j*PITCH, q, k, j*STRIDE);
            if (sharpen) {
                uint16_t boosted = *p;
                enhance(&boosted, p, PITCH);
                for (int j = -1; j <= 1; ++j)
                    for (int k = -1; k <= 1; ++k)
                        if (q[j*STRIDE+k] == *p) q[j*STRIDE+k] = boosted;
            }
        }
    }
    if (soften) {
        for (int axis = 0; axis < 2; ++axis) {
            int step = axis ? STRIDE : 1;
            for (int j = 0; j < side*3; ++j) {
                uint16_t *line = tile->out + j*(axis ? 1 : STRIDE);
                uint16_t prev = *line;
                for (int k = 0; k < side*3; ++k) {
                    uint16_t *q = line + k*step;
                    uint16_t next = k+1 < side*3 ? q[step] : *q, value = *q;
                    *q = blend(value, blend(prev, next, 4), 3);
                    prev = value;
                }
            }
        }
    }
}

const RD_TEXTURE *sprite_filter(const RD_STATE *s, const uint32_t *palette, uint32_t frame) {
    const RD_TEXTURE *src = s->tex;
    int side = s->fighter_tile;
    if (!mode || !side || s->origin != RD_SPRITE || !src || src->format != RD_PAL4 ||
        src->width != TILE || src->height != TILE || !src->texels || s->palette < 256 ||
        s->palette > 1008 || (side != 8 && side != 16 && side != 32)) return src;
    if (!cache && !(cache = calloc(SLOTS, sizeof *cache))) return src;
    palette += s->palette;
    int settings = side*16 + mode*4 + soften*2 + sharpen;
    uint32_t hash = settings;
    uint8_t pixels[TILE*TILE];
    for (int y = 0; y < side; ++y) {
        memcpy(pixels + y*side, (const uint8_t *)src->texels + y*TILE, side);
        for (int x = 0; x < side; ++x) hash = (hash ^ pixels[y*side+x]) * 16777619u;
    }
    for (int i = 0; i < 16; ++i) hash = (hash ^ palette[i]) * 16777619u;
    Tile *old = NULL;
    for (int i = 0; i < 16; ++i) {
        Tile *t = &cache[((hash >> 16) + i) % SLOTS];
        if (t->hash == hash && t->settings == settings && !memcmp(palette,t->colors,sizeof t->colors) &&
            !memcmp(pixels,t->pixels,side*side)) {
            t->used = frame;
            return &t->tex;
        }
        if (t->used != frame && (!old || t->used < old->used)) old = t;
    }
    if (!old) return src;
    old->hash = hash;
    old->used = frame;
    old->settings = settings;
    memcpy(old->colors, palette, sizeof old->colors);
    memcpy(old->pixels, pixels, side*side);
    scale(old, side);
    old->tex = (RD_TEXTURE){.width = STRIDE, .height = STRIDE, .format = RD_ARGB4444,
                            .texels = old->out, .serial = ++serial};
    return &old->tex;
}
