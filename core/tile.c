/* What a vector tile in the Shortbread schema says of streets ("streets", and "street_labels" for their names)
   of water ("ocean", "water_polygons", "water_lines") and of borders ("boundaries"). */
#include "streets_internal.h"
#include <intrin.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct reader { const uint8_t *p, *end; bool bad; } reader;
typedef struct slice { const uint8_t *p; size_t n; } slice;

static bool more(const reader *r) { return r->p < r->end && !r->bad; }
static uint32_t number(reader *r) {
    uint32_t v = 0;
    for (int32_t shift = 0; shift < 70 && r->p < r->end; shift += 7) {
        const uint8_t c = *r->p++;
        if (shift < 32) v |= (uint32_t)(c & 127) << shift;
        if (c < 128) return v;
    }
    r->bad = true;
    return 0;
}
static uint32_t delta(reader *r) { const uint32_t v = number(r); return v >> 1 ^ (0u - (v & 1)); }
static reader child(reader *r) {
    const uint32_t n = number(r);
    if (r->bad || n > (size_t)(r->end - r->p)) { r->bad = true; return (reader){.p = r->end, .end = r->end}; }
    r->p += n;
    return (reader){.p = r->p - n, .end = r->p};
}
static slice words(reader *r) { const reader c = child(r); return (slice){c.p, (size_t)(c.end - c.p)}; }
static void skip(reader *r, uint32_t tag) {
    const uint32_t kind = tag & 7;
    if (kind == 0) number(r);
    else if (kind == 2) child(r);
    else if (kind == 1 || kind == 5) {
        const ptrdiff_t n = kind == 1 ? 8 : 4;
        if (r->end - r->p < n) r->bad = true; else r->p += n;
    } else r->bad = true;
}
static bool is(slice s, const char *t) { return s.n == strlen(t) && memcmp(s.p, t, s.n) == 0; }

typedef struct value { slice text; int32_t kept; } value;      /* kept: where the copy is, or -1 */
typedef struct unit { int32_t x, y; } unit;                    /* in the tile: 0 to extent, and a little beyond */
typedef struct maker {
    cg_tile *t;
    int32_t column, row, across, extent, margin;
    size_t *shape_starts, shape_room, start_room;
    unit *ring;           size_t ring_count, ring_room;        /* the polygon ring being read */
    size_t *starts;                                            /* of the points of each street */
    size_t street_room, points, point_room, text, text_room;
    int32_t *labels;                                           /* of each street, or -1 */
    value *values;        size_t value_count, value_room;
    float *latitudes;     int32_t latitude_room;
} maker;

/* Room for one more. False without memory. */
static bool grow(void **p, size_t count, size_t *room, size_t each) {
    if (count < *room) return true;
    const size_t n = *room * 2 + 256;
    void *q = realloc(*p, n * each);
    if (!q) return false;
    *p = q;
    *room = n;
    return true;
}

static cg_path measure(const cg_point *points, size_t from, size_t end) {
    cg_path line = {.count = (int32_t)(end - from), .left = 999, .bottom = 999, .right = -999, .top = -999};
    for (size_t i = from; i < end; ++i) {
        const cg_point q = points[i];
        if (q.x < line.left) line.left = q.x;
        if (q.x > line.right) line.right = q.x;
        if (q.y < line.bottom) line.bottom = q.y;
        if (q.y > line.top) line.top = q.y;
    }
    return line;
}
static bool add_shape(maker *m, size_t from, cg_shape_kind kind) {
    cg_tile *t = m->t;
    const size_t n = (size_t)t->shape_count;
    if (!grow((void **)&t->shapes, n, &m->shape_room, sizeof *t->shapes)) return false;
    if (!grow((void **)&m->shape_starts, n, &m->start_room, sizeof *m->shape_starts)) return false;
    t->shapes[n] = (cg_shape){.line = measure(t->points, from, m->points), .kind = kind};
    m->shape_starts[n] = from;
    ++t->shape_count;
    return true;
}

/* One more point, where it is on earth */
static cg_status add_point(maker *m, int32_t x, int32_t y) {
    const float lon = (float)(360 * ((m->column + (double)x / m->extent) / m->across) - 180);
    const bool usual = y >= -m->margin && y < m->extent + m->margin;
    float lat = usual ? m->latitudes[y + m->margin] : NAN;
    if (isnan(lat)) {
        const double v = (m->row + (double)y / m->extent) / m->across;
        lat = (float)(180 / 3.14159265358979323846 * atan(sinh(3.14159265358979323846 * (1 - 2 * v))));
        if (usual) m->latitudes[y + m->margin] = lat;
    }
    if (!(fabsf(lon) <= 181 && fabsf(lat) < 86)) return CG_OK;
    if (m->points >= 8000000) return CG_ERR_FORMAT;
    if (!grow((void **)&m->t->points, m->points, &m->point_room, sizeof *m->t->points)) return CG_ERR_MEMORY;
    m->t->points[m->points++] = (cg_point){lon, lat};
    return CG_OK;
}

