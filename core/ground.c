/* Land, borders and water at close zoom. The outlines of the atlas say whose land it is, and the tiles say what is sea
   and where borders run (borders.c).
   Each pixel first gets a label, the place it belongs to. The sea takes labels away, and land that the coarse outlines
   miss gets that of the nearest place. Colors and borders follow from the labels. */
#include "chart_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

int32_t cg_chart_pick(const cg_chart *c, const cg_atlas *a, int32_t layer, cg_point p) {
    const cg_layer *in = cg_layer_at(a, layer);
    if (!in || !c->labelled || c->front_first != in->first + 1) return cg_pick(a, layer, cg_chart_geo(c, p));
    if (!(p.x >= 0 && p.y >= 0 && p.x < (float)c->w && p.y < (float)c->h)) return -1;
    const int32_t l = c->labels[(size_t)p.y * (size_t)c->w + (size_t)p.x];
    return l >= c->front_first && l < c->front_end ? l - 1 : -1;
}

static size_t pixel(const cg_chart *c, int32_t x, int32_t y) {
    x = most_int(0, least_int(c->w - 1, x));
    y = most_int(0, least_int(c->h - 1, y));
    return (size_t)y * (size_t)c->w + (size_t)x;
}
bool cg_allowed(const cg_chart *c, cg_rule rule, bool flat, int32_t along, int32_t across) {
    const int32_t x = flat ? along : across, y = flat ? across : along;
    if (rule == CG_COAST || rule == CG_FINE_RIVER || rule == CG_FINE_BORDER) {
        if (x < c->clip.left || x >= c->clip.right || y < c->clip.top || y >= c->clip.bottom) return false;
        /* The sea comes in pieces, and not every edge is a shore. Two pixels to each side: */
        for (int32_t k = -2; rule == CG_COAST && k <= 2; ++k) {
            const int32_t l = c->labels[flat ? pixel(c, x, y + k) : pixel(c, x + k, y)];
            if (c->around ? l == c->around : l != 0) return true;
        }
        if (rule == CG_COAST) return false;
    }
    const size_t at = pixel(c, x, y);
    const uint8_t wet = c->wet[at];
    /* A coarse border beside a better one */
    for (int32_t k = -2; (rule == CG_BORDER || rule == CG_BORDER_BEHIND) && k <= 2; ++k)
        if (c->wet[flat ? pixel(c, x, y + k) : pixel(c, x + k, y)] & BORDER) return false;
    if (rule == CG_COARSE_RIVER) return !(wet & KNOWN);
    if (rule == CG_FINE_RIVER) return !(wet & (OCEAN | WATER));
    if (rule == CG_BORDER_BEHIND && c->labels[at] >= c->front_first && c->labels[at] < c->front_end) return false;
    if (!(wet & KNOWN)) return true;
    const int32_t one = c->labels[flat ? pixel(c, x, y - 2) : pixel(c, x - 2, y)], other = c->labels[flat ? pixel(c, x, y + 2) : pixel(c, x + 2, y)];
    if (!one || !other || one == other) return false;
    return !c->around || one == c->around || other == c->around;
}

/* ---- Filling ---- */

static void fill_labels(cg_chart *c, uint16_t label) {
    for (int32_t y = c->low; y < c->high; ++y) {
        row *r = &c->rows[y];
        cg_sort_row(r);
        uint16_t *line = c->labels + (size_t)y * (size_t)c->w;
        for (int32_t i = 1; i < r->count; i += 2) {
            const int32_t stop = least_int(c->w, (int32_t)(r->x[i] + .5f));
            for (int32_t x = most_int(0, (int32_t)(r->x[i - 1] + .5f)); x < stop; ++x) line[x] = label;
        }
        r->count = 0;
    }
    c->low = c->h;
    c->high = 0;
}
static void fill_wet(cg_chart *c, uint8_t bit, box in) {
    for (int32_t y = c->low; y < c->high; ++y) {
        row *r = &c->rows[y];
        cg_sort_row(r);
        uint8_t *line = c->wet + (size_t)y * (size_t)c->w;
        for (int32_t i = 1; y >= in.top && y < in.bottom && i < r->count; i += 2) {
            const int32_t stop = least_int(in.right, (int32_t)(r->x[i] + .5f));
            for (int32_t x = most_int(in.left, (int32_t)(r->x[i - 1] + .5f)); x < stop; ++x) line[x] |= bit;
        }
        r->count = 0;
    }
    c->low = c->h;
    c->high = 0;
}

