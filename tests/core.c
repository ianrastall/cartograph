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
    CHECK(fields(r, f, 16) == 5);
    CHECK(cg_layer_at(a, 0)->count == atoi(f[0]) && cg_layer_count(a) - 1 == atoi(f[1]) && cg_place_count(a) == atoi(f[2]));
    CHECK(cg_river_count(a) == atoi(f[3]) && cg_lake_count(a) == atoi(f[4]));
    hash h = START, g = START;
    for (int32_t i = 0; i < cg_place_count(a); ++i) {
        const cg_place *p = cg_place_at(a, i);
        h = text(text(text(text(text(text(text(h, p->name), p->continent), p->country), p->capital), p->flag), p->summary), p->details);
        const unsigned char e = p->eligible;
        h = number(bytes(bytes(h, &e, 1), &p->pin, sizeof p->pin), p->ring_count);
        for (int32_t k = 0; k < p->ring_count; ++k) h = path(h, &p->rings[k]);
        h = number(h, p->focus);
        for (int32_t k = 0; k < p->neighbour_count; ++k) h = number(h, p->neighbours[k]);
    }
    for (int32_t i = 0; i < cg_river_count(a); ++i) g = path(g, cg_river_at(a, i));
    for (int32_t i = 0; i < cg_lake_count(a); ++i) g = path(g, cg_lake_at(a, i));
    CHECK(fields(r, f, 16) == 2);
    CHECK(h == strtoull(f[0], NULL, 16));
    CHECK(g == strtoull(f[1], NULL, 16));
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
            /* The original knows other cities. Of the places it must find the same, in the same order. */
            cg_match m[64];
            const int32_t all = cg_search(a, query, m, 64);
            int32_t got = 0;
            for (int32_t i = 0; i < all && got < 8; ++i) if (!m[i].city) m[got++] = m[i];
            bool same = got == want;
            char have[8][512];
            for (int32_t i = 0; i < got; ++i) {
                const cg_place *p = cg_place_at(a, m[i].index);
                snprintf(have[i], sizeof *have, "%d\t%s\t%s%s%s", m[i].score, p->name, p->layer ? p->country : p->continent, p->capital[0] ? "   /   " : "", p->capital);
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
    for (; fields(r, f, 16) == 14; ++n) {
        const cg_scene s = {f[0][0] ? cg_layer_of(a, f[0]) : 0, 0, 0, f[9][0] == '1', strtof(f[3], NULL)};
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
        CHECK(cg_chart_center(c).x == strtof(f[10], NULL) && cg_chart_center(c).y == strtof(f[11], NULL) && cg_chart_zoom(c) == strtof(f[12], NULL));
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
        if (x != strtoull(f[13], NULL, 16)) printf("picture %d: %s %s %dx%d\n", n, f[0], f[7], w, h);
        CHECK(x == strtoull(f[13], NULL, 16));
        printf("picture %s %s %dx%d: %.0f ms\n", f[0], f[7], w, h, 1000.0 * best / CLOCKS_PER_SEC);
    }
    fclose(r);
    CHECK(n == 9);
    cg_chart_destroy(c);
}

