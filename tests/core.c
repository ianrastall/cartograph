/* The atlas, its search and its picture against what the Unity version answers (tests/reference),
   and against damaged files. Usage: core_test <atlas folder> <reference folder> <scratch folder> */
#include "cartograph.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failed, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

typedef uint64_t hash;
static hash bytes(hash h, const void *p, size_t n) {
    for (const unsigned char *b = p; n--; ++b) h = (h ^ *b) * 1099511628211u;
    return h;
}
static hash text(hash h, const char *s) { return bytes(h, s, strlen(s) + 1); }
static hash number(hash h, int32_t v) { return bytes(h, &v, 4); }
static hash path(hash h, const cg_path *p) { return bytes(number(h, p->count), p->points, (size_t)p->count * sizeof *p->points); }
#define START 14695981039346656037u

static char line[8192];
static FILE *file(const char *folder, const char *name, const char *mode) {
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", folder, name);
    FILE *f = fopen(p, mode);
    if (!f) { printf("cannot open %s\n", p); exit(2); }
    return f;
}
/* Splits at tabs. Empty fields count. */
static int fields(FILE *f, char **out, int most) {
    if (!fgets(line, sizeof line, f)) return 0;
    line[strcspn(line, "\r\n")] = 0;
    int n = 0;
    for (char *p = line; p && n < most; ) {
        out[n++] = p;
        p = strchr(p, '\t');
        if (p) *p++ = 0;
    }
    return n;
}

static void test_contents(const cg_atlas *a, const char *reference) {
    char *f[16];
    FILE *r = file(reference, "atlas.txt", "rb");
    CHECK(fields(r, f, 16) == 8);
    CHECK(cg_layer_at(a, 0)->count == atoi(f[0]) && cg_layer_count(a) - 1 == atoi(f[1]) && cg_place_count(a) == atoi(f[2]));
    CHECK(cg_major_town_count(a) == atoi(f[3]) && cg_locality_count(a) == atoi(f[4]));
    CHECK(cg_river_count(a) == atoi(f[5]) && cg_lake_count(a) == atoi(f[6]) && cg_road_count(a) == atoi(f[7]));
    hash h = START, t = START, g = START;
    for (int32_t i = 0; i < cg_place_count(a); ++i) {
        const cg_place *p = cg_place_at(a, i);
        h = text(text(text(text(text(text(text(h, p->name), p->continent), p->country), p->capital), p->flag), p->summary), p->details);
        const unsigned char e = p->eligible;
        h = number(bytes(bytes(h, &e, 1), &p->pin, sizeof p->pin), p->ring_count);
        for (int32_t k = 0; k < p->ring_count; ++k) h = path(h, &p->rings[k]);
        h = number(h, p->focus);
        for (int32_t k = 0; k < p->neighbour_count; ++k) h = number(h, p->neighbours[k]);
    }
    for (int32_t i = 0; i < cg_town_count(a); ++i) {
        const cg_town *v = cg_town_at(a, i);
        t = number(number(bytes(t, &v->at, sizeof v->at), v->rank), v->population);
        t = text(text(text(text(text(text(text(text(t, v->name), v->country), v->region), v->code), v->state_code), v->zone), v->year), cg_town_fold(a, i));
    }
    for (int32_t i = 0; i < cg_river_count(a); ++i) g = path(g, cg_river_at(a, i));
    for (int32_t i = 0; i < cg_lake_count(a); ++i) g = path(g, cg_lake_at(a, i));
    for (int32_t i = 0; i < cg_road_count(a); ++i) g = path(number(g, cg_road_at(a, i)->rank), &cg_road_at(a, i)->line);
    CHECK(fields(r, f, 16) == 3);
    CHECK(h == strtoull(f[0], NULL, 16));
    CHECK(t == strtoull(f[1], NULL, 16));
    CHECK(g == strtoull(f[2], NULL, 16));
    fclose(r);
}

static void test_picks(const cg_atlas *a, const char *reference) {
    char *f[16];
    int n = 0, wrong = 0;
    FILE *r = file(reference, "picks.txt", "rb");
    for (; fields(r, f, 16) == 4; ++n) wrong += cg_pick(a, atoi(f[0]), (cg_point){strtof(f[1], NULL), strtof(f[2], NULL)}) != atoi(f[3]);
    fclose(r);
    CHECK(n == 3000 && wrong == 0);
    CHECK(cg_pick(a, -1, (cg_point){0, 0}) == -1 && cg_pick(a, 0, (cg_point){NAN, 0}) == -1);
}