static double latitude(double row, double across) { return 180 / 3.14159265358979323846 * atan(sinh(3.14159265358979323846 * (1 - 2 * row / across))); }
static int32_t to_pixel(float v, int32_t most_) { return v <= 0 ? 0 : v >= (float)most_ ? most_ : (int32_t)(v + .5f); }
/* Neighbours share their edges, so no pixel belongs to two tiles. */
static box square_of(const cg_chart *c, const cg_tile *t) {
    const cg_point a = cg_chart_screen(c, (cg_point){(float)(360.0 * t->column / t->across - 180), (float)latitude(t->row, t->across)});
    const cg_point b = cg_chart_screen(c, (cg_point){(float)(360.0 * (t->column + 1) / t->across - 180), (float)latitude(t->row + 1.0, t->across)});
    return (box){to_pixel(a.x, c->w), to_pixel(a.y, c->h), to_pixel(b.x, c->w), to_pixel(b.y, c->h)};
}
static void mark_tile(cg_chart *c, const cg_part *part) {
    const cg_tile *t = part->tile;
    const box in = square_of(c, t);
    if (in.left >= in.right || in.top >= in.bottom) return;
    bool sea = false;                                                 /* some regions leave it out near their edge, where others have it */
    for (int32_t i = 0; i < t->shape_count && !sea; ++i) sea = t->shapes[i].kind == CG_OCEAN;
    for (int32_t y = in.top; (sea || !part->again) && y < in.bottom; ++y) {
        uint8_t *line = c->wet + (size_t)y * (size_t)c->w;
        for (int32_t x = in.left; x < in.right; ++x) line[x] |= sea ? KNOWN | SEA : KNOWN;
    }
    const uint8_t *twins = part->twins ? part->twins + t->count : NULL;
    for (int32_t i = 0, end; i < t->shape_count; i = end) {
        const cg_shape_kind kind = t->shapes[i].kind;
        end = i + 1;
        if (kind != CG_WATER && kind != CG_OCEAN) continue;
        /* The shores of the sea lie between its rings. */
        bool again = !twins || twins[i];
        while (!t->shapes[end - 1].last && end < t->shape_count) { again = again && (t->shapes[end].kind != kind || !twins || twins[end]); ++end; }
        if (twins && again) continue;
        for (int32_t k = i; k < end; ++k) if (t->shapes[k].kind == kind) cg_outline(c, &t->shapes[k].line);
        fill_wet(c, kind == CG_OCEAN ? OCEAN : WATER, in);
    }
}

void cg_mark_wet(cg_chart *c, const cg_streets *s) {
    for (int32_t i = 0; i < s->tile_count; ++i) mark_tile(c, &s->parts[i]);
}

/* ---- Borders in land that was found ---- */

/* Other borders come from the outlines. */
static void add_seam(cg_chart *c, size_t at, bool first, uint16_t here) {
    const size_t w = (size_t)c->w;
    const uint16_t left = !first && c->wet[at - 1] & FOUND ? c->labels[at - 1] : 0, above = at >= w && c->wet[at - w] & FOUND ? c->labels[at - w] : 0;
    if ((!left || left == here) && (!above || above == here)) return;
    if (c->seam_count == c->seam_room) {
        const int32_t room = c->seam_room ? c->seam_room * 2 : 256;
        seam *more = realloc(c->seams, (size_t)room * sizeof *more);
        if (!more) return;
        c->seams = more;
        c->seam_room = room;
    }
    c->seams[c->seam_count++] = (seam){(int32_t)at, here, left, above};
}
void cg_draw_found(cg_chart *c, uint32_t color, float opacity, bool glowing) {
    for (int32_t i = 0; i < c->seam_count; ++i) {
        const seam *s = &c->seams[i];
        if (c->around && s->here != c->around && s->left != c->around && s->above != c->around) continue;
        const cg_point p = {(float)(s->at % c->w), (float)(s->at / c->w)};
        if (glowing) cg_stroke(c, p, (cg_point){p.x + 1, p.y}, 0, 0, true, CG_ANYWHERE);
        else c->pixels[s->at] = cg_mix(c->pixels[s->at], color, opacity);
    }
}