/* The list of cities: short, in the right country, with the capital */
static float beside(float a, float b) { return fabsf(a - b); }
static void test_cities(const cg_atlas *a) {
    const cg_layer *world = cg_layer_at(a, 0);
    int32_t total = 0, away = 0, most = 0;
    for (int32_t i = 0; i < world->count; ++i) {
        const cg_place *p = cg_place_at(a, i);
        int32_t n, capitals = 0;
        const int32_t first = cg_cities_of(a, i, &n);
        CHECK(first == total && n <= 9);
        total += n;
        if (n > most) most = n;
        for (int32_t k = first; k < first + n; ++k) {
            const cg_city *c = cg_city_at(a, k);
            CHECK(c->home == i && c->name[0]);
            if (c->capital) {
                ++capitals;
                CHECK(strcmp(c->name, p->capital) == 0 && (!p->pinned || (beside(c->at.x, p->pin.x) < .001f && beside(c->at.y, p->pin.y) < .001f)));
            }
            for (int32_t j = first; j < k; ++j) {
                const cg_city *o = cg_city_at(a, j);
                const bool twice = strcmp(o->name, c->name) == 0 || beside(o->at.x, c->at.x) + beside(o->at.y, c->at.y) < .1f;
                if (twice) printf("twice: %s, %s\n", o->name, c->name);
                CHECK(!twice);
            }
            /* Harbours may lie in the sea of these outlines, but never far out. */
            bool close = false;
            for (int32_t d = 0; d < 25 && !close; ++d) close = cg_pick(a, 0, (cg_point){c->at.x + .1f * (float)(d % 5 - 2), c->at.y + .1f * (float)(d / 5 - 2)}) == i;
            if (!close) { ++away; printf("not in %s: %s\n", p->name, c->name); }
        }
        CHECK(capitals <= 1);
        if (p->eligible && p->pinned && p->capital[0] && !capitals) { printf("no capital: %s\n", p->name); CHECK(false); }
    }
    printf("%d cities, at most %d in a country\n", total, most);
    CHECK(total == cg_city_count(a) && total > 500 && total < 800 && away <= 3 && !cg_city_at(a, total) && !cg_city_at(a, -1));
    int32_t none;
    CHECK(cg_cities_of(a, -1, &none) == 0 && none == 0 && cg_cities_of(a, world->count, &none) == 0 && none == 0);
    /* Found by name */
    const struct { const char *words, *name, *home; } asked[] = {{"Milan", "Milan", "Italy"}, {"new york", "New York", "United States of America"},
        {"Valencia Venezuela", "Valencia", "Venezuela"}, {"valencia spain", "Valencia", "Spain"}, {"Zurich", "Z\xC3\xBCrich", "Switzerland"},
        {"sao paulo", "S\xC3\xA3o Paulo", "Brazil"}};
    for (size_t i = 0; i < sizeof asked / sizeof *asked; ++i) {
        cg_match m[8];
        const int32_t n = cg_search(a, asked[i].words, m, 8);
        bool there = false;
        for (int32_t k = 0; k < n; ++k) {
            const cg_city *c = m[k].city ? cg_city_at(a, m[k].index) : NULL;
            there = there || (c && strcmp(c->name, asked[i].name) == 0 && strcmp(cg_place_at(a, c->home)->name, asked[i].home) == 0);
        }
        if (!there) printf("not found: %s\n", asked[i].words);
        CHECK(there);
    }
    /* Capitals that the original has wrong */
    const struct { const char *country, *capital; } right[] = {{"Andorra", "Andorra la Vella"}, {"Benin", "Porto-Novo"}, {"Burundi", "Gitega"},
        {"Denmark", "Copenhagen"}, {"Equatorial Guinea", "Ciudad de la Paz"}, {"Ivory Coast", "Yamoussoukro"}, {"Kazakhstan", "Astana"},
        {"South Africa", "Pretoria"}, {"United Republic of Tanzania", "Dodoma"}};
    for (size_t i = 0; i < sizeof right / sizeof *right; ++i) {
        const cg_place *p = cg_place_at(a, named(a, 0, right[i].country));
        CHECK(p && strcmp(p->capital, right[i].capital) == 0 && cg_pick(a, 0, p->pin) == named(a, 0, right[i].country));
    }
    /* What Enter opens */
    const struct { const char *words; bool city; const char *name; } first[] = {{"milan", true, "Milan"}, {"paris", true, "Paris"}, {"luxembourg", false, "Luxembourg"},
        {"singapore", false, "Singapore"}, {"italy", false, "Italy"}, {"lombardy", false, "Lombardy"}, {"mexico", false, "Mexico"}, {"mexico city", true, "Mexico City"}};
    for (size_t i = 0; i < sizeof first / sizeof *first; ++i) {
        cg_match m;
        const bool good = cg_search(a, first[i].words, &m, 1) == 1 && m.city == first[i].city
            && strcmp(m.city ? cg_city_at(a, m.index)->name : cg_place_at(a, m.index)->name, first[i].name) == 0;
        if (!good) printf("does not come first: %s\n", first[i].words);
        CHECK(good);
    }
}

