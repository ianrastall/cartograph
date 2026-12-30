/* The regions that Offline Maps has installed: <folder>/<region>/active.json names the version in use,
   and versions/<version>/package.mbtiles holds its tiles. */
#include "atlas_internal.h"
#include "streets_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <intrin.h>

enum { TILES = 256, NAME = 64, POINTS = 12000000 };       /* points: what the cache may hold, 96 MB */

typedef struct region { char id[NAME]; float west, south, east, north; } region;
typedef struct slot { bool used, light; char version[NAME]; int32_t region, zoom, x, y; uint64_t turn; cg_tile *tile; } slot;   /* tile NULL: there is none */

struct cg_maps {
    char *folder;
    region *regions;
    int32_t region_count;
    uint64_t turn;
    size_t points;
    slot slots[TILES];
};

/* Letters, digits, dot, dash and underscore, but not "..": nothing that leads to another folder */
static bool plain(const char *s, size_t n) {
    if (n < 1 || n >= NAME) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || (c == '.' && i && s[i - 1] != '.'))) return false;
    }
    return true;
}

cg_status cg_maps_open(const char *atlas, const char *folder, cg_maps **maps) {
    if (!maps) return CG_ERR_ARGUMENT;
    *maps = NULL;
    if (!atlas || !folder || !*folder) return CG_ERR_ARGUMENT;
    size_t size = 0;
    char *text = (char *)cg_read_file(atlas, "regions.tsv", &size);
    if (!text) return CG_ERR_IO;
    int32_t lines = 1;
    for (size_t i = 0; i < size; ++i) lines += text[i] == '\n';
    cg_maps *m = calloc(1, sizeof *m);
    if (m) {
        m->folder = malloc(strlen(folder) + 1);
        m->regions = calloc((size_t)lines, sizeof *m->regions);
    }
    if (!m || !m->folder || !m->regions) { free(text); cg_maps_close(m); return CG_ERR_MEMORY; }
    strcpy(m->folder, folder);
    for (char *p = text; p; ) {
        char *next = strchr(p, '\n');
        if (next) *next++ = 0;
        region *r = &m->regions[m->region_count];
        const size_t n = strcspn(p, "\t");
        if (plain(p, n) && sscanf(p + n, "%f%f%f%f", &r->west, &r->south, &r->east, &r->north) == 4) {
            memcpy(r->id, p, n);
            r->id[n] = 0;
            ++m->region_count;
        }
        p = next;
    }
    free(text);
    *maps = m;
    return CG_OK;
}
void cg_maps_close(cg_maps *m) {
    if (!m) return;
    for (int32_t i = 0; i < TILES; ++i) cg_tile_drop(m->slots[i].tile);
    free(m->folder);
    free(m->regions);
    free(m);
}

/* The version in use, from {"schema":1,"version":"..."} */
static bool version_of(const cg_maps *m, const region *r, char *out) {
    const size_t n = strlen(m->folder) + NAME + 2;
    char *folder = malloc(n);
    if (!folder) return false;
    snprintf(folder, n, "%s/%s", m->folder, r->id);
    size_t size = 0;
    char *text = (char *)cg_read_file(folder, "active.json", &size);
    free(folder);
    if (!text) return false;
    bool ok = false;
    char *p = strstr(text, "\"version\"");
    if (p) {
        p += 9;
        p += strspn(p, " \t\r\n");
        if (*p == ':') {
            ++p;
            p += strspn(p, " \t\r\n");
            if (*p == '"') {
                const size_t length = strcspn(++p, "\"");
                if (p[length] == '"' && plain(p, length)) {
                    memcpy(out, p, length);
                    out[length] = 0;
                    ok = true;
                }
            }
        }
    }
    free(text);
    return ok;
}

static slot *find(cg_maps *m, int32_t region_index, const char *version, int32_t zoom, int32_t x, int32_t y, bool light) {
    for (int32_t i = 0; i < TILES; ++i) {
        slot *s = &m->slots[i];
        if (s->used && s->x == x && s->y == y && s->zoom == zoom && s->region == region_index && (light || !s->light) && strcmp(s->version, version) == 0) return s;
    }
    return NULL;
}
static slot *oldest(cg_maps *m) {
    slot *s = m->slots;
    for (int32_t i = 1; i < TILES && s->used; ++i) if (!m->slots[i].used || m->slots[i].turn < s->turn) s = &m->slots[i];
    return s;
}

static void clear(cg_maps *m, slot *s) {
    if (s->tile) m->points -= s->tile->point_count;
    cg_tile_drop(s->tile);
    *s = (slot){0};
}

static double row_of(double lat) {
    lat = fmax(-85.05, fmin(85.05, lat));
    return (1 - log(tan(3.14159265358979323846 / 4 + lat * 3.14159265358979323846 / 360)) / 3.14159265358979323846) / 2;
}
static int32_t square(double at, int32_t across) {
    const double v = floor(at * across);
    return v < 0 ? 0 : v > across - 1 ? across - 1 : (int32_t)v;
}