/* ---- */

void cg_draw_limits(cg_chart *c, const cg_streets *s, uint32_t color, float opacity, bool glowing) {
    for (int32_t k = 0; c->sorted && k < s->tile_count; ++k) {
        const cg_tile *t = s->parts[k].tile;
        const uint8_t *twins = s->parts[k].twins;
        c->clip = square_of(c, t);
        for (int32_t i = 0; i < t->shape_count; ++i) {
            if (t->shapes[i].kind == CG_LIMIT && !(twins && twins[t->count + i])) cg_draw_path(c, &t->shapes[i].line, color, opacity, glowing, CG_FINE_BORDER);
        }
    }
}
void cg_draw_shores(cg_chart *c, const cg_streets *s, uint32_t color, float opacity, bool glowing) {
    for (int32_t k = 0; k < s->tile_count; ++k) {
        const cg_tile *t = s->parts[k].tile;
        const uint8_t *twins = s->parts[k].twins;
        c->clip = square_of(c, t);
        for (int32_t i = 0; i < t->shape_count; ++i) {
            if (t->shapes[i].kind == CG_SHORE && !(twins && twins[t->count + i])) cg_draw_path(c, &t->shapes[i].line, color, opacity, glowing, CG_COAST);
        }
    }
}

bool cg_prepare_ground(cg_chart *c, const cg_atlas *a) {
    const size_t n = (size_t)c->w * (size_t)c->h;
    if (!c->labels) c->labels = malloc(n * sizeof *c->labels);
    if (!c->wet) c->wet = malloc(n);
    uint32_t *paint = realloc(c->paint, (size_t)(a->place_count + 1) * sizeof *paint);
    if (paint) c->paint = paint;
    if (!c->labels || !c->wet || !paint || a->place_count >= 65535) return false;
    memset(c->labels, 0, n * sizeof *c->labels);
    memset(c->wet, 0, n);
    c->seam_count = 0;
    return true;
}

void cg_label_places(cg_chart *c, const cg_atlas *a, int32_t layer, const cg_scene *s) {
    const cg_layer *in = cg_layer_at(a, layer);
    int32_t turn = 0;
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *p = cg_place_at(a, i);
        for (int32_t k = 0; k < p->ring_count; ++k) cg_outline(c, &p->rings[k]);
        if (s) c->paint[i + 1] = cg_land_color(c, s, i, layer != s->layer, &turn);
        fill_labels(c, (uint16_t)(i + 1));
    }
}
/* The outlines of a country and of its divisions differ a little. */
void cg_clear_spare(cg_chart *c, int32_t parent) {
    const size_t n = (size_t)c->w * (size_t)c->h;
    for (size_t i = 0; i < n; ++i) if (c->labels[i] == parent + 1 && (c->wet[i] & (KNOWN | OCEAN)) == KNOWN) { c->labels[i] = 0; c->wet[i] |= SPARE; }
}
static void draw_borders(cg_chart *c, const cg_atlas *a, int32_t layer, bool behind) {
    const cg_layer *in = cg_layer_at(a, layer);
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *p = cg_place_at(a, i);
        for (int32_t k = 0; k < p->ring_count; ++k)
            cg_draw_path(c, &p->rings[k], behind ? 0x203f50 : 0x204f56, .87f, false, behind ? CG_BORDER_BEHIND : CG_BORDER);
    }
}

