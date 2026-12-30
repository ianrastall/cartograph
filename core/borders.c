/* The tiles know exactly where borders run, but not whose they are. So they cut the land into pieces, and each piece
   gets the places that the atlas has in the heart of it: those which reach further from their coarse outline
   than such an outline is wrong. A part of a place that is too small for that goes to the piece that fits it best. That is decided for a wider area than the picture (`wide`), as a close view may lie
   entirely in land which the atlas gives to the wrong side. Where the tiles have no border between two places of the
   atlas, one piece has both, and the coarse border between them stays. */
#include "chart_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- Pieces of land: rows of pixels that touch, and are not cut by sea or a border ---- */

typedef struct run { int32_t left, right, up; } run;              /* `up` leads to the first run of the piece */
/* How much of a piece something has. In the wide picture `what` is a label, in the other a piece of the wide one. */
typedef struct share { int32_t piece, what; int32_t count; bool deep, allowed; } share;
typedef struct pieces {
    run *runs;            int32_t count, room;
    int32_t *starts;                                 /* the first run of each row, and the end */
    share *shares;        size_t used, mask;         /* a hash table; count 0: empty */
    int32_t *areas;                                  /* by the first run */
    int32_t *owners, *allowed;                       /* by the first run: the only label, and how many are allowed */
    bool failed;
} pieces;

static void drop(pieces *p) {
    if (!p) return;
    free(p->runs);
    free(p->starts);
    free(p->shares);
    free(p->areas);
    free(p->owners);
    free(p->allowed);
    free(p);
}
static int32_t top_of(pieces *p, int32_t i) {
    while (p->runs[i].up != i) i = p->runs[i].up = p->runs[p->runs[i].up].up;
    return i;
}
/* Pixels of one kind can be in one piece. 0: in none */
static int32_t kind_of(const cg_chart *c, size_t at, bool by_place) {
    return by_place ? c->labels[at] : (c->wet[at] & (KNOWN | OCEAN | BORDER)) == KNOWN;
}

/* The land; or `by_place`, the parts of places as the atlas has them: Gaza is one, the West Bank another. */
static pieces *cut(const cg_chart *c, bool by_place) {
    pieces *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->starts = malloc((size_t)(c->h + 1) * sizeof *p->starts);
    if (!p->starts) { drop(p); return NULL; }
    for (int32_t y = 0; y < c->h; ++y) {
        const size_t start = (size_t)y * (size_t)c->w;
        const int32_t first = p->starts[y] = p->count;
        int32_t above = y ? p->starts[y - 1] : first;
        for (int32_t x = 0; x < c->w;) {
            const int32_t kind = kind_of(c, start + (size_t)x, by_place), left = x;
            while (x < c->w && kind_of(c, start + (size_t)x, by_place) == kind) ++x;
            if (!kind) continue;
            if (p->count == p->room) {
                const int32_t room = p->room ? p->room * 2 : 4096;
                run *runs = realloc(p->runs, (size_t)room * sizeof *runs);
                if (!runs) { drop(p); return NULL; }
                p->runs = runs;
                p->room = room;
            }
            const int32_t here = p->count++;
            p->runs[here] = (run){left, x, here};
            while (above < first && p->runs[above].right <= left) ++above;
            for (int32_t i = above; i < first && p->runs[i].left < x; ++i) {
                if (by_place && kind_of(c, start - (size_t)c->w + (size_t)p->runs[i].left, true) != kind) continue;
                const int32_t one = top_of(p, i), other = top_of(p, here);
                if (one < other) p->runs[other].up = one; else p->runs[one].up = other;
            }
        }
    }
    p->starts[c->h] = p->count;
    return p;
}
static int32_t piece_at(pieces *p, const cg_chart *c, int32_t x, int32_t y) {
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) return -1;
    int32_t low = p->starts[y], high = p->starts[y + 1];
    while (low < high) {
        const int32_t middle = low + (high - low) / 2;
        if (p->runs[middle].right <= x) low = middle + 1; else high = middle;
    }
    return low < p->starts[y + 1] && p->runs[low].left <= x ? top_of(p, low) : -1;
}

