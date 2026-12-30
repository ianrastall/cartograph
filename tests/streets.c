/* Streets against what the Unity version makes of them (tests/reference/streets.txt), detailed shores, and damaged tiles.
   Usage: streets_test <atlas> <folder of regions> <reference file> [scratch folder] */
#include "streets_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static int failed, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

typedef uint64_t hash;
#define START 14695981039346656037u
static hash bytes(hash h, const void *p, size_t n) {
    for (const unsigned char *b = p; n--; ++b) h = (h ^ *b) * 1099511628211u;
    return h;
}
static double now(void) {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return 1000.0 * (double)t.QuadPart / (double)f.QuadPart;
}
static bool never(void *with) { ++*(int *)with; return false; }
static bool at_once(void *with) { (void)with; return true; }

static void test_views(const cg_atlas *a, const char *atlas, const char *folder, const char *reference) {
    char line[1024];
    int n = 0, wrong = 0;
    double fetch = 0, draw = 0, worst_fetch = 0, worst_draw = 0, old_fetch = 0, old_draw = 0;
    static cg_street_name names[60000];
    cg_maps *m = NULL;
    CHECK(cg_maps_open(atlas, folder, &m) == CG_OK);
    cg_chart *c = cg_chart_create();
    FILE *r = fopen(reference, "rb");
    if (!r || !c || !m) { printf("cannot start\n"); exit(2); }
    for (; fgets(line, sizeof line, r); ++n) {
        char *f[12];
        int k = 0;
        for (char *p = line; p && k < 12;) { f[k++] = p; p = strchr(p, '\t'); if (p) *p++ = 0; }
        if (k < 12) break;
        const int w = atoi(f[0]), h = atoi(f[1]);
        const cg_point at = {strtof(f[2], NULL), strtof(f[3], NULL)};
        cg_chart_resize(c, w, h);
        cg_chart_view(c, at, strtof(f[4], NULL));
        cg_streets *s = NULL;
        double t = now();
        const cg_status got = cg_maps_streets(m, cg_chart_geo(c, (cg_point){0, 0}), cg_chart_geo(c, (cg_point){(float)w, (float)h}), NULL, NULL, &s);
        t = now() - t;
        fetch += t;
        worst_fetch = max(worst_fetch, t);
        old_fetch += atof(f[10]);
        old_draw += atof(f[11]);
        hash x = START, y = START, z = START;
        for (int32_t i = 0; i < cg_streets_parts(s); ++i) {
            int32_t count;
            const cg_street *q = cg_streets_part(s, i, &count);
            for (; count > 0; --count, ++q) {
                const char *name = q->name ? q->name : "-";
                x = bytes(bytes(bytes(x, &q->rank, 4), name, strlen(name) + 1), &q->line.count, 4);
                x = bytes(x, q->line.points, (size_t)q->line.count * sizeof *q->line.points);
            }
        }
        const int32_t named = cg_chart_street_names(c, s, 1, names, 60000);
        for (int32_t i = 0; i < named && i < 60000; ++i) y = bytes(bytes(y, names[i].text, strlen(names[i].text) + 1), &names[i].at, sizeof names[i].at);
        const cg_scene scene = {.selected = cg_pick(a, 0, at), .wrong = -1, .water = true, .roads = true, .ui = 1, .streets = s};
        t = now();
        const uint32_t *p = cg_chart_draw(c, a, &scene);
        t = now() - t;
        draw += t;
        worst_draw = max(worst_draw, t);
        for (int32_t i = 0; p && i < w * h; ++i) { const uint32_t v = p[i] & 0xffffff; z = bytes(z, &v, 4); }
        const bool same = got == CG_OK && cg_streets_count(s) == atoi(f[5]) && x == strtoull(f[6], NULL, 16) && named == atoi(f[7]) &&
            y == strtoull(f[8], NULL, 16) && z == strtoull(f[9], NULL, 16);
        if (!same) {
            ++wrong;
            printf("view %d at %s %s zoom %s: status %d, %d streets of %s (%s), %d names of %s (%s), picture %s\n", n + 1, f[2], f[3], f[4], got, cg_streets_count(s), f[5],
                x == strtoull(f[6], NULL, 16) ? "same" : "different", named, f[7], y == strtoull(f[8], NULL, 16) ? "same" : "different",
                z == strtoull(f[9], NULL, 16) ? "same" : "different");
        }
        cg_streets_close(s);
    }
    fclose(r);
    printf("%d views, %d different. Reading %.1f ms each, %.0f at most (C# %.1f). Drawing %.1f ms each, %.0f at most (C# %.1f)\n",
        n, wrong, fetch / n, worst_fetch, old_fetch / n, draw / n, worst_draw, old_draw / n);
    CHECK(n > 10 && wrong == 0);

    /* Stopping, and streets that outlive the maps */
    cg_streets *s = NULL;
    int asked = 0;
    CHECK(cg_maps_streets(m, (cg_point){1.5f, 42.52f}, (cg_point){1.54f, 42.5f}, at_once, NULL, &s) == CG_STOPPED && !s);
    CHECK(cg_maps_streets(m, (cg_point){1.5f, 42.52f}, (cg_point){1.54f, 42.5f}, never, &asked, &s) == CG_OK && asked > 0);
    CHECK(cg_maps_streets(m, (cg_point){2, 1}, (cg_point){1, 2}, NULL, NULL, &s) == CG_ERR_ARGUMENT && !s);
    CHECK(cg_maps_streets(m, (cg_point){1.5f, 42.52f}, (cg_point){1.54f, 42.5f}, NULL, NULL, &s) == CG_OK && cg_streets_count(s) > 0);
    cg_maps_close(m);
    int32_t count;
    const cg_street *q = cg_streets_part(s, 0, &count);
    CHECK(q && count > 0 && q[count - 1].line.points[0].x > 1);
    cg_streets_close(s);
    cg_chart_destroy(c);
}

