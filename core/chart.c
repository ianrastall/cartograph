/* Draws the same pixels as Chart.cs without its roads. */
#include "atlas_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct row { float *x; int32_t count, room; } row;

struct cg_chart {
    int32_t w, h;
    cg_point center;
    float zoom, scale, vertical;
    uint32_t *pixels;
    row *rows;                                       /* where outlines cross each row */
    int32_t low, high;                               /* rows in use */
    bool failed;
    uint8_t *glow, *brush;
    int32_t *lit, lit_count, radius;
    float brush_ui;
    bool peaked;
};

static inline float least(float a, float b) { return a < b ? a : b; }
static inline float most(float a, float b) { return a > b ? a : b; }
static inline int32_t least_int(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t most_int(int32_t a, int32_t b) { return a > b ? a : b; }

cg_chart *cg_chart_create(void) {
    cg_chart *c = calloc(1, sizeof *c);
    if (c) c->zoom = 1;
    return c;
}

static void release(cg_chart *c) {
    for (int32_t i = 0; c->rows && i < c->h; ++i) free(c->rows[i].x);
    free(c->rows);
    free(c->pixels);
    free(c->glow);
    free(c->lit);
    c->rows = NULL;
    c->pixels = NULL;
    c->glow = NULL;
    c->lit = NULL;
}
void cg_chart_destroy(cg_chart *c) {
    if (!c) return;
    release(c);
    free(c->brush);
    free(c);
}

static void measure(cg_chart *c) {
    c->scale = least((float)c->w / 366.0f, (float)c->h / 183.0f) * c->zoom;
    c->vertical = c->scale * (1 + most(0, least(0.31f, (float)c->h / (c->scale * 171) - 1)));
}

cg_status cg_chart_resize(cg_chart *c, int32_t w, int32_t h) {
    if (w < 1 || h < 1 || w > 16384 || h > 16384) return CG_ERR_ARGUMENT;
    if (w != c->w || h != c->h || !c->pixels) {
        release(c);
        c->w = w;
        c->h = h;
        const size_t n = (size_t)w * (size_t)h;
        c->pixels = malloc(n * sizeof *c->pixels);
        c->rows = calloc((size_t)h, sizeof *c->rows);
        c->glow = calloc(n, 1);
        c->lit = malloc(n * sizeof *c->lit);
        if (!c->pixels || !c->rows || !c->glow || !c->lit) {
            release(c);
            c->w = c->h = 0;
            return CG_ERR_MEMORY;
        }
    }
    measure(c);
    return CG_OK;
}

void cg_chart_view(cg_chart *c, cg_point center, float zoom) {
    c->center.x = most(-180, least(180, center.x));
    c->center.y = most(-90, least(90, center.y));
    c->zoom = most(.85f, least(12000, zoom));
    measure(c);
}
void cg_chart_fit(cg_chart *c, const cg_path *a, float padding) {
    if (c->w < 1) return;
    const float w = (float)c->w, h = (float)c->h;
    const float f = least(w / most(.002f, (a->right - a->left) * padding), h / most(.002f, (a->top - a->bottom) * padding));
    cg_chart_view(c, (cg_point){(a->right + a->left) / 2, (a->top + a->bottom) / 2}, f / least(w / 366.0f, h / 183.0f));
}
void cg_chart_magnify(cg_chart *c, float factor, float x, float y) {
    if (c->w < 1) return;
    const cg_point p = cg_chart_geo(c, (cg_point){x, y});
    cg_chart_view(c, c->center, c->zoom * factor);
    const cg_point q = cg_chart_geo(c, (cg_point){x, y});
    cg_chart_view(c, (cg_point){c->center.x + p.x - q.x, c->center.y + p.y - q.y}, c->zoom);
}
cg_point cg_chart_center(const cg_chart *c) { return c->center; }
float cg_chart_zoom(const cg_chart *c) { return c->zoom; }
float cg_chart_scale(const cg_chart *c) { return c->scale; }
cg_point cg_chart_screen(const cg_chart *c, cg_point p) {
    return (cg_point){(float)c->w * .5f + (p.x - c->center.x) * c->scale, (float)c->h * .5f - (p.y - c->center.y) * c->vertical};
}
cg_point cg_chart_geo(const cg_chart *c, cg_point s) {
    return (cg_point){c->center.x + (s.x - (float)c->w * .5f) / c->scale, c->center.y - (s.y - (float)c->h * .5f) / c->vertical};
}

/* ---- Cities in view ---- */

int32_t cg_chart_cities(const cg_chart *c, const cg_atlas *a, int32_t layer, int32_t selected, float ui, int32_t *out, int32_t limit) {
    if (!c || !a || c->w < 1 || !cg_layer_at(a, layer)) return 0;
    if (!out) limit = 0;
    const cg_layer *world = cg_layer_at(a, 0);
    /* With its divisions open, only the country itself counts, and all of its cities do. */
    int32_t whole = layer ? -1 : selected;
    for (int32_t i = 0; layer && i < world->count; ++i) if (strcmp(cg_place_at(a, i)->name, cg_layer_at(a, layer)->country) == 0) whole = i;
    int32_t count = 0;
    /* First the country in question, then the capitals of others, then what else they have, the biggest first. */
    for (int32_t turn = -1; turn <= 8; ++turn) {
        for (int32_t i = 0; i < world->count; ++i) {
            if ((turn < 0) != (i == whole) || (layer && i != whole)) continue;
            const cg_path *r = &a->places[i].rings[a->places[i].focus];
            const float span = most((r->right - r->left) * c->scale, (r->top - r->bottom) * c->vertical);
            if (span < (turn < 0 ? 40.0f : turn == 0 ? 90.0f : 260.0f) * ui) continue;
            int32_t n;
            const int32_t first = cg_cities_of(a, i, &n);
            for (int32_t k = 0; k < n; ++k) {
                const cg_city *t = &a->cities[first + k];
                if (turn == 0 ? !t->capital : turn > 0 && (k != turn - 1 || t->capital)) continue;
                const cg_point p = cg_chart_screen(c, t->at);
                if (!(p.x >= 0 && p.x <= (float)c->w && p.y >= 0 && p.y <= (float)c->h)) continue;
                if (count < limit) out[count] = first + k;
                ++count;
            }
        }
    }
    return count;
}

/* ---- Drawing ---- */

static bool visible(const cg_chart *c, const cg_path *r) {
    const float w = (float)c->w, h = (float)c->h;
    return (r->left - c->center.x) * c->scale <= w * .5f && (r->right - c->center.x) * c->scale >= -w * .5f &&
           (r->bottom - c->center.y) * c->vertical <= h * .5f && (r->top - c->center.y) * c->vertical >= -h * .5f &&
           ((r->right - r->left) + (r->top - r->bottom)) * c->scale > .46f;
}

static uint32_t mix(uint32_t a, uint32_t b, float k) {
    const uint32_t x = (uint32_t)(int32_t)(255 * k), y = 255 - x;
    return (((a & 0xff00ff) * y + (b & 0xff00ff) * x) >> 8 & 0xff00ff) | (((a & 0xff00) * y + (b & 0xff00) * x) >> 8 & 0xff00);
}

static void dot(cg_chart *c, int32_t x, int32_t y, uint32_t color, float k) {
    if (x >= 0 && y >= 0 && x < c->w && y < c->h) {
        uint32_t *p = &c->pixels[(size_t)y * (size_t)c->w + (size_t)x];
        *p = mix(*p, color, k);
    }
}

/* A soft brush along the border. The strongest stays, so that a detailed coast is no brighter. */
static bool prepare_glow(cg_chart *c, float ui) {
    if (c->brush && c->brush_ui == ui) return true;
    const int32_t radius = (int32_t)ceil(7.5f * ui), across = radius * 2 + 1;
    uint8_t *brush = realloc(c->brush, (size_t)across * (size_t)across);
    if (!brush) return false;
    c->brush = brush;
    c->brush_ui = ui;
    c->radius = radius;
    for (int32_t y = -radius; y <= radius; ++y) for (int32_t x = -radius; x <= radius; ++x) {
        const double d = sqrt((double)(x * x + y * y)) / ui;
        const double strength = .62 * exp(-d * d / 13.5) + .38 * exp(-d * d / 1.3);
        brush[(y + radius) * across + x + radius] = (uint8_t)nearbyint(255 * strength);
    }
    c->peaked = brush[radius * across + radius + 1] < 255;
    return true;
}
static void stamp(cg_chart *c, int32_t x, int32_t y) {
    /* Only the middle of the brush is this bright, so all of it is there already. */
    if (x >= 0 && y >= 0 && x < c->w && y < c->h && c->peaked && c->glow[y * c->w + x] == 255) return;
    const int32_t r = c->radius, left = most_int(0, x - r), right = least_int(c->w - 1, x + r);
    const int32_t top = most_int(0, y - r), bottom = least_int(c->h - 1, y + r);
    for (int32_t j = top; j <= bottom; ++j) {
        const uint8_t *from = c->brush + (j - y + r) * (2 * r + 1) + left - x + r;
        for (int32_t i = j * c->w + left, end = j * c->w + right; i <= end; ++i, ++from) {
            if (*from <= c->glow[i]) continue;
            if (c->glow[i] == 0) c->lit[c->lit_count++] = i;
            c->glow[i] = *from;
        }
    }
}

static void stroke(cg_chart *c, cg_point p, cg_point q, uint32_t color, float opacity, bool glowing) {
    const float w = (float)c->w, h = (float)c->h;
    if ((p.x < 0 && q.x < 0) || (p.y < 0 && q.y < 0) || (p.x > w && q.x > w) || (p.y > h && q.y > h)) return;
    const float dx = q.x - p.x, dy = q.y - p.y;
    const bool flat = fabsf(dx) > fabsf(dy);
    const float a = flat ? p.x : p.y, b = flat ? q.x : q.y;
    if (fabsf(a - b) < .05f) return;
    const int32_t start = most_int(0, (int32_t)ceil(least(a, b))), end = least_int(flat ? c->w : c->h, (int32_t)ceil(most(a, b)));
    for (int32_t i = start; i < end; ++i) {
        const float v = (flat ? p.y : p.x) + ((float)i - a) * (flat ? dy : dx) / (b - a);
        const int32_t j = (int32_t)floor(v);
        const float f = v - (float)j;
        if (glowing) {
            const int32_t other = f < .5f ? j : j + 1;
            stamp(c, flat ? i : other, flat ? other : i);
        } else if (flat) {
            dot(c, i, j, color, (1 - f) * opacity);
            dot(c, i, j + 1, color, f * opacity);
        } else {
            dot(c, j, i, color, (1 - f) * opacity);
            dot(c, j + 1, i, color, f * opacity);
        }
    }
}

static void draw_path(cg_chart *c, const cg_path *r, uint32_t color, float opacity, bool glowing) {
    if (!visible(c, r)) return;
    cg_point p = cg_chart_screen(c, r->points[0]);
    for (int32_t i = 1; i < r->count; ++i) {
        const cg_point q = cg_chart_screen(c, r->points[i]);
        stroke(c, p, q, color, opacity, glowing);
        p = q;
    }
}

static void outline(cg_chart *c, const cg_path *r) {
    if (!visible(c, r)) return;
    cg_point p = cg_chart_screen(c, r->points[r->count - 1]);
    for (int32_t i = 0; i < r->count; ++i) {
        const cg_point q = cg_chart_screen(c, r->points[i]);
        const int32_t a = most_int(0, (int32_t)ceil(least(p.y, q.y) - .5f)), b = least_int(c->h, (int32_t)ceil(most(p.y, q.y) - .5f));
        if (a < b) {
            c->low = least_int(a, c->low);
            c->high = most_int(b, c->high);
            const float slope = (q.x - p.x) / (q.y - p.y);
            for (int32_t y = a; y < b; ++y) {
                row *w = &c->rows[y];
                if (w->count == w->room) {
                    float *x = realloc(w->x, (size_t)(w->room * 2 + 16) * sizeof *x);
                    if (!x) { c->failed = true; continue; }
                    w->x = x;
                    w->room = w->room * 2 + 16;
                }
                w->x[w->count++] = p.x + ((float)y + .5f - p.y) * slope;
            }
        }
        p = q;
    }
}

static int by_value(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}
static void sort_row(row *r) {
    float *x = r->x;
    const int32_t n = r->count;
    if (n > 24) { qsort(x, (size_t)n, sizeof *x, by_value); return; }
    for (int32_t i = 1; i < n; ++i) {
        const float v = x[i];
        int32_t k = i;
        for (; k > 0 && x[k - 1] > v; --k) x[k] = x[k - 1];
        x[k] = v;
    }
}

static void fill(cg_chart *c, uint32_t color) {
    for (int32_t y = c->low; y < c->high; ++y) {
        row *r = &c->rows[y];
        sort_row(r);
        uint32_t *line = c->pixels + (size_t)y * (size_t)c->w;
        for (int32_t i = 1; i < r->count; i += 2) {
            const int32_t stop = least_int(c->w, (int32_t)(r->x[i] + .5f));
            for (int32_t x = most_int(0, (int32_t)(r->x[i - 1] + .5f)); x < stop; ++x) line[x] = color;
        }
        r->count = 0;
    }
    c->low = c->h;
    c->high = 0;
}

static uint32_t land_color(const cg_scene *s, int32_t place, bool dim, int32_t *turn) {
    static const uint32_t greens[] = {0x83b6a4, 0xa6c8ae, 0x92bdab, 0xb9d0b2, 0x79ad9e, 0x95c5b3, 0xb0cbb0};
    return dim ? 0x486a70 : place == s->selected ? 0xffc369 : place == s->wrong ? 0xe58269 : greens[(*turn)++ * 3 % 7];
}
static void land(cg_chart *c, const cg_atlas *a, int32_t layer, const cg_scene *s, bool dim) {
    const cg_layer *in = cg_layer_at(a, layer);
    int32_t n = 0;
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *f = cg_place_at(a, i);
        for (int32_t k = 0; k < f->ring_count; ++k) outline(c, &f->rings[k]);
        fill(c, land_color(s, i, dim, &n));
    }
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *f = cg_place_at(a, i);
        for (int32_t k = 0; k < f->ring_count; ++k) draw_path(c, &f->rings[k], dim ? 0x203f50 : 0x204f56, .87f, false);
    }
}