static share *place_of(const pieces *p, int32_t piece, int32_t what) {
    size_t i = (size_t)(((uint64_t)(uint32_t)piece << 32 | (uint32_t)what) * 0x9e3779b97f4a7c15u >> 20) & p->mask;
    while (p->shares[i].count && (p->shares[i].piece != piece || p->shares[i].what != what)) i = (i + 1) & p->mask;
    return &p->shares[i];
}
static void add_share(pieces *p, int32_t piece, int32_t what, int32_t count, bool deep) {
    if (p->failed) return;
    if (!p->shares || p->used * 2 > p->mask) {
        const pieces old = *p;
        p->mask = old.shares ? old.mask * 2 + 1 : 1023;
        p->shares = calloc(p->mask + 1, sizeof *p->shares);
        if (!p->shares) { p->shares = old.shares; p->mask = old.mask; p->failed = true; return; }
        for (size_t i = 0; old.shares && i <= old.mask; ++i) if (old.shares[i].count) *place_of(p, old.shares[i].piece, old.shares[i].what) = old.shares[i];
        free(old.shares);
    }
    share *s = place_of(p, piece, what);
    if (!s->count) { *s = (share){.piece = piece, .what = what}; ++p->used; }
    s->count += count;
    s->deep = s->deep || deep;
}

/* ---- Borders as pixels that nothing passes ---- */

static void mark_line(cg_chart *c, cg_point p, cg_point q) {
    const float w = (float)c->w, h = (float)c->h;
    if ((p.x < 0 && q.x < 0) || (p.y < 0 && q.y < 0) || (p.x >= w && q.x >= w) || (p.y >= h && q.y >= h)) return;
    /* One pixel for each step of the longer side: neighbours at least touch at a corner, and pieces do not join there. */
    const bool flat = fabsf(q.x - p.x) > fabsf(q.y - p.y);
    if (flat ? p.x > q.x : p.y > q.y) { const cg_point swap = p; p = q; q = swap; }
    const float a = floorf(flat ? p.x : p.y), b = floorf(flat ? q.x : q.y), from = flat ? p.y : p.x, to = flat ? q.y : q.x;
    const float length = flat ? q.x - p.x : q.y - p.y, limit = flat ? w : h;
    for (float i = most(a, 0); i <= least(b, limit - 1); ++i) {
        const float k = length > 0 ? most(0, least(1, (i + .5f - (flat ? p.x : p.y)) / length)) : 0;
        const float across = floorf(from + k * (to - from));
        if (across < 0 || across >= (flat ? h : w)) continue;
        uint8_t *wet = &c->wet[flat ? (size_t)across * (size_t)c->w + (size_t)i : (size_t)i * (size_t)c->w + (size_t)across];
        if (*wet & KNOWN) *wet |= BORDER;
    }
}
static void mark_limits(cg_chart *c, const cg_streets *s) {
    for (int32_t k = 0; k < s->tile_count; ++k) {
        const cg_part *part = &s->parts[k];
        for (int32_t i = 0; i < part->tile->shape_count; ++i) {
            const cg_path *r = &part->tile->shapes[i].line;
            if (part->tile->shapes[i].kind != CG_LIMIT || (part->twins && part->twins[part->tile->count + i]) || !cg_visible(c, r)) continue;
            cg_point p = cg_chart_screen(c, r->points[0]);
            for (int32_t j = 1; j < r->count; ++j) {
                const cg_point q = cg_chart_screen(c, r->points[j]);
                mark_line(c, p, q);
                p = q;
            }
        }
    }
}

/* ---- The wide picture ---- */

/* Steps from each pixel to the nearest border of the atlas, up to 255 */
static uint8_t *depths(const cg_chart *c) {
    const int32_t w = c->w, h = c->h;
    uint8_t *d = malloc((size_t)w * (size_t)h);
    if (!d) return NULL;
    const uint16_t *l = c->labels;
    for (int32_t y = 0; y < h; ++y) for (int32_t x = 0; x < w; ++x) {
        const size_t at = (size_t)y * (size_t)w + (size_t)x;
        const bool edge = l[at] && ((x && l[at - 1] && l[at - 1] != l[at]) || (y && l[at - (size_t)w] && l[at - (size_t)w] != l[at]) ||
            (x + 1 < w && l[at + 1] && l[at + 1] != l[at]) || (y + 1 < h && l[at + (size_t)w] && l[at + (size_t)w] != l[at]));
        const int32_t near = least_int(x ? d[at - 1] : 255, y ? d[at - (size_t)w] : 255);
        d[at] = (uint8_t)(edge ? 0 : least_int(255, near + 1));
    }
    for (int32_t y = h - 1; y >= 0; --y) for (int32_t x = w - 1; x >= 0; --x) {
        const size_t at = (size_t)y * (size_t)w + (size_t)x;
        const int32_t near = least_int(x + 1 < w ? d[at + 1] : 255, y + 1 < h ? d[at + (size_t)w] : 255);
        d[at] = (uint8_t)least_int(d[at], near + 1);
    }
    return d;
}