bool cg_draw_ground(cg_chart *c, const cg_atlas *a, const cg_scene *s) {
    if (!cg_prepare_ground(c, a)) return false;
    const cg_layer *front = cg_layer_at(a, s->layer);
    c->front_first = front->first + 1;
    c->front_end = front->first + front->count + 1;
    int32_t parent = -2;                                              /* the country whose divisions are in front */
    for (int32_t i = 0; s->layer && i < cg_layer_at(a, 0)->count; ++i) if (strcmp(cg_place_at(a, i)->name, front->country) == 0) parent = i;
    if (s->layer) cg_label_places(c, a, 0, s);
    cg_label_places(c, a, s->layer, s);
    cg_mark_wet(c, s->streets);
    if (s->layer) cg_clear_spare(c, parent);
    cg_sort_land(c, a, s, parent);

    finder f = {0};
    bool started = false;
    for (int32_t y = 0; y < c->h; ++y) {
        const size_t start = (size_t)y * (size_t)c->w;
        uint16_t *labels = c->labels + start;
        uint8_t *wet = c->wet + start;
        uint32_t *pixels = c->pixels + start;
        for (int32_t x = 0; x < c->w; ++x) {
            if (wet[x] & OCEAN) { labels[x] = 0; continue; }
            if (!labels[x] && (wet[x] & (SPARE | WATER)) == (SPARE | WATER)) labels[x] = (uint16_t)(parent + 1);
            if (!labels[x] && wet[x] & KNOWN && !(wet[x] & WATER)) {
                if (!started) f = cg_find_start(c, a, s->layer, parent);
                started = true;
                if (!f.failed) labels[x] = cg_find_owner(&f, cg_chart_geo(c, (cg_point){(float)x + .5f, (float)y + .5f}), (wet[x] & (SEA | SPARE)) == SEA);
                if (!labels[x] && wet[x] & SPARE) labels[x] = (uint16_t)(parent + 1);
                wet[x] |= FOUND;
                if (labels[x]) add_seam(c, start + (size_t)x, x == 0, labels[x]);
            } else if (wet[x] & FOUND && labels[x]) add_seam(c, start + (size_t)x, x == 0, labels[x]);
            if (labels[x]) pixels[x] = c->paint[labels[x]];
        }
    }
    cg_find_end(&f);
    if (s->layer) draw_borders(c, a, 0, true);
    draw_borders(c, a, s->layer, false);
    cg_draw_limits(c, s->streets, 0x204f56, .87f, false);
    cg_draw_found(c, 0x204f56, .87f, false);
    cg_draw_shores(c, s->streets, 0x204f56, .87f, false);
    if (!s->water) return true;

    for (int32_t i = 0; i < cg_river_count(a); ++i) cg_draw_path(c, cg_river_at(a, i), 0x236f90, .68f, false, CG_COARSE_RIVER);
    for (int32_t i = 0; i < cg_lake_count(a); ++i) if (cg_visible(c, cg_lake_at(a, i))) {
        cg_outline(c, cg_lake_at(a, i));
        for (int32_t y = c->low; y < c->high; ++y) {                  /* only where nothing better is known */
            row *r = &c->rows[y];
            cg_sort_row(r);
            const size_t start = (size_t)y * (size_t)c->w;
            for (int32_t k = 1; k < r->count; k += 2) {
                const int32_t stop = least_int(c->w, (int32_t)(r->x[k] + .5f));
                for (int32_t x = most_int(0, (int32_t)(r->x[k - 1] + .5f)); x < stop; ++x) if (!(c->wet[start + (size_t)x] & KNOWN)) c->pixels[start + (size_t)x] = 0x225772;
            }
            r->count = 0;
        }
        c->low = c->h;
        c->high = 0;
    }
    const size_t n = (size_t)c->w * (size_t)c->h;
    for (size_t i = 0; i < n; ++i) if ((c->wet[i] & (WATER | OCEAN)) == WATER) c->pixels[i] = 0x225772;
    for (int32_t k = 0; k < s->streets->tile_count; ++k) {
        const cg_part *part = &s->streets->parts[k];
        c->clip = square_of(c, part->tile);
        for (int32_t i = 0; i < part->tile->shape_count; ++i) {
            const cg_shape *q = &part->tile->shapes[i];
            if ((q->kind != CG_RIVER && q->kind != CG_STREAM) || (part->twins && part->twins[part->tile->count + i])) continue;
            cg_draw_path(c, &q->line, 0x236f90, q->kind == CG_RIVER ? .68f : .45f, false, CG_FINE_RIVER);
        }
    }
    return true;
}