static bool add_street(maker *m, size_t from, int32_t rank, int32_t label) {
    if (m->points - from < 2) { m->points = from; return true; }
    cg_tile *t = m->t;
    const size_t n = (size_t)t->count;
    size_t room = m->street_room;
    if (!grow((void **)&t->streets, n, &room, sizeof *t->streets)) return false;
    room = m->street_room;
    if (!grow((void **)&m->starts, n, &room, sizeof *m->starts)) return false;
    if (!grow((void **)&m->labels, n, &m->street_room, sizeof *m->labels)) return false;
    const cg_path line = measure(t->points, from, m->points);
    t->streets[n] = (cg_street){.line = line, .rank = rank};
    m->starts[n] = from;
    m->labels[n] = label;
    ++t->count;
    return true;
}

static int32_t rank_of(slice kind) {
    static const struct { const char *name; int32_t rank; } ranks[] = {{"residential", 3}, {"motorway", 0}, {"trunk", 0}, {"primary", 1}, {"secondary", 1},
        {"tertiary", 2}, {"unclassified", 2}, {"street", 3}, {"living_street", 3}, {"pedestrian", 3}};
    if (kind.n > 5 && memcmp(kind.p + kind.n - 5, "_link", 5) == 0) kind.n -= 5;
    for (size_t i = 0; i < sizeof ranks / sizeof *ranks; ++i) if (is(kind, ranks[i].name)) return ranks[i].rank;
    return -1;
}

static bool blank(slice s) {
    for (size_t i = 0; i < s.n; ++i) if (s.p[i] > ' ') return false;
    return true;
}
/* A copy of the text, one for all streets of that name in the layer */
static int32_t keep_text(maker *m, value *v, size_t n) {
    if (v->kept >= 0) return v->kept;
    if (m->text + n + 1 > m->text_room) {
        const size_t room = m->text_room * 2 + n + 1024;
        char *p = realloc(m->t->text, room);
        if (!p) return -1;
        m->t->text = p;
        m->text_room = room;
    }
    memcpy(m->t->text + m->text, v->text.p, n);
    m->t->text[m->text + n] = 0;
    v->kept = (int32_t)m->text;
    m->text += n + 1;
    return v->kept;
}

/* An edge that is only there because the tile ends */
static bool is_cut(const maker *m, unit a, unit b) {
    const int32_t e = m->extent;
    return (a.x <= 0 && b.x <= 0) || (a.y <= 0 && b.y <= 0) || (a.x >= e && b.x >= e) || (a.y >= e && b.y >= e);
}
/* The ring that began at `from` is complete. The shore is what the end of the tile did not add. */
static cg_status end_ring(maker *m, size_t from, cg_shape_kind kind) {
    const size_t n = m->points - from;
    if (n < 3 || n != m->ring_count) { m->points = from; return CG_OK; }
    if (!add_shape(m, from, kind)) return CG_ERR_MEMORY;
    if (kind != CG_OCEAN) return CG_OK;
    size_t first = 0;
    for (size_t i = 0; i < n; ++i) if (is_cut(m, m->ring[i], m->ring[(i + 1) % n])) { first = i + 1; break; }
    size_t line = m->points;
    for (size_t k = 0; k <= n; ++k) {
        const size_t i = (first + k) % n;
        if (k < n && !is_cut(m, m->ring[i], m->ring[(i + 1) % n])) {
            if (m->points == line) {
                if (!grow((void **)&m->t->points, m->points, &m->point_room, sizeof *m->t->points)) return CG_ERR_MEMORY;
                m->t->points[m->points++] = m->t->points[from + i];
            }
            if (!grow((void **)&m->t->points, m->points, &m->point_room, sizeof *m->t->points)) return CG_ERR_MEMORY;
            m->t->points[m->points++] = m->t->points[from + (i + 1) % n];
        } else if (m->points > line) {
            if (!add_shape(m, line, CG_SHORE)) return CG_ERR_MEMORY;
            line = m->points;
        }
    }
    return CG_OK;
}