/* Which places each piece may have */
static bool decide(const cg_chart *c, pieces *p) {
    uint8_t *depth = depths(c);
    pieces *parts = cut(c, true), by_part = {0};                      /* by_part: only for its table, in which `what` is a part */
    p->areas = calloc((size_t)p->count + 1, sizeof *p->areas);
    p->owners = calloc((size_t)p->count + 1, sizeof *p->owners);
    p->allowed = calloc((size_t)p->count + 1, sizeof *p->allowed);
    /* For each part: its label, whether it is deep in any piece, and the piece that fits it best */
    typedef struct best { double fit; share *in; int32_t label; bool deep; } best;
    best *bests = calloc(parts ? (size_t)parts->count + 1 : 1, sizeof *bests), *most_ = calloc((size_t)p->count + 1, sizeof *most_);
    bool ok = depth && parts && p->areas && p->owners && p->allowed && bests && most_;
    const int32_t wrong = most_int(3, (int32_t)(.08f * c->scale));     /* near Basel it is 6 kilometers */
    for (int32_t y = 0; ok && y < c->h; ++y) {
        const size_t start = (size_t)y * (size_t)c->w;
        int32_t part = parts->starts[y];
        for (int32_t i = p->starts[y]; i < p->starts[y + 1]; ++i) {
            const int32_t piece = top_of(p, i), right = p->runs[i].right;
            p->areas[piece] += right - p->runs[i].left;
            while (part < parts->starts[y + 1] && parts->runs[part].right <= p->runs[i].left) ++part;
            for (int32_t k = part; k < parts->starts[y + 1] && parts->runs[k].left < right; ++k) {
                const int32_t from = most_int(p->runs[i].left, parts->runs[k].left), to = least_int(right, parts->runs[k].right), what = top_of(parts, k);
                bool deep = false;
                for (int32_t x = from; x < to && !deep; ++x) deep = depth[start + (size_t)x] > wrong;
                add_share(&by_part, piece, what, to - from, deep);
                bests[what].label = c->labels[start + (size_t)from];
            }
        }
    }
    ok = ok && !by_part.failed;
    const size_t slots = ok && by_part.shares ? by_part.mask + 1 : 0;
    for (size_t i = 0; i < slots; ++i) if (by_part.shares[i].count && by_part.shares[i].deep) { by_part.shares[i].allowed = true; bests[by_part.shares[i].what].deep = true; }
    /* Small parts are nowhere deep. They go where they and the piece cover each other best. */
    for (size_t i = 0; i < slots; ++i) {
        share *q = &by_part.shares[i];
        if (!q->count || bests[q->what].deep) continue;
        const double fit = (double)q->count * q->count / p->areas[q->piece];
        if (fit > bests[q->what].fit) { bests[q->what].fit = fit; bests[q->what].in = q; }
    }
    for (int32_t i = 0; ok && i < parts->count; ++i) if (!bests[i].deep && bests[i].in) bests[i].in->allowed = true;
    /* From parts to places */
    for (size_t i = 0; i < slots; ++i) {
        const share *q = &by_part.shares[i];
        if (!q->count) continue;
        const int32_t label = bests[q->what].label;
        add_share(p, q->piece, label, q->count, q->deep);
        if (p->failed) break;
        if (q->allowed) place_of(p, q->piece, label)->allowed = true;
    }
    ok = ok && !p->failed;
    for (size_t i = 0; ok && p->shares && i <= p->mask; ++i) if (p->shares[i].allowed) { ++p->allowed[p->shares[i].piece]; p->owners[p->shares[i].piece] = p->shares[i].what; }
    /* The rest go to whoever has most of them, but not what is left between two lines for the same border. */
    for (size_t i = 0; ok && p->shares && i <= p->mask; ++i) {
        share *q = &p->shares[i];
        if (q->count && p->areas[q->piece] > 16 && !p->allowed[q->piece] && q->count > most_[q->piece].fit) { most_[q->piece].fit = q->count; most_[q->piece].in = q; }
    }
    for (int32_t i = 0; ok && i < p->count; ++i) if (most_[i].in) { most_[i].in->allowed = true; p->allowed[i] = 1; p->owners[i] = most_[i].in->what; }
    free(by_part.shares);
    free(most_);
    free(bests);
    drop(parts);
    free(depth);
    return ok;
}

