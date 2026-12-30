#include "atlas_internal.h"
#include <stdlib.h>
#include <string.h>

static bool starts_with(const char *s, const char *with, size_t n) { return strncmp(s, with, n) == 0; }

static int32_t place_score(const char *fold, const char *key, size_t n) {
    return strcmp(fold, key) == 0 ? 0 : starts_with(fold, key, n) ? 2 : strstr(fold, key) ? 6 : 100;
}

/* `rest` is what follows the town's name: does it say where the town is? */
static bool qualifies(const town_folds *t, const char *rest) {
    const size_t n = strlen(rest), r = strlen(t->region);
    if (starts_with(t->region, rest, n) || starts_with(t->country, rest, n) || strcmp(t->code, rest) == 0 || strcmp(t->state_code, rest) == 0) return true;
    return n > r && memcmp(t->region, rest, r) == 0 && starts_with(t->country, rest + r, n - r);
}

/* Where a mark comes in the order of names: after a space and before digits and letters. 0: it does not count. */
static int32_t mark_order(const char *s, size_t n) {
    static const char *const marks[] = {" ", "_", "-", "\xE2\x80\x93", "\xE2\x80\x94", ",", ";", ":", "!", "?", ".", "\xC2\xB7", "'", "\xE2\x80\x98",
        "\xE2\x80\x99", "\"", "\xE2\x80\x9C", "\xE2\x80\x9D", "(", ")", "[", "]", "/", "&", "`"};
    enum { COUNT = sizeof marks / sizeof *marks };
    for (int32_t i = 0; i < COUNT; ++i) if (strlen(marks[i]) == n && memcmp(marks[i], s, n) == 0) return 1 + i;
    const unsigned char c = (unsigned char)s[0], d = n > 1 ? (unsigned char)s[1] : 0;
    return c == 0xCC || (c == 0xCD && d < 0xB0) ? 0 : 1 + COUNT;       /* a separate accent, or some other mark */
}

/* Takes the next character that counts apart: a mark, or letters as they are searched. */
static bool next_part(const char **p, char part[40]) {
    while (**p) {
        char one[8];
        size_t n = 0;
        do one[n++] = *(*p)++; while ((**p & 0xC0) == 0x80 && n < 7);
        one[n] = 0;
        if (cg_fold(one, part, 40)) return true;
        const int32_t mark = mark_order(one, n);
        if (mark) { part[0] = (char)mark; part[1] = 0; return true; }
    }
    part[0] = 0;
    return false;
}

/* As in an index: accents and capitals only count between names that are otherwise the same. */
static int compare_names(const char *a, const char *b) {
    const char *p = a, *q = b;
    char x[40], y[40];
    for (;;) {
        const bool more = next_part(&p, x), also = next_part(&q, y);
        const int c = strcmp(x, y);
        if (c) return c;
        if (!more && !also) return strcmp(a, b);
    }
}

enum { MOST = 64 };
typedef struct candidate { cg_match match; const char *name; } candidate;
typedef struct ranking { candidate best[MOST]; int32_t count, limit; } ranking;

/* Of two that are equal, the first one stays first. */
static void offer(ranking *r, cg_match match, const char *name) {
    int32_t i = r->count;
    while (i > 0 && (match.score < r->best[i - 1].match.score ||
                     (match.score == r->best[i - 1].match.score && compare_names(name, r->best[i - 1].name) < 0))) --i;
    if (i >= r->limit) return;
    if (r->count < r->limit) ++r->count;
    memmove(&r->best[i + 1], &r->best[i], (size_t)(r->count - 1 - i) * sizeof *r->best);
    r->best[i] = (candidate){match, name};
}

int32_t cg_search(const cg_atlas *a, const char *query, cg_match *out, int32_t limit) {
    if (limit > MOST) limit = MOST;
    if (!a || !query || !out || limit <= 0) return 0;
    const size_t n = cg_fold(query, NULL, 0);
    char small[256], *key = n < sizeof small ? small : malloc(n + 1);
    if (!key) return 0;
    cg_fold(query, key, n + 1);

    ranking r = {.limit = limit};
    for (int32_t i = 0; i < a->place_count; ++i) {
        const int32_t s = place_score(a->place_folds[2 * i], key, n), t = place_score(a->place_folds[2 * i + 1], key, n);
        const int32_t score = s < t ? s : t;
        if (score < 100) offer(&r, (cg_match){score + (a->places[i].layer > 0), false, i}, a->places[i].name);
    }

    /* A name of one letter would match far too much. */
    size_t letters = 0;
    for (const char *p = key; *p; ++p) letters += (*p & 0xC0) != 0x80;
    int32_t *seen = NULL, seen_count = 0, seen_room = 0, partial = 0;
    for (int32_t k = 0; letters >= 2 && k < a->order_count; ++k) {
        const int32_t i = a->order[k];
        const town_folds *f = &a->folds[i];
        if (f->name[0] != key[0]) continue;
        size_t m = 0;                                /* how far they agree */
        while (key[m] && f->name[m] == key[m]) ++m;
        const bool exact = !key[m] && !f->name[m];
        const bool qualified = !exact && !f->name[m] && qualifies(f, key + m);
        if (!exact && !qualified) {
            if (partial >= 24 || key[m]) continue;
            ++partial;
        }
        const cg_town *t = &a->towns[i];
        if (t->country[0]) {                         /* one of each name and area */
            bool again = false;
            for (int32_t s = 0; s < seen_count && !again; ++s) {
                const cg_town *o = &a->towns[seen[s]];
                again = o->region == t->region && o->country == t->country && strcmp(o->name, t->name) == 0;
            }
            if (again) continue;
            if (seen_count == seen_room) {
                int32_t *bigger = realloc(seen, (size_t)(seen_room + 256) * sizeof *seen);
                if (!bigger) break;
                seen = bigger;
                seen_room += 256;
            }
            seen[seen_count++] = i;
        }
        offer(&r, (cg_match){qualified ? -1 : exact ? 1 : 5, true, i}, t->name);
    }
    free(seen);
    if (key != small) free(key);
    for (int32_t i = 0; i < r.count; ++i) out[i] = r.best[i].match;
    return r.count;
}