/* Draws a tile as if it were the only one there. */
static bool draw_tile(cg_chart *c, const cg_atlas *a, cg_tile *t, float zoom) {
    const double e = 3.14159265358979323846, n = t->across;
    cg_chart_view(c, (cg_point){(float)(360 * (t->column + .5) / n - 180), (float)(180 / e * atan(sinh(e * (1 - 2 * (t->row + .5) / n))))}, zoom);
    cg_part part = {.tile = t};
    static int64_t number;
    const cg_point m = cg_chart_center(c);
    cg_streets around = {.parts = &part, .tile_count = 1, .north_west = {m.x - .25f, m.y + .25f}, .south_east = {m.x + .25f, m.y - .25f}};
    const cg_streets s = {.parts = &part, .tile_count = 1, .count = t->count, .number = --number, .around = &around};
    const cg_scene scene = {.selected = 0, .wrong = -1, .water = true, .roads = true, .ui = 1, .streets = &s, .detailed = true};
    return cg_chart_draw(c, a, &scene) != NULL;
}

static bool exact;
static const uint32_t *shores(cg_chart *c, const cg_atlas *a, cg_maps *m, int32_t place, bool detailed, bool water, cg_streets **s) {
    cg_streets_close(*s);
    *s = NULL;
    const cg_point middle = cg_chart_screen(c, cg_chart_center(c));
    cg_maps_streets(m, cg_chart_geo(c, (cg_point){0, 0}), cg_chart_geo(c, (cg_point){2 * middle.x, 2 * middle.y}), NULL, NULL, s);
    cg_streets *better = NULL;
    if (exact && cg_maps_borders(m, *s, NULL, NULL, &better) == CG_OK) { cg_streets_close(*s); *s = better; }
    const cg_scene scene = {.selected = place, .wrong = -1, .water = water, .roads = true, .ui = 1, .streets = *s, .detailed = detailed};
    return cg_chart_draw(c, a, &scene);
}
/* The harbour of Monaco, which the outlines of the atlas do not have */
static void test_shores(const cg_atlas *a, const char *atlas, const char *folder, const char *scratch) {
    static uint32_t first[640 * 480];
    const size_t all = sizeof first;
    cg_match found;
    CHECK(cg_search(a, "Monaco", &found, 1) == 1);
    const int32_t monaco = found.town ? cg_home_of(a, found.index) : found.index;
    cg_maps *m = NULL;
    cg_streets *s = NULL;
    cg_chart *c = cg_chart_create();
    CHECK(cg_maps_open(atlas, folder, &m) == CG_OK && cg_chart_resize(c, 640, 480) == CG_OK);
    cg_chart_view(c, (cg_point){7.4245f, 43.7335f}, 20000);
    const cg_point harbour = cg_chart_screen(c, (cg_point){7.4265f, 43.7350f}), rock = cg_chart_screen(c, (cg_point){7.4245f, 43.7312f});
    const uint32_t *p = shores(c, a, m, monaco, false, true, &s);
    CHECK(p && cg_chart_pick(c, a, 0, harbour) == cg_pick(a, 0, (cg_point){7.4265f, 43.7350f}));
    if (p) memcpy(first, p, all);
    p = shores(c, a, m, monaco, true, true, &s);
    CHECK(p && memcmp(first, p, all) != 0);
    CHECK(cg_chart_pick(c, a, 0, harbour) == -1 && cg_chart_pick(c, a, 0, rock) == monaco);
    CHECK(cg_chart_pick(c, a, 0, (cg_point){-1, 0}) == -1 && cg_chart_pick(c, a, 0, (cg_point){0, 480}) == -1 && cg_chart_pick(c, a, 0, (cg_point){NAN, 0}) == -1);
    /* A click between moving the map and the next picture */
    cg_chart_view(c, cg_chart_center(c), 19000);
    CHECK(cg_chart_pick(c, a, 0, (cg_point){320, 240}) == cg_pick(a, 0, cg_chart_center(c)));
    cg_chart_view(c, (cg_point){7.4245f, 43.7335f}, 20000);
    if (p) { p = shores(c, a, m, monaco, true, true, &s); memcpy(first, p, all); }
    p = shores(c, a, m, monaco, true, true, &s);
    CHECK(p && memcmp(first, p, all) == 0);
    /* Beausoleil is in France, on land that the outlines miss and with Monaco the nearest. */
    const int32_t france = cg_pick(a, 0, (cg_point){2, 47});
    const cg_point beausoleil = {7.4185f, 43.7425f};
    CHECK(cg_chart_pick(c, a, 0, cg_chart_screen(c, beausoleil)) == monaco);
    exact = true;
    p = shores(c, a, m, monaco, true, true, &s);
    CHECK(p && memcmp(first, p, all) != 0 && cg_chart_pick(c, a, 0, cg_chart_screen(c, beausoleil)) == france);
    CHECK(cg_chart_pick(c, a, 0, rock) == monaco && cg_chart_pick(c, a, 0, harbour) == -1);
    if (p) memcpy(first, p, all);
    CHECK(cg_chart_resize(c, 80, 60) == CG_OK);
    cg_chart_view(c, beausoleil, 12000);
    p = shores(c, a, m, monaco, true, true, &s);
    CHECK(p && cg_chart_pick(c, a, 0, (cg_point){40, 30}) == france);
    CHECK(cg_chart_resize(c, 640, 480) == CG_OK);
    cg_chart_view(c, (cg_point){7.4245f, 43.7335f}, 20000);
    cg_streets *none = NULL;
    CHECK(cg_maps_borders(m, s, at_once, NULL, &none) == CG_STOPPED && !none && cg_maps_borders(m, NULL, NULL, NULL, &none) == CG_ERR_ARGUMENT);
    p = shores(c, a, m, monaco, true, false, &s);
    CHECK(p && cg_chart_pick(c, a, 0, harbour) == -1);

    /* A second region with the same squares must not change a pixel. */
    static const char *const second[] = {"mc", "fr-provence-alpes-cote-d-azur"};
    char version[100] = "", path[700], to[700];
    snprintf(path, sizeof path, "%s/mc/active.json", folder);
    FILE *f = fopen(path, "rb");
    if (!f || fscanf(f, "{\"schema\":1,\"version\":\"%90[^\"]", version) != 1) exit(2);
    fclose(f);
    snprintf(path, sizeof path, "%s/mc/versions/%s/package.mbtiles", folder, version);
    CreateDirectoryA(scratch, NULL);
    snprintf(to, sizeof to, "%s/two", scratch);
    CreateDirectoryA(to, NULL);
    for (int i = 0; i < 2; ++i) {
        static const char *const inside[] = {"", "/versions", "/versions/v1"};
        for (int k = 0; k < 3; ++k) { snprintf(to, sizeof to, "%s/two/%s%s", scratch, second[i], inside[k]); CreateDirectoryA(to, NULL); }
        snprintf(to, sizeof to, "%s/two/%s/active.json", scratch, second[i]);
        f = fopen(to, "wb");
        if (!f) exit(2);
        fputs("{\"version\":\"v1\"}", f);
        fclose(f);
        snprintf(to, sizeof to, "%s/two/%s/versions/v1/package.mbtiles", scratch, second[i]);
        CHECK(CopyFileA(path, to, FALSE));
    }
    const int32_t parts = cg_streets_parts(s);
    cg_maps_close(m);
    snprintf(to, sizeof to, "%s/two", scratch);
    CHECK(cg_maps_open(atlas, to, &m) == CG_OK);
    p = shores(c, a, m, monaco, true, true, &s);
    CHECK(p && cg_streets_parts(s) == 2 * parts && memcmp(first, p, all) == 0);
    exact = false;
    cg_streets_close(s);
    cg_maps_close(m);
    cg_chart_destroy(c);
}