void cg_streets_close(cg_streets *s) {
    if (!s) return;
    for (int32_t i = 0; i < s->tile_count; ++i) { cg_tile_drop(s->parts[i].tile); free(s->parts[i].twins); }
    free(s->parts);
    cg_streets_close(s->around);
    free(s);
}
int32_t cg_streets_count(const cg_streets *s) { return s ? s->count : 0; }
int32_t cg_streets_parts(const cg_streets *s) { return s ? s->tile_count : 0; }
const cg_street *cg_streets_part(const cg_streets *s, int32_t part, int32_t *count) {
    if (!s || part < 0 || part >= s->tile_count) { *count = 0; return NULL; }
    *count = s->parts[part].tile->count;
    return s->parts[part].tile->streets;
}

typedef struct window { int32_t zoom, left, right, top, bottom; bool light; } window;

/* What one region has there. A tile that cannot be read is left out. */
static cg_status read_region(cg_maps *m, int32_t index, window w, cg_streets *out, bool (*stop)(void *), void *with) {
    char version[NAME];
    if (!version_of(m, &m->regions[index], version)) return CG_OK;
    cg_package *package = NULL;
    cg_status result = CG_OK;
    for (int32_t x = w.left; x <= w.right; ++x) for (int32_t y = w.top; y <= w.bottom; ++y) {
        if (stop && stop(with)) { cg_package_close(package); return CG_STOPPED; }
        slot *s = find(m, index, version, w.zoom, x, y, w.light);
        if (!s) {
            if (!package) {
                const size_t n = strlen(m->folder) + 2 * NAME + 40;
                char *file = malloc(n);
                if (!file) return CG_ERR_MEMORY;
                snprintf(file, n, "%s/%s/versions/%s/package.mbtiles", m->folder, m->regions[index].id, version);
                package = cg_package_open(file);
                free(file);
                if (!package) return CG_ERR_IO;
            }
            const unsigned char *data;
            size_t size;
            cg_tile *tile = NULL;
            cg_status got = cg_package_tile(package, w.zoom, x, y, &data, &size);
            if (got == CG_OK && size) got = cg_tile_read(data, size, x, y, 1 << w.zoom, w.light, &tile);
            if (got != CG_OK) result = got;
            if (got == CG_ERR_MEMORY || got == CG_ERR_IO) continue;          /* may work next time */
            s = oldest(m);
            clear(m, s);
            *s = (slot){.used = true, .light = w.light, .region = index, .zoom = w.zoom, .x = x, .y = y, .tile = tile};
            strcpy(s->version, version);
            if (tile) m->points += tile->point_count;
            s->turn = ++m->turn;
            while (m->points > POINTS) {
                slot *old = NULL;
                for (int32_t i = 0; i < TILES; ++i) if (m->slots[i].tile && &m->slots[i] != s && (!old || m->slots[i].turn < old->turn)) old = &m->slots[i];
                if (!old) break;
                clear(m, old);
            }
        }
        s->turn = ++m->turn;
        if (!s->tile) continue;
        cg_part *parts = realloc(out->parts, (size_t)(out->tile_count + 1) * sizeof *parts);
        if (!parts) { result = CG_ERR_MEMORY; continue; }
        out->parts = parts;
        cg_tile_keep(s->tile);
        parts[out->tile_count++] = (cg_part){.tile = s->tile};
        out->count += s->tile->count;
    }
    cg_package_close(package);
    return result;
}

/* ---- Lines and shapes that two regions share ---- */

static uint64_t line_hash(const cg_path *p, int32_t kind) {
    uint64_t h = 0x9e3779b97f4a7c15u ^ (uint64_t)p->count << 8 ^ (uint64_t)kind;
    for (int32_t i = 0; i < p->count; ++i) {
        uint64_t v;
        memcpy(&v, &p->points[i], 8);
        h = (h ^ v) * 0xff51afd7ed558ccdu;
        h ^= h >> 32;
    }
    return h | 1;                                                 /* 0 is an empty place in the table */
}
typedef struct table { uint64_t *at; size_t mask; } table;
/* True if it was there already */
static bool put(table *t, uint64_t h) {
    size_t i = (size_t)(h >> 16) & t->mask;
    for (; t->at[i]; i = (i + 1) & t->mask) if (t->at[i] == h) return true;
    t->at[i] = h;
    return false;
}
/* Goes through the lines of a tile: into the table, or into `twins` if they are there. */
static void compare(table *t, const cg_tile *tile, uint8_t *twins) {
    for (int32_t i = 0; i < tile->count; ++i) {
        const cg_street *q = &tile->streets[i];
        if (!q->name && put(t, line_hash(&q->line, q->rank)) && twins) twins[i] = 1;
    }
    for (int32_t i = 0; i < tile->shape_count; ++i) {
        const cg_shape *q = &tile->shapes[i];
        if (put(t, line_hash(&q->line, 8 + q->kind)) && twins) twins[tile->count + i] = 1;
    }
}
/* Without memory for this, they are just drawn twice. */
static void find_twins(cg_streets *s) {
    for (int32_t k = 0; k < s->tile_count; ++k) {
        cg_part *part = &s->parts[k];
        size_t lines = 0;
        for (int32_t pass = 0; pass < 2; ++pass) {
            table t = {0};
            if (pass) {
                size_t room = 1024;
                while (room < lines * 2) room *= 2;
                t = (table){calloc(room, sizeof *t.at), room - 1};
                part->twins = calloc((size_t)(part->tile->count + part->tile->shape_count) + 1, 1);
                if (!t.at || !part->twins) { free(t.at); free(part->twins); part->twins = NULL; break; }
            }
            for (int32_t j = 0; j < k; ++j) {
                const cg_tile *other = s->parts[j].tile;
                if (other->column != part->tile->column || other->row != part->tile->row) continue;
                part->again = true;
                if (pass) compare(&t, other, NULL);
                lines += (size_t)(other->count + other->shape_count);
            }
            if (!pass && !part->again) break;
            lines += (size_t)(part->tile->count + part->tile->shape_count);
            if (pass) compare(&t, part->tile, part->twins);
            free(t.at);
        }
    }
}

