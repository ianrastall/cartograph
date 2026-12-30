/* The place whose outline is nearest: land that the coarse outlines miss belongs to it. */
#include "chart_internal.h"
#include <math.h>
#include <stdlib.h>

enum { STRETCH = 16 };                               /* edges that are tried together */


static double box_distance(const finder *f, double x, double y, float left, float bottom, float right, float top) {
    const double dx = x < left ? left - x : x > right ? x - right : 0, dy = (y < bottom ? bottom - y : y > top ? y - top : 0) * f->squeeze;
    return dx * dx + dy * dy;
}
static double edges_distance(const finder *f, double x, double y, const cg_path *r, int32_t from, double best) {
    const int32_t end = least_int(r->count, from + STRETCH);
    const cg_point before = r->points[from ? from - 1 : r->count - 1];
    double px = before.x - x, py = (before.y - y) * f->squeeze;
    for (int32_t i = from; i < end; ++i) {
        const double qx = r->points[i].x - x, qy = (r->points[i].y - y) * f->squeeze;
        const double ex = qx - px, ey = qy - py, along = ex * ex + ey * ey;
        double k = along > 0 ? -(px * ex + py * ey) / along : 0;
        k = k < 0 ? 0 : k > 1 ? 1 : k;
        const double dx = px + k * ex, dy = py + k * ey, d = dx * dx + dy * dy;
        if (d < best) best = d;
        px = qx;
        py = qy;
    }
    return best;
}
/* Pass 0: how far the nearest is. Pass 1: collects what is within `reach`. */
static double go_through(finder *f, const cg_atlas *a, int32_t layer, int32_t without, double reach, bool collect) {
    const cg_layer *in = cg_layer_at(a, layer);
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *p = cg_place_at(a, i);
        for (int32_t k = 0; i != without && k < p->ring_count; ++k) {
            const cg_path *r = &p->rings[k];
            if (r->count < 3 || box_distance(f, f->x, f->y, r->left, r->bottom, r->right, r->top) > reach) continue;
            for (int32_t from = 0; from < r->count; from += STRETCH) {
                if (!collect) { reach = edges_distance(f, f->x, f->y, r, from, reach); continue; }
                const cg_point q = r->points[from ? from - 1 : r->count - 1];
                stretch s = {q.x, q.y, q.x, q.y, r, from, (uint16_t)(i + 1)};
                for (int32_t j = from; j < least_int(r->count, from + STRETCH); ++j) {
                    s.left = least(s.left, r->points[j].x);
                    s.right = most(s.right, r->points[j].x);
                    s.bottom = least(s.bottom, r->points[j].y);
                    s.top = most(s.top, r->points[j].y);
                }
                if (box_distance(f, f->x, f->y, s.left, s.bottom, s.right, s.top) > reach) continue;
                if (f->count == f->room) {
                    const int32_t room = f->room ? f->room * 2 : 256;
                    stretch *near = realloc(f->near, (size_t)room * sizeof *near);
                    if (!near) { f->failed = true; return reach; }
                    f->near = near;
                    f->room = room;
                }
                f->near[f->count++] = s;
            }
        }
    }
    return reach;
}
static uint16_t nearest(finder *f, double x, double y, float *distance) {
    if (!f->count) return 0;
    const stretch *found = &f->near[f->last];
    double best = edges_distance(f, x, y, found->ring, found->from, INFINITY);
    for (int32_t i = 0; i < f->count; ++i) {
        const stretch *s = &f->near[i];
        if (box_distance(f, x, y, s->left, s->bottom, s->right, s->top) >= best) continue;
        const double d = edges_distance(f, x, y, s->ring, s->from, best);
        if (d < best) { best = d; found = s; }
    }
    f->last = (int32_t)(found - f->near);
    if (distance) *distance = (float)sqrt(best);
    return found->label;
}

finder cg_find_start(const cg_chart *c, const cg_atlas *a, int32_t layer, int32_t parent) {
    const cg_point low = cg_chart_geo(c, (cg_point){0, (float)c->h}), high = cg_chart_geo(c, (cg_point){(float)c->w, 0});
    finder f = {.x = (low.x + (double)high.x) / 2, .y = (low.y + (double)high.y) / 2, .squeeze = c->vertical / c->scale};
    int32_t step;
    frexpf(8 / c->scale, &step);                                      /* a square is 8 to 16 pixels wide, and stays in place when the map moves */
    f.size = ldexp(1, step);
    f.first_column = (int32_t)floor(low.x / f.size);
    f.first_row = (int32_t)floor(low.y / f.size);
    f.columns = (int32_t)floor(high.x / f.size) - f.first_column + 2;
    f.rows = (int32_t)floor(high.y / f.size) - f.first_row + 2;
    f.corners = calloc((size_t)f.columns * (size_t)f.rows, sizeof *f.corners);
    f.distances = calloc((size_t)f.columns * (size_t)f.rows, sizeof *f.distances);
    f.failed = !f.corners || !f.distances;
    double d = go_through(&f, a, layer, -1, INFINITY, false);
    if (layer) d = go_through(&f, a, 0, parent, d, false);
    const double wide = (high.x - low.x) / 2 + f.size, tall = ((high.y - low.y) / 2 + f.size) * f.squeeze;
    const double reach = (sqrt(d) + 2 * sqrt(wide * wide + tall * tall)) * 1.001;
    go_through(&f, a, layer, -1, reach * reach, true);
    if (layer) go_through(&f, a, 0, parent, reach * reach, true);
    return f;
}
static uint16_t corner(finder *f, int32_t column, int32_t line) {
    const size_t at = (size_t)line * (size_t)f->columns + (size_t)column;
    if (!f->corners[at]) f->corners[at] = nearest(f, (f->first_column + column) * f->size, (f->first_row + line) * f->size, &f->distances[at]);
    return f->corners[at];
}
uint16_t cg_find_owner(finder *f, cg_point at, bool sea) {
    const int32_t x = most_int(0, least_int(f->columns - 2, (int32_t)floor(at.x / f->size) - f->first_column));
    const int32_t y = most_int(0, least_int(f->rows - 2, (int32_t)floor(at.y / f->size) - f->first_row));
    const uint16_t l = corner(f, x, y);
    /* No sea in the whole tile may mean that it was left out. Ten kilometers are more than the outlines are wrong. */
    if (!sea && f->distances[(size_t)y * (size_t)f->columns + (size_t)x] > .1f) return 0;
    return l == corner(f, x + 1, y) && l == corner(f, x, y + 1) && l == corner(f, x + 1, y + 1) ? l : nearest(f, at.x, at.y, NULL);
}

uint16_t cg_find_allowed(finder *f, cg_point at, bool (*allowed)(void *, uint16_t), void *with) {
    double best = INFINITY;
    uint16_t label = 0;
    for (int32_t i = 0; i < f->count; ++i) {
        const stretch *s = &f->near[i];
        if (box_distance(f, at.x, at.y, s->left, s->bottom, s->right, s->top) < best) {
            if (!allowed(with, s->label)) continue;
            const double d = edges_distance(f, at.x, at.y, s->ring, s->from, best);
            if (d < best) { best = d; label = s->label; }
        }
    }
    return label;
}
void cg_find_end(finder *f) {
    free(f->near);
    free(f->corners);
    free(f->distances);
    *f = (finder){0};
}