static void test_search(const cg_atlas *a, const char *reference) {
    char *f[16], wanted[9][512], query[256] = "";
    int n = 0, want = -1, different = 0, sets = 0;
    FILE *r = file(reference, "search.txt", "rb");
    for (bool more = true; more;) {
        const int k = fields(r, f, 16);
        more = k > 0;
        if (more && strcmp(f[0], "?") != 0) { snprintf(wanted[want++], sizeof *wanted, "%s\t%s\t%s", f[0], f[1], f[2]); continue; }
        if (want >= 0) {
            cg_match m[8];
            const int32_t got = cg_search(a, query, m, 8);
            bool same = got == want;
            char have[8][512];
            for (int32_t i = 0; i < got; ++i) {
                char note[400];
                const char *name;
                if (m[i].town) {
                    const cg_town *t = cg_town_at(a, m[i].index);
                    name = t->name;
                    if (!t->country[0]) snprintf(note, sizeof note, "City");
                    else if (t->region[0] && strcmp(t->region, t->country)) snprintf(note, sizeof note, "%s \xC2\xB7 %s", t->region, t->country);
                    else snprintf(note, sizeof note, "%s", t->country);
                } else {
                    const cg_place *p = cg_place_at(a, m[i].index);
                    name = p->name;
                    snprintf(note, sizeof note, "%s%s%s", p->layer ? p->country : p->continent, p->capital[0] ? "   /   " : "", p->capital);
                }
                snprintf(have[i], sizeof *have, "%d\t%s\t%s", m[i].score, name, note);
                same = same && strcmp(have[i], wanted[i]) == 0;
            }
            ++n;
            if (!same) {
                ++different;
                printf("search \"%s\"\n", query);
                for (int32_t i = 0; i < got || i < want; ++i) printf("   %-60s | %s\n", i < want ? wanted[i] : "", i < got ? have[i] : "");
            }
        }
        if (more) { snprintf(query, sizeof query, "%s", f[1]); want = 0; ++sets; }
    }
    fclose(r);
    printf("search: %d questions, %d answered differently\n", n, different);
    CHECK(n == 200 && different == 0);
    char big[4000];
    memset(big, 'a', sizeof big - 1);
    big[sizeof big - 1] = 0;
    cg_match m[8];
    CHECK(cg_search(a, big, m, 8) == 0 && cg_search(a, "\xff\xfe", m, 8) == 8 && cg_search(a, "tokyo", m, 0) == 0);
    char small[4];
    CHECK(cg_fold("\xC3\x89t\xC3\xA9", small, sizeof small) == 3 && strcmp(small, "ete") == 0 && cg_fold("Tokyo", small, sizeof small) == 5 && strcmp(small, "tok") == 0);
}

static int32_t named(const cg_atlas *a, int32_t layer, const char *name) {
    const cg_layer *in = cg_layer_at(a, layer);
    for (int32_t i = in->first; name[0] && i < in->first + in->count; ++i) if (strcmp(cg_place_at(a, i)->name, name) == 0) return i;
    return -1;
}

static void test_pictures(const cg_atlas *a, const char *reference) {
    char *f[16];
    int n = 0;
    cg_chart *c = cg_chart_create();
    const cg_scene empty = {.selected = -1, .wrong = -1, .ui = 1};
    CHECK(c && !cg_chart_draw(c, a, &empty) && cg_chart_resize(c, 0, 5) == CG_ERR_ARGUMENT);
    FILE *r = file(reference, "frames.txt", "rb");
    for (; fields(r, f, 16) == 15; ++n) {
        const cg_scene s = {f[0][0] ? cg_layer_of(a, f[0]) : 0, 0, 0, f[9][0] == '1', f[10][0] == '1', strtof(f[3], NULL)};
        cg_scene t = s;
        t.selected = named(a, s.layer, f[7]);
        t.wrong = named(a, s.layer, f[8]);
        const int32_t w = atoi(f[1]), h = atoi(f[2]);
        const float zoom = strtof(f[6], NULL);
        CHECK(cg_chart_resize(c, w, h) == CG_OK);
        if (zoom > 0) cg_chart_view(c, (cg_point){strtof(f[4], NULL), strtof(f[5], NULL)}, zoom);
        else {
            const cg_place *p = cg_place_at(a, t.selected >= 0 ? t.selected : named(a, 0, f[0]));
            cg_chart_fit(c, &p->rings[p->focus], t.selected >= 0 ? 1.5f : 1.23f);
        }
        cg_chart_magnify(c, 1.6f, (float)w * .3f, (float)h * .7f);
        CHECK(cg_chart_center(c).x == strtof(f[11], NULL) && cg_chart_center(c).y == strtof(f[12], NULL) && cg_chart_zoom(c) == strtof(f[13], NULL));
        const uint32_t *p = NULL;
        clock_t best = 0;
        for (int again = 0; again < 3; ++again) {
            const clock_t from = clock();
            p = cg_chart_draw(c, a, &t);
            const clock_t took = clock() - from;
            if (!again || took < best) best = took;
        }
        hash x = START;
        for (int32_t i = 0; p && i < w * h; ++i) x = number(x, (int32_t)(p[i] & 0xffffff));
        if (x != strtoull(f[14], NULL, 16)) printf("picture %d: %s %s %dx%d\n", n, f[0], f[7], w, h);
        CHECK(x == strtoull(f[14], NULL, 16));
        printf("picture %s %s %dx%d: %.0f ms\n", f[0], f[7], w, h, 1000.0 * best / CLOCKS_PER_SEC);
    }
    fclose(r);
    CHECK(n == 9);
    cg_chart_destroy(c);
}