void cg_forget_wide(cg_chart *c) {
    drop(c->wide_pieces);
    c->wide_pieces = NULL;
    c->wide_number = 0;
}
static bool make_wide(cg_chart *c, const cg_atlas *a, const cg_scene *s, int32_t parent) {
    if (c->wide_number == s->streets->number && c->wide_number && c->wide_atlas == a && c->wide_layer == s->layer) return c->wide_pieces != NULL;
    cg_forget_wide(c);
    c->wide_number = s->streets->number;
    c->wide_atlas = a;
    c->wide_layer = s->layer;
    if (!c->wide) c->wide = cg_chart_create();
    const cg_point nw = s->streets->around->north_west, se = s->streets->around->south_east;
    const float across = se.x - nw.x, down = nw.y - se.y;
    if (!c->wide || !(across > 0 && down > 0)) return false;
    cg_chart *w = c->wide;
    const float larger = most(across, down);
    if (cg_chart_resize(w, most_int(64, (int32_t)(1024 * across / larger)), most_int(64, (int32_t)(1024 * down / larger))) != CG_OK) return false;
    cg_chart_view(w, (cg_point){(nw.x + se.x) / 2, (nw.y + se.y) / 2}, least((float)w->w / across, (float)w->h / down) / least((float)w->w / 366, (float)w->h / 183));
    if (!cg_prepare_ground(w, a)) return false;
    if (s->layer) cg_label_places(w, a, 0, NULL);
    cg_label_places(w, a, s->layer, NULL);
    cg_mark_wet(w, s->streets->around);
    if (s->layer) cg_clear_spare(w, parent);
    mark_limits(w, s->streets->around);
    if (w->failed) return false;
    c->wide_pieces = cut(w, false);
    if (c->wide_pieces && !decide(w, c->wide_pieces)) { drop(c->wide_pieces); c->wide_pieces = NULL; }
    return c->wide_pieces != NULL;
}

/* ---- The picture ---- */

typedef struct permit { const pieces *in; int32_t piece; } permit;
static bool is_allowed(void *with, uint16_t label) {
    const permit *p = with;
    return p->in->shares && place_of(p->in, p->piece, label)->allowed;
}

static bool wide_sea(const cg_chart *w, int32_t x, int32_t y) {
    return x >= 0 && y >= 0 && x < w->w && y < w->h && w->wet[(size_t)y * (size_t)w->w + (size_t)x] & SEA;
}

/* Border pixels take the label of a neighbour. */
static void label_limits(cg_chart *c) {
    const size_t w = (size_t)c->w;
    for (int32_t y = 0; y < c->h; ++y) for (int32_t x = 0; x < c->w; ++x) {
        const size_t at = (size_t)y * w + (size_t)x;
        if ((c->wet[at] & (BORDER | OCEAN)) != BORDER) continue;
        const uint16_t l = x && c->labels[at - 1] && !(c->wet[at - 1] & OCEAN) ? c->labels[at - 1] : y && !(c->wet[at - w] & OCEAN) ? c->labels[at - w] : 0;
        const uint16_t r = x + 1 < c->w && !(c->wet[at + 1] & (BORDER | OCEAN)) ? c->labels[at + 1] : y + 1 < c->h && !(c->wet[at + w] & (BORDER | OCEAN)) ? c->labels[at + w] : 0;
        if (l || r) c->labels[at] = l ? l : r;
    }
}