/* Tiles of the small regions, damaged in many ways */
static void damage_tile(const cg_atlas *a, cg_package *p, int32_t x, int32_t y, cg_shape_kind has) {
    const unsigned char *data;
    size_t size, open_size = 0;
    CHECK(cg_package_tile(p, 14, x, y, &data, &size) == CG_OK && size > 1000);
    unsigned char *open = NULL, *copy = NULL;
    CHECK(cg_gunzip(data, size, 32 << 20, &open, &open_size) == CG_OK && open_size > size);
    CHECK(cg_gunzip(data, size, open_size - 1, &copy, &(size_t){0}) == CG_ERR_FORMAT);
    if (!open) exit(2);
    cg_chart *c = cg_chart_create();
    cg_chart_resize(c, 300, 200);
    srand(3);
    int refused = 0, read = 0;
    const double from = now();
    for (int i = 0; i < 2000; ++i) {
        /* Packed ones must all be noticed. Unpacked ones may still be a map, but must do no harm. */
        const bool packed = i % 3 == 0;
        const unsigned char *source = packed ? data : open;
        size_t n = packed ? size : open_size;
        if (i % 5 == 0) n = (size_t)((double)rand() / (RAND_MAX + 1.0) * (double)n);
        /* An own block of exactly that size, so that a checker of memory sees every step too far */
        unsigned char *piece = malloc(n + !n);
        if (!piece) exit(2);
        memcpy(piece, source, n);
        const int hits = i % 5 == 0 ? 0 : 1 + i % 9;
        for (int k = 0; k < hits && n; ++k) {
            const size_t at = (size_t)((double)rand() / (RAND_MAX + 1.0) * (double)(i % 2 ? n : min(n, 300)));
            piece[at] ^= (unsigned char)(1 + rand() % 255);
        }
        cg_tile *t = NULL;
        const cg_status s = cg_tile_read(piece, n, x, y, 1 << 14, false, &t);
        if (s != CG_OK) { ++refused; if (t) ++failed; } else ++read;
        /* What is left of the map must be drawn without harm. */
        if (t && i % 2 && !draw_tile(c, a, t, i % 4 == 1 ? 5000 : 400)) ++failed;
        cg_tile_drop(t);
        free(piece);
    }
    printf("damaged tiles: %d refused, %d read, %.1f ms each\n", refused, read, (now() - from) / 2000);
    CHECK(refused > 600);
    cg_tile *t = NULL;
    CHECK(cg_tile_read(open, open_size, x, y, 1 << 14, false, &t) == CG_OK && t->count > 20);
    bool there = false;
    for (int32_t i = 0; i < t->shape_count; ++i) there = there || t->shapes[i].kind == has;
    CHECK(there && draw_tile(c, a, t, 5000));
    cg_tile_drop(t);
    cg_chart_destroy(c);
    free(open);
}
static cg_package *package_of(const char *folder, const char *region, char *path, size_t room) {
    char version[100] = "";
    snprintf(path, room, "%s/%s/active.json", folder, region);
    FILE *f = fopen(path, "rb");
    if (!f || fscanf(f, "{\"schema\":1,\"version\":\"%90[^\"]", version) != 1) exit(2);
    fclose(f);
    snprintf(path, room, "%s/%s/versions/%s/package.mbtiles", folder, region, version);
    cg_package *p = cg_package_open(path);
    CHECK(p != NULL);
    if (!p) exit(2);
    return p;
}
static void test_damage(const cg_atlas *a, const char *atlas, const char *folder, const char *scratch) {
    char path[600], command[1300];
    FILE *f;
    cg_package *p = package_of(folder, "mc", path, sizeof path);
    damage_tile(a, p, 8530, 5974, CG_SHORE);
    cg_package_close(p);
    p = package_of(folder, "ad", path, sizeof path);
    const unsigned char *data;
    size_t size;
    CHECK(cg_package_tile(p, 14, 1, 1, &data, &size) == CG_OK && !size);
    damage_tile(a, p, 8261, 6050, CG_STREAM);
    cg_package_close(p);
    cg_tile *t = NULL;
    CHECK(cg_tile_read((const unsigned char *)"", 0, 0, 0, 1, true, &t) == CG_OK && t->count == 0 && t->shape_count == 0);
    cg_tile_drop(t);

    /* A folder with a name that needs care, whose pointer or package is bad */
    snprintf(command, sizeof command, "%s/k\xC3\xBC\x6Ehl #1%%?", scratch);
    command[strlen(command) - 1] = 0;                              /* no question marks in file names */
    wchar_t wide[600], from_wide[600], file[700];
    MultiByteToWideChar(CP_UTF8, 0, command, -1, wide, 600);
    MultiByteToWideChar(CP_UTF8, 0, path, -1, from_wide, 600);
    CreateDirectoryW(wide, NULL);
    const wchar_t *const inside[] = {L"/ad", L"/ad/versions", L"/ad/versions/v1"};
    for (int i = 0; i < 3; ++i) { swprintf(file, 700, L"%s%s", wide, inside[i]); CreateDirectoryW(file, NULL); }
    swprintf(file, 700, L"%s/ad/versions/v1/package.mbtiles", wide);
    CHECK(CopyFileW(from_wide, file, FALSE));
    static const struct { const char *pointer; int streets; } tries[] = {{"{\"schema\":1, \"version\" : \"v1\"}", 1}, {"{\"version\":\"../v1\"}", 0},
        {"{\"version\":\"v1", 0}, {"{\"version\":1}", 0}, {"", 0}, {"{\"version\":\"..\"}", 0}, {"{\"version\":\"v2\"}", -1}};
    for (int i = 0; i < 8; ++i) {
        wchar_t pointer[700];
        swprintf(pointer, 700, L"%s/ad/active.json", wide);
        f = _wfopen(pointer, L"wb");
        if (!f) exit(2);
        fputs(tries[i % 7].pointer, f);
        fclose(f);
        if (i == 7) { f = _wfopen(file, L"wb"); fputs("This is no database.", f); fclose(f); }
        cg_maps *m = NULL;
        cg_streets *s = NULL;
        CHECK(cg_maps_open(atlas, command, &m) == CG_OK);
        const cg_status got = cg_maps_streets(m, (cg_point){1.5f, 42.52f}, (cg_point){1.54f, 42.5f}, NULL, NULL, &s);
        const int want = i == 7 ? -1 : tries[i].streets;
        CHECK(s && (cg_streets_count(s) > 0) == (want > 0) && (got == CG_OK) == (want >= 0));
        cg_streets_close(s);
        cg_maps_close(m);
    }
    DeleteFileW(file);
    cg_maps *m = NULL;
    CHECK(cg_maps_open(atlas, "", &m) == CG_ERR_ARGUMENT && cg_maps_open("nowhere", command, &m) == CG_ERR_IO && !m);
}

int main(int argc, char **argv) {
    if (argc < 4) { printf("usage: streets_test <atlas> <regions> <reference file> [scratch]\n"); return 2; }
    cg_atlas *a = NULL;
    if (cg_atlas_open(argv[1], &a, NULL, 0) != CG_OK) return 2;
    test_views(a, argv[1], argv[2], argv[3]);
    if (argc > 4) { test_shores(a, argv[1], argv[2], argv[4]); test_damage(a, argv[1], argv[2], argv[4]); }
    cg_atlas_close(a);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