static void test_names(const cg_atlas *a) {
    int32_t out[700], n, own;
    cg_chart *c = cg_chart_create();
    const int32_t lux = named(a, 0, "Luxembourg"), france = named(a, 0, "France"), us = named(a, 0, "United States of America");
    CHECK(c && cg_chart_cities(c, a, 0, -1, 1, out, 700) == 0 && cg_chart_resize(c, 1016, 712) == CG_OK);
    CHECK(cg_chart_cities(c, a, 0, -1, 1, NULL, 9) == cg_chart_cities(c, a, 0, -1, 1, out, 700));
    cg_chart_fit(c, &cg_place_at(a, lux)->rings[cg_place_at(a, lux)->focus], 1.5f);
    n = cg_chart_cities(c, a, 0, lux, 1, out, 700);
    cg_cities_of(a, lux, &own);
    CHECK(own == 2 && n >= 2 && n <= 6 && cg_city_at(a, out[0])->home == lux && cg_city_at(a, out[1])->home == lux);
    /* However close, there are never more. */
    cg_chart_view(c, cg_place_at(a, lux)->pin, 4000);
    n = cg_chart_cities(c, a, 0, lux, 1, out, 700);
    CHECK(n == 1 && cg_city_at(a, out[0])->capital);
    /* With France in front, its neighbours show their capitals before anything else. */
    cg_chart_fit(c, &cg_place_at(a, france)->rings[cg_place_at(a, france)->focus], 1.5f);
    n = cg_chart_cities(c, a, 0, france, 1, out, 700);
    bool others = false, ordered = true;
    for (int32_t i = 0; i < n; ++i) {
        const cg_city *t = cg_city_at(a, out[i]);
        if (i < 5) ordered = ordered && t->home == france;
        else if (!t->capital) others = true;
        else ordered = ordered && !others;
    }
    CHECK(n > 5 && n < 40 && ordered);
    /* With the divisions open: that country alone */
    const int32_t states = cg_layer_of(a, "United States of America");
    cg_chart_view(c, (cg_point){-98, 40}, 4);
    n = cg_chart_cities(c, a, states, -1, 1, out, 700);
    cg_cities_of(a, us, &own);
    bool all = n == own;
    for (int32_t i = 0; i < n; ++i) all = all && cg_city_at(a, out[i])->home == us;
    CHECK(states > 0 && all);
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
    static const char *const names[] = {"atlas.bin", "physical.bin", "cities.tsv"};
    char *data[3], message[200];
    size_t size[3];
    for (int i = 0; i < 3; ++i) { data[i] = whole(atlas, names[i], &size[i]); }
    /* A small atlas: the world alone, its cities */
    const int32_t one = 1;
    memcpy(data[0] + 4, &one, 4);
    for (int i = 0; i < 3; ++i) save(scratch, names[i], data[i], size[i]);
    cg_atlas *a = NULL;
    CHECK(cg_atlas_open(scratch, &a, message, sizeof message) == CG_OK && cg_layer_count(a) == 1);
    cg_atlas_close(a);
    CHECK(cg_atlas_open("no such folder", &a, message, sizeof message) == CG_ERR_IO && !a && message[0]);
    CHECK(cg_atlas_open(NULL, &a, NULL, 0) == CG_ERR_ARGUMENT);
    int refused = 0, rounds = 0;
    srand(5);
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 16; ++k, ++rounds) {
            char *copy = malloc(size[i] + 1);
            if (!copy) exit(2);
            memcpy(copy, data[i], size[i]);
            size_t n = size[i];
            if (k < 4) n = (size_t)((double)rand() / RAND_MAX * (double)(k < 2 ? 200 : n));
            else for (int m = 0; m < 1 << (k % 8); ++m) copy[(size_t)((double)rand() / (RAND_MAX + 1.0) * (double)(k % 2 ? n : 4000))] = (char)rand();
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
    CHECK(refused >= 12 && refused < rounds);
    for (int i = 0; i < 3; ++i) free(data[i]);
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
    test_cities(a);
    test_names(a);
    cg_atlas_close(a);
    test_damage(argv[1], argv[3]);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
