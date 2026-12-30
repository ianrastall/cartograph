/* Draws the same pixels as Chart.cs, unless the scene asks for detailed shores: see ground.c. */
#include "chart_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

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
    free(c->labels);
    free(c->wet);
    c->labels = NULL;
    c->wet = NULL;
    c->labelled = false;
    c->rows = NULL;
    c->pixels = NULL;
    c->glow = NULL;
    c->lit = NULL;
}
void cg_chart_destroy(cg_chart *c) {
    if (!c) return;
    release(c);
    free(c->brush);
    free(c->paint);
    free(c->seams);
    cg_forget_wide(c);
    cg_chart_destroy(c->wide);
    free(c);
}

static void measure(cg_chart *c) {
    c->labelled = false;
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

/* ---- Towns in view ---- */

typedef struct town_list { int32_t *out, limit, count; double rank; } town_list;

static void offer_towns(const cg_chart *c, const cg_atlas *a, int32_t first, int32_t end, town_list *l) {
    for (int32_t i = first; i < end; ++i) {
        const cg_town *t = &a->towns[i];
        if (t->rank > l->rank) continue;
        const cg_point p = cg_chart_screen(c, t->at);
        if (!(p.x >= 0 && p.x <= (float)c->w && p.y >= 0 && p.y <= (float)c->h)) continue;
        if (l->count < l->limit) l->out[l->count] = i;
        ++l->count;
    }
}

int32_t cg_chart_towns(const cg_chart *c, const cg_atlas *a, int32_t *out, int32_t limit) {
    if (!c || !a || c->w < 1 || c->zoom <= 2.4f) return 0;
    town_list l = {out, out ? limit : 0, 0, log(c->zoom) / log(2) * 1.65};
    offer_towns(c, a, 0, a->major_count, &l);
    if (c->zoom <= 7) return l.count;
    const cg_point nw = cg_chart_geo(c, (cg_point){0, 0}), se = cg_chart_geo(c, (cg_point){(float)c->w, (float)c->h});
    const int32_t left = most_int(-180, (int32_t)floorf(nw.x)), right = least_int(180, (int32_t)floorf(se.x));
    const int32_t bottom = most_int(-90, (int32_t)floorf(se.y)), top = least_int(90, (int32_t)floorf(nw.y));
    for (int32_t y = bottom; y <= top; ++y) for (int32_t x = left; x <= right; ++x) {
        const int32_t cell = (y + 90) * CG_CELL_ROW + x + 180;
        offer_towns(c, a, a->major_count + (cell ? a->cell_ends[cell - 1] : 0), a->major_count + a->cell_ends[cell], &l);
    }
    return l.count;
}

int32_t cg_chart_street_names(const cg_chart *c, const cg_streets *s, float ui, cg_street_name *out, int32_t limit) {
    if (!c || c->w < 1 || c->zoom < 260) return 0;
    int32_t count = 0;
    for (int32_t k = 0; k < cg_streets_parts(s); ++k) {
        int32_t n;
        const cg_street *r = cg_streets_part(s, k, &n);
        for (; n > 0; --n, ++r) {
            if (!r->name || (r->rank >= 3 && c->zoom < 1800) || (r->rank == 2 && c->zoom < 560)) continue;
            if (((r->line.right - r->line.left) + (r->line.top - r->line.bottom)) * c->scale < 55 * ui) continue;
            const cg_point p = cg_chart_screen(c, r->line.points[r->line.count / 2]);
            if (p.x < 0 || p.x > (float)c->w || p.y < 0 || p.y > (float)c->h) continue;
            if (out && count < limit) out[count] = (cg_street_name){p, r->name};
            ++count;
        }
    }
    return count;
}

/* ---- Drawing ---- */

bool cg_visible(const cg_chart *c, const cg_path *r) {
    const float w = (float)c->w, h = (float)c->h;
    return (r->left - c->center.x) * c->scale <= w * .5f && (r->right - c->center.x) * c->scale >= -w * .5f &&
           (r->bottom - c->center.y) * c->vertical <= h * .5f && (r->top - c->center.y) * c->vertical >= -h * .5f &&
           ((r->right - r->left) + (r->top - r->bottom)) * c->scale > .46f;
}

uint32_t cg_mix(uint32_t a, uint32_t b, float k) {
    const uint32_t x = (uint32_t)(int32_t)(255 * k), y = 255 - x;
    return (((a & 0xff00ff) * y + (b & 0xff00ff) * x) >> 8 & 0xff00ff) | (((a & 0xff00) * y + (b & 0xff00) * x) >> 8 & 0xff00);
}

static void dot(cg_chart *c, int32_t x, int32_t y, uint32_t color, float k) {
    if (x >= 0 && y >= 0 && x < c->w && y < c->h) {
        uint32_t *p = &c->pixels[(size_t)y * (size_t)c->w + (size_t)x];
        *p = cg_mix(*p, color, k);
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

void cg_stroke(cg_chart *c, cg_point p, cg_point q, uint32_t color, float opacity, bool glowing, cg_rule rule) {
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
        if (rule != CG_ANYWHERE && !cg_allowed(c, rule, flat, i, f < .5f ? j : j + 1)) continue;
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

void cg_draw_path(cg_chart *c, const cg_path *r, uint32_t color, float opacity, bool glowing, cg_rule rule) {
    if (!cg_visible(c, r)) return;
    cg_point p = cg_chart_screen(c, r->points[0]);
    for (int32_t i = 1; i < r->count; ++i) {
        const cg_point q = cg_chart_screen(c, r->points[i]);
        cg_stroke(c, p, q, color, opacity, glowing, rule);
        p = q;
    }
}

void cg_outline(cg_chart *c, const cg_path *r) {
    if (!cg_visible(c, r)) return;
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
void cg_sort_row(row *r) {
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
        cg_sort_row(r);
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

uint32_t cg_land_color(const cg_chart *c, const cg_scene *s, int32_t place, bool dim, int32_t *turn) {
    static const uint32_t greens[] = {0x83b6a4, 0xa6c8ae, 0x92bdab, 0xb9d0b2, 0x79ad9e, 0x95c5b3, 0xb0cbb0};
    return dim ? 0x486a70 : place == s->selected ? (c->zoom > 180 && s->roads ? 0xf1d9a7 : 0xffc369) : place == s->wrong ? 0xe58269 : greens[(*turn)++ * 3 % 7];
}
static void land(cg_chart *c, const cg_atlas *a, int32_t layer, const cg_scene *s, bool dim) {
    const cg_layer *in = cg_layer_at(a, layer);
    int32_t n = 0;
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *f = cg_place_at(a, i);
        for (int32_t k = 0; k < f->ring_count; ++k) cg_outline(c, &f->rings[k]);
        fill(c, cg_land_color(c, s, i, dim, &n));
    }
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *f = cg_place_at(a, i);
        for (int32_t k = 0; k < f->ring_count; ++k) cg_draw_path(c, &f->rings[k], dim ? 0x203f50 : 0x204f56, .87f, false, CG_ANYWHERE);
    }
}

static void highlight(cg_chart *c, const cg_place *f, const cg_scene *s, bool detailed) {
    if (!prepare_glow(c, s->ui)) { c->failed = true; return; }
    const cg_rule rule = detailed ? CG_BORDER : CG_ANYWHERE;
    c->around = detailed ? s->selected + 1 : 0;
    for (int32_t k = 0; k < f->ring_count; ++k) cg_draw_path(c, &f->rings[k], 0, 0, true, rule);
    if (detailed) { cg_draw_shores(c, s->streets, 0, 0, true); cg_draw_limits(c, s->streets, 0, 0, true); cg_draw_found(c, 0, 0, true); }
    for (int32_t i = 0; i < c->lit_count; ++i) {
        const int32_t at = c->lit[i];
        const float k = (float)c->glow[at] / 255.0f;
        c->pixels[at] = cg_mix(c->pixels[at], k > .65f ? cg_mix(0xffbb49, 0xfff4c2, (k - .65f) / .35f) : 0xffbb49, k);
        c->glow[at] = 0;
    }
    c->lit_count = 0;
    for (int32_t k = 0; k < f->ring_count; ++k) cg_draw_path(c, &f->rings[k], 0xfff6ce, 1, false, rule);
    if (detailed) { cg_draw_shores(c, s->streets, 0xfff6ce, 1, false); cg_draw_limits(c, s->streets, 0xfff6ce, 1, false); cg_draw_found(c, 0xfff6ce, 1, false); }
    c->around = 0;
}

const uint32_t *cg_chart_draw(cg_chart *c, const cg_atlas *a, const cg_scene *s) {
    if (!c || !a || !s || !c->pixels || !cg_layer_at(a, s->layer) || !(s->ui >= .25f && s->ui <= 16)) return NULL;
    c->low = c->h;
    c->high = 0;
    c->failed = false;
    for (int32_t y = 0; y < c->h; ++y) {
        const uint32_t color = cg_mix(0x102d43, 0x1a4658, (float)sin(y * 3.14159265358979323846 / c->h));
        uint32_t *line = c->pixels + (size_t)y * (size_t)c->w;
        for (int32_t x = 0; x < c->w; ++x) line[x] = color;
    }
    const float z = c->zoom, step = z < 2 ? 30.0f : z < 6 ? 10.0f : z < 14 ? 5.0f : z < 50 ? 2.0f : z < 130 ? 1.0f : z < 500 ? .2f : .05f;
    for (float x = -180; x < 180.01f; x += step)
        cg_stroke(c, cg_chart_screen(c, (cg_point){x, -90}), cg_chart_screen(c, (cg_point){x, 90}), 0x85b8c5, .19f, false, CG_ANYWHERE);
    for (float y = -90; y < 90.01f; y += step)
        cg_stroke(c, cg_chart_screen(c, (cg_point){-180, y}), cg_chart_screen(c, (cg_point){180, y}), 0x85b8c5, fabsf(y) < .001 ? .4f : .19f, false, CG_ANYWHERE);
    const bool detailed = s->detailed && cg_streets_parts(s->streets) > 0 && cg_draw_ground(c, a, s);
    if (!detailed) {
        if (s->layer != 0) land(c, a, 0, s, true);
        land(c, a, s->layer, s, false);
    }
    if (s->water && !detailed) {
        for (int32_t i = 0; i < cg_river_count(a); ++i) cg_draw_path(c, cg_river_at(a, i), 0x236f90, z > 3 ? .68f : .30f, false, CG_ANYWHERE);
        for (int32_t i = 0; i < cg_lake_count(a); ++i) {
            if (!cg_visible(c, cg_lake_at(a, i))) continue;
            cg_outline(c, cg_lake_at(a, i));
            fill(c, 0x225772);
        }
    }
    if (s->roads && z >= 5) {
        const int32_t level = z < 11 ? 0 : z < 19 ? 1 : 2;
        const bool overview = z < 120 || cg_streets_count(s->streets) == 0;
        for (int32_t i = 0; overview && i < cg_road_count(a); ++i) {
            const cg_road *r = cg_road_at(a, i);
            if (r->rank <= level) cg_draw_path(c, &r->line, r->rank == 0 ? 0x99553b : 0x96664c, r->rank == 0 ? .86f : .51f, false, CG_ANYWHERE);
        }
        for (int32_t k = 0; k < cg_streets_parts(s->streets); ++k) {
            int32_t n;
            const cg_street *r = cg_streets_part(s->streets, k, &n);
            const uint8_t *twin = detailed ? s->streets->parts[k].twins : NULL;
            for (int32_t i = 0; i < n; ++i, ++r) {
                if (r->name || (r->rank == 3 && z < 520) || (twin && twin[i])) continue;
                cg_draw_path(c, &r->line, r->rank < 2 ? 0x924a27 : 0x765543, r->rank < 2 ? .96f : .69f, false, CG_ANYWHERE);
            }
        }
    }
    const cg_place *chosen = cg_place_at(a, s->selected);
    if (chosen) highlight(c, chosen, s, detailed);
    c->labelled = detailed;
    const size_t n = (size_t)c->w * (size_t)c->h;
    for (size_t i = 0; i < n; ++i) c->pixels[i] |= 0xff000000u;
    return c->failed ? NULL : c->pixels;
}