static cg_status read_polygon(maker *m, reader geometry, cg_shape_kind kind) {
    uint32_t x = 0, y = 0;
    const int32_t before = m->t->shape_count;
    size_t from = m->points;
    m->ring_count = 0;
    while (more(&geometry)) {
        const uint32_t command = number(&geometry), n = command >> 3, op = command & 7;
        if (n > 1000000 || (op != 1 && op != 2 && op != 7)) break;
        for (uint32_t j = 0; j < n && op != 7; ++j) {
            if (op == 1) {
                const cg_status s = end_ring(m, from, kind);
                if (s != CG_OK) return s;
                from = m->points;
                m->ring_count = 0;
            }
            x += delta(&geometry);
            y += delta(&geometry);
            if (geometry.bad) return CG_ERR_FORMAT;
            const cg_status s = add_point(m, (int32_t)x, (int32_t)y);
            if (s != CG_OK) return s;
            if (!grow((void **)&m->ring, m->ring_count, &m->ring_room, sizeof *m->ring)) return CG_ERR_MEMORY;
            m->ring[m->ring_count++] = (unit){(int32_t)x, (int32_t)y};
        }
    }
    if (geometry.bad) return CG_ERR_FORMAT;
    const cg_status s = end_ring(m, from, kind);
    if (s != CG_OK) return s;
    for (int32_t i = m->t->shape_count - 1; i >= before; --i) if (m->t->shapes[i].kind == kind) { m->t->shapes[i].last = true; break; }
    return CG_OK;
}

typedef enum content { STREETS, NAMES, OCEAN, AREAS, LINES, BORDERS } content;

static bool add_line(maker *m, content what, size_t from, int32_t rank, int32_t label, cg_shape_kind river) {
    if (what != LINES && what != BORDERS) return add_street(m, from, rank, label);
    if (m->points - from < 2) { m->points = from; return true; }
    return add_shape(m, from, river);
}

static cg_status read_layer(maker *m, reader layer, content what) {
    const bool named = what == NAMES;
    int32_t extent = 4096, kind_key = -1, name_key = -1, ref_key = -1, keys = 0;
    m->value_count = 0;
    for (reader r = layer; more(&r) || r.bad;) {
        if (r.bad) return CG_ERR_FORMAT;
        const uint32_t k = number(&r);
        if (k == 26) {
            const slice s = words(&r);
            if (kind_key < 0 && is(s, "kind")) kind_key = keys;
            if (name_key < 0 && is(s, "name")) name_key = keys;
            if (ref_key < 0 && is(s, "ref")) ref_key = keys;
            ++keys;
        } else if (k == 34) {
            reader v = child(&r);
            value w = {.kept = -1};
            if (more(&v) && number(&v) == 10) w.text = words(&v);
            if (v.bad) return CG_ERR_FORMAT;
            if (!grow((void **)&m->values, m->value_count, &m->value_room, sizeof *m->values)) return CG_ERR_MEMORY;
            m->values[m->value_count++] = w;
        } else if (k == 40) extent = (int32_t)number(&r);
        else skip(&r, k);
    }
    if (extent < 1 || extent > 65536) return CG_OK;
    /* A tile has few different heights, and each costs a sinh and an atan. */
    const int32_t margin = extent / 4 + 1, heights = extent + 2 * margin;
    m->extent = extent;
    m->margin = margin;
    if (heights > m->latitude_room) {
        float *p = realloc(m->latitudes, (size_t)heights * sizeof *p);
        if (!p) return CG_ERR_MEMORY;
        m->latitudes = p;
        m->latitude_room = heights;
    }
    for (int32_t i = 0; i < heights; ++i) m->latitudes[i] = NAN;

    for (reader r = layer; more(&r);) {
        const uint32_t k = number(&r);
        if (k != 18) { skip(&r, k); continue; }
        reader f = child(&r), geometry = {0};
        uint32_t type = 0;
        value *kind = NULL, *name = NULL, *ref = NULL;
        while (more(&f)) {
            const uint32_t field = number(&f);
            if (field == 18) {
                reader tags = child(&f);
                while (more(&tags)) {
                    const int64_t key = number(&tags);
                    const uint32_t v = number(&tags);
                    if (tags.bad) return CG_ERR_FORMAT;
                    if (v >= m->value_count) continue;
                    if (key == kind_key) kind = &m->values[v];
                    if (key == name_key) name = &m->values[v];
                    if (key == ref_key) ref = &m->values[v];
                }
            } else if (field == 24) type = number(&f);
            else if (field == 34) geometry = child(&f);
            else skip(&f, field);
        }
        if (f.bad) return CG_ERR_FORMAT;
        if (what == OCEAN || what == AREAS) {
            if (type != 3 || (kind && is(kind->text, "glacier"))) continue;
            const cg_status s = read_polygon(m, geometry, what == OCEAN ? CG_OCEAN : CG_WATER);
            if (s != CG_OK) return s;
            continue;
        }
        if (type != 2) continue;
        value *caption = NULL;
        size_t length = 0;
        if (named) {
            caption = name && name->text.n ? name : ref;
            if (!caption) continue;
            length = caption->text.n;
            if (caption == ref) {                                           /* several references: the first */
                const uint8_t *stop = memchr(ref->text.p, '\n', length);
                if (stop) length = (size_t)(stop - ref->text.p);
            }
            if (blank((slice){caption->text.p, length})) continue;
        }
        const int32_t rank = what == LINES || what == BORDERS ? 0 : kind ? rank_of(kind->text) : -1;
        const cg_shape_kind river = what == BORDERS ? CG_LIMIT : kind && is(kind->text, "river") ? CG_RIVER : CG_STREAM;
        if (rank < 0) continue;
        int32_t label = -1;
        if (caption && (label = keep_text(m, caption, length)) < 0) return CG_ERR_MEMORY;
        uint32_t x = 0, y = 0;
        size_t from = m->points;
        while (more(&geometry)) {
            const uint32_t command = number(&geometry), n = command >> 3, op = command & 7;
            if (n > 1000000 || (op != 1 && op != 2)) break;
            for (uint32_t j = 0; j < n; ++j) {
                if (op == 1 && m->points > from) {
                    if (!add_line(m, what, from, rank, label, river)) return CG_ERR_MEMORY;
                    from = m->points;
                }
                x += delta(&geometry);
                y += delta(&geometry);
                if (geometry.bad) return CG_ERR_FORMAT;
                const cg_status added = add_point(m, (int32_t)x, (int32_t)y);
                if (added != CG_OK) return added;
            }
        }
        if (geometry.bad) return CG_ERR_FORMAT;
        if (!add_line(m, what, from, rank, label, river)) return CG_ERR_MEMORY;
    }
    return CG_OK;
}

