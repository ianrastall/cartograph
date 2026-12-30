#include "atlas_internal.h"
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Reading: every failure goes to one place ---- */

typedef struct loader {
    cg_atlas *a;
    const char *file;
    unsigned char *data;                             /* of the file being read */
    const unsigned char *p, *end;
    void *scratch[4];                                /* freed whatever happens */
    char *message;
    size_t message_size;
    cg_status status;
    jmp_buf out;
} loader;

static _Noreturn void fail(loader *l, cg_status status, const char *what) {
    l->status = status;
    if (l->message && l->message_size) snprintf(l->message, l->message_size, "%s: %s", l->file, what);
    longjmp(l->out, 1);
}

static void *keep(loader *l, size_t count, size_t each) {
    if (each && count > SIZE_MAX / 4 / each) fail(l, CG_ERR_MEMORY, "too large");
    size_t n = (count * each + 15) & ~(size_t)15;
    const size_t head = (sizeof(cg_block) + 15) & ~(size_t)15;
    cg_block *b = l->a->memory;
    if (!b || b->size - b->used < n) {
        const size_t size = n > 1u << 20 ? n : 1u << 20;
        b = malloc(head + size);
        if (!b) fail(l, CG_ERR_MEMORY, "not enough memory");
        b->next = l->a->memory;
        b->used = 0;
        b->size = size;
        l->a->memory = b;
    }
    void *p = (char *)b + head + b->used;
    b->used += n;
    return p;
}

static void *scratch(loader *l, int slot, size_t count, size_t each) {
    void *p = realloc(l->scratch[slot], count * each + 1);
    if (!p) fail(l, CG_ERR_MEMORY, "not enough memory");
    return l->scratch[slot] = p;
}

static const char *keep_text(loader *l, const char *s, size_t n) {
    char *t = keep(l, n + 1, 1);
    memcpy(t, s, n);
    t[n] = 0;
    return t;
}
static const char *keep_fold(loader *l, const char *s) {
    char *t = keep(l, cg_fold(s, NULL, 0) + 1, 1);
    cg_fold(s, t, cg_fold(s, NULL, 0) + 1);
    return t;
}

static void open_file(loader *l, const char *folder, const char *name) {
    size_t n = 0;
    free(l->data);
    l->file = name;
    l->data = cg_read_file(folder, name, &n);
    if (!l->data) fail(l, CG_ERR_IO, "cannot be read");
    l->p = l->data;
    l->end = l->data + n;
}

static const unsigned char *take(loader *l, size_t n) {
    if ((size_t)(l->end - l->p) < n) fail(l, CG_ERR_FORMAT, "ends too early");
    const unsigned char *p = l->p;
    l->p += n;
    return p;
}
static int32_t read_int(loader *l) { int32_t v; memcpy(&v, take(l, 4), 4); return v; }
/* A number of things that take at least `each` bytes, so that a wrong one cannot ask for much memory */
static int32_t read_count(loader *l, size_t each) {
    const int32_t n = read_int(l);
    if (n < 0 || (size_t)n > (size_t)(l->end - l->p) / each) fail(l, CG_ERR_FORMAT, "has an invalid length");
    return n;
}
static const char *read_text(loader *l) {
    const int32_t n = read_count(l, 1);
    const char *s = (const char *)take(l, (size_t)n);
    if (memchr(s, 0, (size_t)n)) fail(l, CG_ERR_FORMAT, "has invalid text");
    return keep_text(l, s, (size_t)n);
}
static void check_points(loader *l, const cg_point *p, int32_t n) {
    for (int32_t i = 0; i < n; ++i) {
        if (!(fabsf(p[i].x) < 1e6f && fabsf(p[i].y) < 1e6f)) fail(l, CG_ERR_FORMAT, "has an invalid position");
    }
}

static cg_path make_path(const cg_point *points, int32_t count) {
    cg_path p = {points, count, 999, 999, -999, -999};
    for (int32_t i = 0; i < count; ++i) {
        const cg_point q = points[i];
        if (q.x < p.left) p.left = q.x;
        if (q.x > p.right) p.right = q.x;
        if (q.y < p.bottom) p.bottom = q.y;
        if (q.y > p.top) p.top = q.y;
    }
    return p;
}

/* The points of the next line, kept */
static cg_path read_line(loader *l) {
    const int32_t n = read_count(l, sizeof(cg_point));
    if (n == 0) fail(l, CG_ERR_FORMAT, "has an empty line");
    cg_point *p = keep(l, (size_t)n, sizeof *p);
    memcpy(p, take(l, (size_t)n * sizeof *p), (size_t)n * sizeof *p);
    check_points(l, p, n);
    return make_path(p, n);
}