void cg_sort_land(cg_chart *c, const cg_atlas *a, const cg_scene *s, int32_t parent) {
    c->sorted = false;
    if (!s->streets->around || !s->streets->number || !make_wide(c, a, s, parent)) return;
    const cg_chart *w = c->wide;
    pieces *wide = c->wide_pieces;
    /* From pixels to those of the wide picture */
    const cg_point zero = cg_chart_screen(w, cg_chart_geo(c, (cg_point){.5f, .5f})), end = cg_chart_screen(w, cg_chart_geo(c, (cg_point){(float)c->w + .5f, (float)c->h + .5f}));
    const float across = (end.x - zero.x) / (float)c->w, down = (end.y - zero.y) / (float)c->h, more = .1f * w->scale;
    bool any = false;
    const int32_t right = least_int(w->w, (int32_t)most(0, end.x + more)), bottom = least_int(w->h, (int32_t)most(0, end.y + more));
    for (int32_t y = most_int(0, (int32_t)(zero.y - more)); y < bottom && !any; ++y)
        for (int32_t x = most_int(0, (int32_t)(zero.x - more)); x < right && !any; ++x) any = w->wet[(size_t)y * (size_t)w->w + (size_t)x] & BORDER;
    if (!any) return;                                                 /* most views */

    mark_limits(c, s->streets);
    pieces *p = cut(c, false);
    if (!p) return;
    int32_t *homes = malloc(((size_t)p->count + 1) * 2 * sizeof *homes);           /* for each piece, that of the wide picture, and how sure that is */
    if (!homes) { drop(p); return; }
    for (int32_t i = 0; i < p->count; ++i) { homes[2 * i] = -1; homes[2 * i + 1] = 0; }
    for (int32_t y = 0; y < c->h; ++y) {
        const int32_t wy = (int32_t)floorf(zero.y + (float)y * down);
        for (int32_t i = p->starts[y]; i < p->starts[y + 1]; ++i) {
            const int32_t piece = top_of(p, i);
            for (int32_t x = p->runs[i].left + least_int(8, p->runs[i].right - p->runs[i].left) / 2; x < p->runs[i].right; x += 8) {
                const int32_t home = piece_at(wide, w, (int32_t)floorf(zero.x + (float)x * across), wy);
                if (home >= 0) add_share(p, piece, home, 1, false);
            }
        }
    }
    for (size_t i = 0; p->shares && i <= p->mask; ++i) {
        const share *q = &p->shares[i];
        if (q->count > homes[2 * q->piece + 1]) { homes[2 * q->piece] = q->what; homes[2 * q->piece + 1] = q->count; }
    }
    /* Such leftovers belong to the line. */
    int32_t *sizes = calloc((size_t)p->count + 1, sizeof *sizes);     /* negative once beside a border */
    for (int32_t pass = 0; sizes && pass < 2; ++pass) for (int32_t y = 0; y < c->h; ++y) {
        uint8_t *wet = c->wet + (size_t)y * (size_t)c->w;
        for (int32_t i = p->starts[y]; i < p->starts[y + 1]; ++i) {
            const int32_t piece = top_of(p, i), home = homes[2 * piece], left = p->runs[i].left, stop = p->runs[i].right;
            if (home >= 0 && wide->allowed[home]) continue;
            if (pass) {
                if (sizes[piece] < 0 && sizes[piece] >= -64) for (int32_t x = left; x < stop; ++x) wet[x] |= BORDER;
                continue;
            }
            const bool beside = sizes[piece] < 0 || (left && wet[left - 1] & BORDER) || (stop < c->w && wet[stop] & BORDER);
            const int32_t size = abs(sizes[piece]) + stop - left;
            sizes[piece] = beside ? -size : size;
        }
    }
    free(sizes);
    finder f = {0};
    bool started = false;
    for (int32_t y = 0; y < c->h; ++y) {
        uint16_t *labels = c->labels + (size_t)y * (size_t)c->w;
        uint8_t *wet = c->wet + (size_t)y * (size_t)c->w;
        const int32_t wy = (int32_t)floorf(zero.y + (float)y * down);
        for (int32_t i = p->starts[y]; i < p->starts[y + 1]; ++i) {
            const int32_t home = homes[2 * top_of(p, i)];
            if (home < 0 || !wide->allowed[home]) continue;
            const permit may = {wide, home};
            const uint16_t only = wide->allowed[home] == 1 ? (uint16_t)wide->owners[home] : 0;
            uint16_t fine = 0, found = 0;                             /* fine: the last label that may stay */
            int32_t block = -1;
            for (int32_t x = p->runs[i].left; x < p->runs[i].right; ++x) {
                /* Land without a label may also be sea that the tiles do not have. */
                if (!labels[x] && !(wet[x] & SPARE) && (wet[x] & WATER || !(wet[x] & SEA || wide_sea(w, (int32_t)floorf(zero.x + (float)x * across), wy)))) continue;
                if (only) { labels[x] = only; continue; }
                const bool spare = !labels[x] && wet[x] & SPARE;      /* on this side of the border, too */
                if ((!labels[x] && !spare) || (labels[x] && labels[x] == fine)) continue;
                if (labels[x] && is_allowed((void *)&may, labels[x])) { fine = labels[x]; continue; }
                if (!started) f = cg_find_start(c, a, s->layer, parent);
                started = true;
                if (block != x / 4) {
                    block = x / 4;
                    found = f.failed ? 0 : cg_find_allowed(&f, cg_chart_geo(c, (cg_point){(float)x + .5f, (float)y + .5f}), is_allowed, (void *)&may);
                }
                if (!found && spare) continue;
                labels[x] = found ? found : (uint16_t)wide->owners[home];
                wet[x] |= FOUND;
            }
        }
    }
    cg_find_end(&f);
    free(homes);
    drop(p);
    label_limits(c);
    c->sorted = true;
}
