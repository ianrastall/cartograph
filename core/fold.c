#include "cartograph.h"
#include "fold_table.inc"

/* The next character, or 0xFFFD for bytes that are not UTF-8. */
static uint32_t next_char(const unsigned char **p) {
    const unsigned char *s = *p;
    uint32_t c = *s++;
    int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
    if (more > 0) c &= 0x3Fu >> more;
    for (int i = 0; i < more; ++i, ++s) {
        if ((*s & 0xC0) != 0x80) { more = -1; break; }
        c = c << 6 | (*s & 0x3Fu);
    }
    *p = s;
    return more < 0 ? 0xFFFD : c;
}

static void put(uint32_t c, char *out, size_t size, size_t *n) {
    char b[3];
    size_t k = 0;
    if (c < 0x80) b[k++] = (char)c;
    else if (c < 0x800) { b[k++] = (char)(0xC0 | c >> 6); b[k++] = (char)(0x80 | (c & 0x3F)); }
    else { b[k++] = (char)(0xE0 | c >> 12); b[k++] = (char)(0x80 | (c >> 6 & 0x3F)); b[k++] = (char)(0x80 | (c & 0x3F)); }
    /* Never half a character */
    if (*n + k < size) for (size_t i = 0; i < k; ++i) out[*n + i] = b[i];
    else if (*n < size) out[*n] = 0;
    *n += k;
}

size_t cg_fold(const char *text, char *out, size_t size) {
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p;) {
        const uint32_t c = next_char(&p);
        if (c > 0xFFFF) continue;                    /* as the original, which looks at UTF-16 units */
        if (c >= 0xAC00 && c <= 0xD7A3) {            /* a Hangul syllable, as its letters */
            const uint32_t s = c - 0xAC00;
            put(0x1100 + s / 588, out, size, &n);
            put(0x1161 + s % 588 / 28, out, size, &n);
            if (s % 28) put(0x11A7 + s % 28, out, size, &n);
            continue;
        }
        const uint16_t d = fold_delta[fold_page[c >> 8]][c & 255];
        if (d == 0x8000) continue;
        if (d > 0x8000 && d < 0x9000) {
            for (const uint16_t *q = fold_sequence[d - 0x8001]; *q; ++q) put(*q, out, size, &n);
        } else {
            put((c + d) & 0xFFFF, out, size, &n);
        }
    }
    if (n < size) out[n] = 0;
    return n;
}