static void test_towns(const cg_atlas *a, const char *reference) {
    char *f[16];
    int n = 0, wrong = 0;
    static int32_t towns[2000];
    cg_chart *c = cg_chart_create();
    CHECK(c && cg_chart_towns(c, a, towns, 2000) == 0);
    FILE *r = file(reference, "towns.txt", "rb");
    for (; fields(r, f, 16) == 7; ++n) {
        CHECK(cg_chart_resize(c, atoi(f[0]), atoi(f[1])) == CG_OK);
        cg_chart_view(c, (cg_point){strtof(f[2], NULL), strtof(f[3], NULL)}, strtof(f[4], NULL));
        const int32_t count = cg_chart_towns(c, a, towns, 2000);
        hash h = START;
        for (int32_t i = 0; i < count && i < 2000; ++i) {
            const cg_town *t = cg_town_at(a, towns[i]);
            h = bytes(text(h, t->name), &t->at, sizeof t->at);
        }
        if (count != atoi(f[5]) || h != strtoull(f[6], NULL, 16)) { ++wrong; printf("towns %d: %d, not %s\n", n, count, f[5]); }
        CHECK(cg_chart_towns(c, a, towns, 3) == count && cg_chart_towns(c, a, NULL, 9) == count);
    }
    fclose(r);
    CHECK(n == 60 && wrong == 0);
    cg_chart_destroy(c);
}

/* Files that end early or have changed bytes are refused, or read without harm. */
static char *whole(const char *folder, const char *name, size_t *n) {
    FILE *f = file(folder, name, "rb");
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    rewind(f);
    char *p = malloc(*n + 1);
    if (!p || fread(p, 1, *n, f) != *n) exit(2);
    fclose(f);
    return p;
}
static void save(const char *folder, const char *name, const char *p, size_t n) {
    FILE *f = file(folder, name, "wb");
    if (fwrite(p, 1, n, f) != n) exit(2);
    fclose(f);
}
static void test_damage(const char *atlas, const char *scratch) {
    static const char *const names[] = {"atlas.bin", "physical.bin", "roads.bin", "localities.tsv"};
    char *data[4], message[200];
    size_t size[4];
    for (int i = 0; i < 4; ++i) { data[i] = whole(atlas, names[i], &size[i]); }
    /* A small atlas: the world alone, a few towns, a few roads */
    size[3] = 60000;
    const int32_t one = 1;
    memcpy(data[0] + 4, &one, 4);
    for (int i = 0; i < 4; ++i) save(scratch, names[i], data[i], size[i]);
    cg_atlas *a = NULL;
    CHECK(cg_atlas_open(scratch, &a, message, sizeof message) == CG_OK && cg_layer_count(a) == 1);
    cg_atlas_close(a);
    CHECK(cg_atlas_open("no such folder", &a, message, sizeof message) == CG_ERR_IO && !a && message[0]);
    CHECK(cg_atlas_open(NULL, &a, NULL, 0) == CG_ERR_ARGUMENT);
    int refused = 0, rounds = 0;
    srand(5);
    for (int i = 0; i < 4; ++i) {
        for (int k = 0; k < 12; ++k, ++rounds) {
            char *copy = malloc(size[i] + 1);
            if (!copy) exit(2);
            memcpy(copy, data[i], size[i]);
            size_t n = size[i];
            if (k < 4) n = (size_t)((double)rand() / RAND_MAX * (double)(k < 2 ? 200 : n));
            else for (int m = 0; m < 1 << (k - 4); ++m) copy[(size_t)((double)rand() / (RAND_MAX + 1.0) * (double)(k % 2 ? n : 4000))] = (char)rand();
            save(scratch, names[i], copy, n);
            free(copy);
            const cg_status s = cg_atlas_open(scratch, &a, message, sizeof message);
            if (s != CG_OK) { ++refused; CHECK(!a && message[0]); }
            else {
                cg_match m[8];
                cg_search(a, "san", m, 8);
                cg_pick(a, 0, (cg_point){10, 50});
            }
            cg_atlas_close(a);
        }
        save(scratch, names[i], data[i], size[i]);
    }
    printf("damage: %d files, %d refused\n", rounds, refused);
    CHECK(refused >= 12);
    for (int i = 0; i < 4; ++i) free(data[i]);
}

int main(int argc, char **argv) {
    if (argc != 4) { printf("usage: core_test <atlas> <reference> <scratch>\n"); return 2; }
    char message[200];
    cg_atlas *a = NULL;
    const clock_t from = clock();
    if (cg_atlas_open(argv[1], &a, message, sizeof message) != CG_OK) { printf("%s\n", message); return 1; }
    printf("opened in %.0f ms\n", 1000.0 * (clock() - from) / CLOCKS_PER_SEC);
    test_contents(a, argv[2]);
    test_picks(a, argv[2]);
    test_search(a, argv[2]);
    test_pictures(a, argv[2]);
    test_towns(a, argv[2]);
    cg_atlas_close(a);
    test_damage(argv[1], argv[3]);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