static bool inside_path(const cg_path *r, cg_point q) {
    if (q.x < r->left || q.x > r->right || q.y < r->bottom || q.y > r->top) return false;
    bool yes = false;
    cg_point prev = r->points[r->count - 1];
    for (int32_t i = 0; i < r->count; ++i) {
        const cg_point p = r->points[i];
        if ((p.y > q.y) != (prev.y > q.y) && q.x < (prev.x - p.x) * (q.y - p.y) / (prev.y - p.y) + p.x) yes = !yes;
        prev = p;
    }
    return yes;
}

/* ---- atlas.bin ---- */

typedef struct arc { size_t offset; int32_t count, owner; } arc;
typedef struct pair { int32_t a, b; } pair;

static int by_pair(const void *x, const void *y) {
    const pair *p = x, *q = y;
    return p->a != q->a ? (p->a > q->a) - (p->a < q->a) : (p->b > q->b) - (p->b < q->b);
}

static void read_place(loader *l, cg_place *f, int32_t self, const arc *arcs_in, int32_t arc_count,
                       pair **pairs, size_t *pair_count, size_t *pair_room) {
    arc *arcs = (arc *)arcs_in;
    f->name = read_text(l);
    f->continent = read_text(l);
    f->country = read_text(l);
    f->capital = read_text(l);
    char *to = (char *)f->capital;                   /* pairs of spaces become one */
    for (const char *from = to; ; ++from) {
        if (from[0] == ' ' && from[1] == ' ') ++from;
        if ((*to++ = *from) == 0) break;
    }
    f->flag = read_text(l);
    f->summary = read_text(l);
    f->details = read_text(l);
    take(l, 1);
    f->eligible = *take(l, 1) != 0;
    memcpy(&f->pin, take(l, sizeof f->pin), sizeof f->pin);
    if (isnan(f->pin.x) || isnan(f->pin.y)) fail(l, CG_ERR_FORMAT, "has an invalid position");
    f->pinned = fabsf(f->pin.y) <= 90;

    /* First how much there is, then the rings themselves */
    const unsigned char *start = l->p;
    size_t rings = 0, points = 0;
    for (int32_t n = read_count(l, 4); n > 0; --n) {
        for (int32_t k = read_count(l, 4); k > 0; --k, ++rings) {
            for (int32_t m = read_count(l, 4); m > 0; --m) {
                int32_t i = read_int(l);
                if (i < 0) i = ~i;
                if (i >= arc_count) fail(l, CG_ERR_FORMAT, "refers to a border that is not there");
                points += (size_t)arcs[i].count;
            }
        }
    }
    if (rings > INT32_MAX || points > 100000000) fail(l, CG_ERR_FORMAT, "is too detailed");
    l->p = start;
    cg_path *ring = keep(l, rings, sizeof *ring);
    cg_point *at = keep(l, points, sizeof *at);
    f->rings = ring;
    f->focus = -1;
    double best = -1;
    for (int32_t n = read_int(l); n > 0; --n) {
        bool outer = true;
        for (int32_t k = read_int(l); k > 0; --k, ++ring) {
            cg_point *first = at;
            for (int32_t m = read_int(l); m > 0; --m) {
                const int32_t i = read_int(l), key = i < 0 ? ~i : i;
                arc *b = &arcs[key];
                if (b->owner >= 0 && b->owner != self) {
                    if (*pair_count + 2 > *pair_room) {
                        *pair_room = *pair_room * 2 + 1024;
                        *pairs = scratch(l, 1, *pair_room, sizeof **pairs);
                    }
                    (*pairs)[(*pair_count)++] = (pair){self, b->owner};
                    (*pairs)[(*pair_count)++] = (pair){b->owner, self};
                } else {
                    b->owner = self;
                }
                const unsigned char *src = l->data + b->offset;
                for (int32_t j = at == first ? 0 : 1; j < b->count; ++j) {
                    memcpy(at++, src + (size_t)(i < 0 ? b->count - 1 - j : j) * sizeof *at, sizeof *at);
                }
            }
            if (at == first) fail(l, CG_ERR_FORMAT, "has an empty outline");
            check_points(l, first, (int32_t)(at - first));
            *ring = make_path(first, (int32_t)(at - first));
            if (outer) {
                double score = (ring->right - ring->left) * (ring->top - ring->bottom);
                if (f->pinned && inside_path(ring, f->pin)) score += 100000;
                if (score > best) { f->focus = (int32_t)(ring - f->rings); best = score; }
            }
            outer = false;
        }
    }
    f->ring_count = (int32_t)rings;
    if (f->focus < 0) fail(l, CG_ERR_FORMAT, "has a place without an outline");
}