/* A view three squares wide, and no higher than six */
static cg_status read_view(cg_maps *m, cg_point nw, cg_point se, bool light, bool (*stop)(void *), void *with, cg_streets **streets) {
    cg_streets *out = calloc(1, sizeof *out);
    if (!out) return CG_ERR_MEMORY;
    static volatile long long last;
    out->number = _InterlockedIncrement64(&last);
    cg_status result = CG_OK;
    int32_t zoom = (int32_t)nearbyint(log(360 * 3 / fmax(.001, se.x - nw.x)) / log(2));
    zoom = zoom < 6 ? 6 : zoom > 14 ? 14 : zoom;
    while (zoom > 6 && (row_of(se.y) - row_of(nw.y)) * (1 << zoom) > 6) --zoom;
    const int32_t across = 1 << zoom;
    for (int32_t i = 0; i < m->region_count && !(nw.y < -85.05 || se.y > 85.05); ++i) {
        const region *r = &m->regions[i];
        if (r->west > se.x || r->east < nw.x || r->north < se.y || r->south > nw.y) continue;
        const window w = {zoom, square(((double)fmaxf(r->west, nw.x) + 180) / 360, across), square(((double)fminf(r->east, se.x) + 180) / 360, across),
            square(row_of(fminf(r->north, nw.y)), across), square(row_of(fmaxf(r->south, se.y)), across), light};
        const cg_status got = read_region(m, i, w, out, stop, with);
        if (got == CG_STOPPED) { cg_streets_close(out); return got; }
        if (got != CG_OK) result = got;
    }
    find_twins(out);
    *streets = out;
    return result;
}

cg_status cg_maps_streets(cg_maps *m, cg_point nw, cg_point se, bool (*stop)(void *), void *with, cg_streets **streets) {
    if (!streets) return CG_ERR_ARGUMENT;
    *streets = NULL;
    if (!m || !(nw.x < se.x && nw.y > se.y)) return CG_ERR_ARGUMENT;
    const cg_status result = read_view(m, nw, se, false, stop, with, streets);
    if (*streets) {
        (*streets)->north_west = nw;
        (*streets)->south_east = se;
    }
    return result;
}

cg_status cg_maps_borders(cg_maps *m, const cg_streets *s, bool (*stop)(void *), void *with, cg_streets **streets) {
    if (!streets) return CG_ERR_ARGUMENT;
    *streets = NULL;
    if (!m || !s) return CG_ERR_ARGUMENT;
    /* The outlines of the atlas are some kilometers wrong at most. */
    const cg_point nw = s->north_west, se = s->south_east;
    const float more = fmaxf(.25f, (se.x - nw.x) / 4);
    cg_streets *around = NULL, *out = NULL;
    const cg_point from = {nw.x - more, fminf(nw.y + more, 90)}, to = {se.x + more, fmaxf(se.y - more, -90)};
    const cg_status result = read_view(m, from, to, true, stop, with, &around);
    if (!around) return result;
    around->north_west = from;
    around->south_east = to;
    out = calloc(1, sizeof *out);
    cg_part *parts = calloc((size_t)s->tile_count + 1, sizeof *parts);
    if (!out || !parts) { free(out); free(parts); cg_streets_close(around); return CG_ERR_MEMORY; }
    *out = *s;
    out->number = around->number;
    out->around = around;
    out->parts = parts;
    for (int32_t i = 0; i < s->tile_count; ++i) {
        const cg_part *p = &s->parts[i];
        cg_tile_keep(p->tile);
        parts[i] = (cg_part){.tile = p->tile, .again = p->again};
        const size_t n = (size_t)(p->tile->count + p->tile->shape_count);
        if (p->twins && (parts[i].twins = malloc(n + 1)) != NULL) memcpy(parts[i].twins, p->twins, n);
    }
    *streets = out;
    return result;
}