static cg_status read_layers(maker *m, reader tile, bool light) {
    cg_status s = CG_OK;
    while (more(&tile) && s == CG_OK) {
        const uint32_t key = number(&tile);
        if (key != 26) { skip(&tile, key); continue; }
        const reader layer = child(&tile);
        slice name = {0};
        reader scan = layer;
        while (more(&scan)) {
            const uint32_t k = number(&scan);
            if (k == 10) { name = words(&scan); break; }
            skip(&scan, k);
        }
        if (scan.bad) return CG_ERR_FORMAT;
        static const struct { const char *name; content what; } wanted[] = {{"streets", STREETS}, {"street_labels", NAMES}, {"ocean", OCEAN},
            {"water_polygons", AREAS}, {"water_lines", LINES}, {"boundaries", BORDERS}};
        for (size_t i = 0; i < sizeof wanted / sizeof *wanted; ++i) {
            if (light && wanted[i].what != OCEAN && wanted[i].what != BORDERS) continue;
            if (is(name, wanted[i].name) && (wanted[i].what != NAMES || m->across >= 1024)) { s = read_layer(m, layer, wanted[i].what); break; }
        }
    }
    return tile.bad ? CG_ERR_FORMAT : s;
}

cg_status cg_tile_read(const unsigned char *data, size_t size, int32_t column, int32_t row, int32_t across, bool light, cg_tile **tile) {
    *tile = NULL;
    unsigned char *open = NULL;
    if (size > 1 && data[0] == 31 && data[1] == 139) {
        const cg_status s = cg_gunzip(data, size, 32u << 20, &open, &size);
        if (s != CG_OK) return s;
        data = open;
    }
    maker m = {.t = calloc(1, sizeof *m.t), .column = column, .row = row, .across = across};
    if (!m.t) { free(open); return CG_ERR_MEMORY; }
    m.t->owners = 1;
    m.t->column = column;
    m.t->row = row;
    m.t->across = across;
    const cg_status s = read_layers(&m, (reader){.p = data, .end = data + size}, light);
    /* Only now do the arrays stay where they are. */
    for (int32_t i = 0; i < m.t->count; ++i) {
        m.t->streets[i].line.points = m.t->points + m.starts[i];
        m.t->streets[i].name = m.labels[i] < 0 ? NULL : m.t->text + m.labels[i];
    }
    for (int32_t i = 0; i < m.t->shape_count; ++i) m.t->shapes[i].line.points = m.t->points + m.shape_starts[i];
    m.t->point_count = m.points;
    free(m.shape_starts);
    free(m.ring);
    free(m.starts);
    free(m.labels);
    free(m.values);
    free(m.latitudes);
    free(open);
    if (s != CG_OK) { cg_tile_drop(m.t); return s; }
    *tile = m.t;
    return CG_OK;
}

void cg_tile_keep(cg_tile *t) { _InterlockedIncrement(&t->owners); }
void cg_tile_drop(cg_tile *t) {
    if (!t || _InterlockedDecrement(&t->owners) > 0) return;
    free(t->streets);
    free(t->shapes);
    free(t->points);
    free(t->text);
    free(t);
}