static void read_places(loader *l) {
    cg_atlas *a = l->a;
    if (memcmp(take(l, 4), "GCA1", 4) != 0) fail(l, CG_ERR_FORMAT, "is not a Geography Challenge atlas");
    const int32_t layers = read_count(l, 13);
    if (layers == 0) fail(l, CG_ERR_FORMAT, "is empty");
    a->layers = keep(l, (size_t)layers, sizeof *a->layers);
    pair *pairs = NULL;
    size_t pair_count = 0, pair_room = 0;
    cg_place *places = NULL;                         /* moved into place at the end */
    for (int32_t i = 0; i < layers; ++i) {
        read_text(l);                                /* the layer's id */
        const bool regional = *take(l, 1) != 0;
        if (regional != (i > 0)) fail(l, CG_ERR_FORMAT, "does not start with the world");
        const int32_t arc_count = read_count(l, 4);
        arc *arcs = scratch(l, 0, (size_t)arc_count, sizeof *arcs);
        for (int32_t k = 0; k < arc_count; ++k) {
            const int32_t n = read_count(l, sizeof(cg_point));
            arcs[k] = (arc){(size_t)(l->p - l->data), n, -1};
            take(l, (size_t)n * sizeof(cg_point));
        }
        const int32_t n = read_count(l, 46);
        if (n == 0) fail(l, CG_ERR_FORMAT, "has an empty layer");
        if (a->place_count + n > a->place_room) {
            a->place_room = a->place_count + n + 4096;
            places = scratch(l, 2, (size_t)a->place_room, sizeof *places);
        }
        for (int32_t k = 0; k < n; ++k) {
            cg_place *f = &places[a->place_count + k];
            memset(f, 0, sizeof *f);
            f->layer = i;
            read_place(l, f, a->place_count + k, arcs, arc_count, &pairs, &pair_count, &pair_room);
        }
        a->layers[i] = (cg_layer){regional ? places[a->place_count].country : "", a->place_count, n};
        a->place_count += n;
        a->layer_count = i + 1;
    }
    a->places = keep(l, (size_t)a->place_count, sizeof *places);
    memcpy(a->places, places, (size_t)a->place_count * sizeof *places);

    if (pair_count) qsort(pairs, pair_count, sizeof *pairs, by_pair);
    int32_t *near = keep(l, pair_count, sizeof *near), used = 0;
    for (size_t i = 0; i < pair_count; ++i) {
        if (i > 0 && by_pair(&pairs[i - 1], &pairs[i]) == 0) continue;
        cg_place *f = &a->places[pairs[i].a];
        if (f->neighbour_count++ == 0) f->neighbours = near + used;
        near[used++] = pairs[i].b;
    }
    a->place_folds = keep(l, (size_t)a->place_count * 2, sizeof *a->place_folds);
    for (int32_t i = 0; i < a->place_count; ++i) {
        a->place_folds[2 * i] = keep_fold(l, a->places[i].name);
        a->place_folds[2 * i + 1] = keep_fold(l, a->places[i].capital);
    }
}

/* ---- physical.bin ---- */

static void read_physical(loader *l) {
    cg_atlas *a = l->a;
    /* First come 5,000 towns, which are not used. */
    for (int32_t n = read_count(l, 16); n > 0; --n) { take(l, 12); take(l, (size_t)read_count(l, 1)); }
    for (int k = 0; k < 2; ++k) {
        const int32_t n = read_count(l, 4);
        cg_path *p = keep(l, (size_t)n, sizeof *p);
        for (int32_t i = 0; i < n; ++i) p[i] = read_line(l);
        if (k == 0) { a->rivers = p; a->river_count = n; }
        else { a->lakes = p; a->lake_count = n; }
    }
}

/* ---- cities.tsv: country, city, longitude, latitude, 1 for a capital, region, time zone ---- */

static void read_cities(loader *l) {
    cg_atlas *a = l->a;
    const int32_t countries = a->layers[0].count;
    int32_t lines = 1;
    for (const unsigned char *p = l->p; p < l->end; ++p) lines += *p == '\n';
    a->cities = keep(l, (size_t)lines, sizeof *a->cities);
    a->folds = keep(l, (size_t)lines, sizeof *a->folds);
    a->first_cities = keep(l, (size_t)countries + 1, sizeof *a->first_cities);
    memset(a->first_cities, 0, ((size_t)countries + 1) * sizeof *a->first_cities);
    int32_t n = 0, home = 0;
    for (const char *s = (const char *)l->p, *end = (const char *)l->end; s < end;) {
        const char *stop = memchr(s, '\n', (size_t)(end - s));
        const char *next = stop ? stop + 1 : end;
        if (!stop) stop = end;
        if (stop > s && stop[-1] == '\r') --stop;
        const char *f[7];
        int fields = 0;
        for (const char *p = s; fields < 7;) {
            const char *tab = memchr(p, '\t', (size_t)(stop - p));
            f[fields++] = keep_text(l, p, (size_t)((tab ? tab : stop) - p));
            if (!tab) break;
            p = tab + 1;
        }
        s = next;
        if (fields < 7) fail(l, CG_ERR_FORMAT, "has an incomplete line");
        /* The countries come in the order of the atlas. */
        while (home < countries && strcmp(a->places[home].name, f[0]) != 0) a->first_cities[++home] = n;
        if (home == countries) fail(l, CG_ERR_FORMAT, "has a country that is unknown or in the wrong place");
        const cg_point at = {strtof(f[2], NULL), strtof(f[3], NULL)};
        if (!(at.x >= -180 && at.x <= 180 && at.y >= -90 && at.y <= 90)) fail(l, CG_ERR_FORMAT, "has an invalid position");
        a->cities[n] = (cg_city){.name = f[1], .region = f[5], .zone = f[6], .at = at, .home = home, .capital = f[4][0] == '1'};
        a->folds[n] = (city_folds){keep_fold(l, f[1]), keep_fold(l, f[5]), keep_fold(l, f[0])};
        if (!a->folds[n].name[0]) fail(l, CG_ERR_FORMAT, "has a city without a name");
        ++n;
    }
    while (home < countries) a->first_cities[++home] = n;
    a->city_count = n;
}