static void highlight(cg_chart *c, const cg_place *f, const cg_scene *s) {
    if (!prepare_glow(c, s->ui)) { c->failed = true; return; }
    for (int32_t k = 0; k < f->ring_count; ++k) draw_path(c, &f->rings[k], 0, 0, true);
    for (int32_t i = 0; i < c->lit_count; ++i) {
        const int32_t at = c->lit[i];
        const float k = (float)c->glow[at] / 255.0f;
        c->pixels[at] = mix(c->pixels[at], k > .65f ? mix(0xffbb49, 0xfff4c2, (k - .65f) / .35f) : 0xffbb49, k);
        c->glow[at] = 0;
    }
    c->lit_count = 0;
    for (int32_t k = 0; k < f->ring_count; ++k) draw_path(c, &f->rings[k], 0xfff6ce, 1, false);
}

const uint32_t *cg_chart_draw(cg_chart *c, const cg_atlas *a, const cg_scene *s) {
    if (!c || !a || !s || !c->pixels || !cg_layer_at(a, s->layer) || !(s->ui >= .25f && s->ui <= 16)) return NULL;
    c->low = c->h;
    c->high = 0;
    c->failed = false;
    for (int32_t y = 0; y < c->h; ++y) {
        const uint32_t color = mix(0x102d43, 0x1a4658, (float)sin(y * 3.14159265358979323846 / c->h));
        uint32_t *line = c->pixels + (size_t)y * (size_t)c->w;
        for (int32_t x = 0; x < c->w; ++x) line[x] = color;
    }
    const float z = c->zoom, step = z < 2 ? 30.0f : z < 6 ? 10.0f : z < 14 ? 5.0f : z < 50 ? 2.0f : z < 130 ? 1.0f : z < 500 ? .2f : .05f;
    for (float x = -180; x < 180.01f; x += step)
        stroke(c, cg_chart_screen(c, (cg_point){x, -90}), cg_chart_screen(c, (cg_point){x, 90}), 0x85b8c5, .19f, false);
    for (float y = -90; y < 90.01f; y += step)
        stroke(c, cg_chart_screen(c, (cg_point){-180, y}), cg_chart_screen(c, (cg_point){180, y}), 0x85b8c5, fabsf(y) < .001 ? .4f : .19f, false);
    if (s->layer != 0) land(c, a, 0, s, true);
    land(c, a, s->layer, s, false);
    if (s->water) {
        for (int32_t i = 0; i < cg_river_count(a); ++i) draw_path(c, cg_river_at(a, i), 0x236f90, z > 3 ? .68f : .30f, false);
        for (int32_t i = 0; i < cg_lake_count(a); ++i) {
            if (!visible(c, cg_lake_at(a, i))) continue;
            outline(c, cg_lake_at(a, i));
            fill(c, 0x225772);
        }
    }
    const cg_place *chosen = cg_place_at(a, s->selected);
    if (chosen) highlight(c, chosen, s);
    const size_t n = (size_t)c->w * (size_t)c->h;
    for (size_t i = 0; i < n; ++i) c->pixels[i] |= 0xff000000u;
    return c->failed ? NULL : c->pixels;
}