/* ---- The whole ---- */

cg_status cg_atlas_open(const char *folder, cg_atlas **atlas, char *message, size_t message_size) {
    if (message && message_size) message[0] = 0;
    if (!folder || !atlas) return CG_ERR_ARGUMENT;
    *atlas = NULL;
    loader *l = calloc(1, sizeof *l);
    cg_atlas *a = calloc(1, sizeof *a);
    if (!l || !a) { free(l); free(a); return CG_ERR_MEMORY; }
    l->a = a;
    l->message = message;
    l->message_size = message_size;
    if (setjmp(l->out) == 0) {
        open_file(l, folder, "atlas.bin");
        read_places(l);
        open_file(l, folder, "physical.bin");
        read_physical(l);
        open_file(l, folder, "cities.tsv");
        read_cities(l);
    }
    const cg_status status = l->status;
    for (size_t i = 0; i < sizeof l->scratch / sizeof *l->scratch; ++i) free(l->scratch[i]);
    free(l->data);
    free(l);
    if (status == CG_OK) *atlas = a;
    else cg_atlas_close(a);
    return status;
}

void cg_atlas_close(cg_atlas *a) {
    if (!a) return;
    for (cg_block *b = a->memory, *next; b; b = next) { next = b->next; free(b); }
    free(a);
}

#ifndef CG_VERSION
#define CG_VERSION "0.0.0"
#endif
const char *cg_version(void) { return CG_VERSION; }

int32_t cg_layer_count(const cg_atlas *a) { return a->layer_count; }
const cg_layer *cg_layer_at(const cg_atlas *a, int32_t i) { return i >= 0 && i < a->layer_count ? &a->layers[i] : NULL; }
int32_t cg_layer_of(const cg_atlas *a, const char *country) {
    for (int32_t i = 1; i < a->layer_count; ++i) if (strcmp(a->layers[i].country, country) == 0) return i;
    return -1;
}
int32_t cg_place_count(const cg_atlas *a) { return a->place_count; }
const cg_place *cg_place_at(const cg_atlas *a, int32_t i) { return i >= 0 && i < a->place_count ? &a->places[i] : NULL; }
int32_t cg_city_count(const cg_atlas *a) { return a->city_count; }
const cg_city *cg_city_at(const cg_atlas *a, int32_t i) { return i >= 0 && i < a->city_count ? &a->cities[i] : NULL; }
int32_t cg_cities_of(const cg_atlas *a, int32_t country, int32_t *count) {
    const bool known = country >= 0 && country < a->layers[0].count;
    *count = known ? a->first_cities[country + 1] - a->first_cities[country] : 0;
    return known ? a->first_cities[country] : 0;
}
int32_t cg_river_count(const cg_atlas *a) { return a->river_count; }
const cg_path *cg_river_at(const cg_atlas *a, int32_t i) { return i >= 0 && i < a->river_count ? &a->rivers[i] : NULL; }
int32_t cg_lake_count(const cg_atlas *a) { return a->lake_count; }
const cg_path *cg_lake_at(const cg_atlas *a, int32_t i) { return i >= 0 && i < a->lake_count ? &a->lakes[i] : NULL; }

int32_t cg_pick(const cg_atlas *a, int32_t layer, cg_point at) {
    const cg_layer *in = cg_layer_at(a, layer);
    if (!in) return -1;
    for (int32_t i = in->first; i < in->first + in->count; ++i) {
        const cg_place *f = &a->places[i];
        bool yes = false;
        for (int32_t k = 0; k < f->ring_count; ++k) if (inside_path(&f->rings[k], at)) yes = !yes;
        if (yes) return i;
    }
    return -1;
}
