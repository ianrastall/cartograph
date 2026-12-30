/* Questions to the atlas from the command line, and pictures of the map. */
#include "cartograph.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <shellapi.h>

static int usage(void) {
    puts("cartograph-cli --version\n"
         "cartograph-cli <atlas folder> search <words>\n"
         "cartograph-cli <atlas folder> at <longitude> <latitude>\n"
         "cartograph-cli <atlas folder> countries\n"
         "cartograph-cli <atlas folder> cities <country>\n"
         "cartograph-cli <atlas folder> draw <place> <width> <height> <file.bmp> [zoom]");
    return 2;
}

static void show(const cg_atlas *a, const cg_match *m) {
    if (m->city) {
        const cg_city *c = cg_city_at(a, m->index);
        printf("%s\t%s\t%s\t%.4f\t%.4f\n", c->name, c->region, cg_place_at(a, c->home)->name, c->at.x, c->at.y);
    } else {
        const cg_place *p = cg_place_at(a, m->index);
        printf("%s\t%s\t%s\n", p->name, p->layer ? p->country : p->continent, p->capital);
    }
}

static int draw(const cg_atlas *a, const char *name, int w, int h, const wchar_t *file, float zoom) {
    cg_match m;
    if (!cg_search(a, name, &m, 1)) { fprintf(stderr, "No such place.\n"); return 1; }
    const int32_t i = m.city ? cg_city_at(a, m.index)->home : m.index;
    const cg_place *p = cg_place_at(a, i);
    const cg_scene s = {p->layer, i, -1, true, 1};
    cg_chart *c = cg_chart_create();
    const uint32_t *pixels = NULL;
    if (c && cg_chart_resize(c, w, h) == CG_OK) {
        cg_chart_fit(c, &p->rings[p->focus], 1.5f);
        if (zoom > 0) cg_chart_view(c, cg_chart_center(c), zoom);
        pixels = cg_chart_draw(c, a, &s);
    }
    bool ok = false;
    if (pixels) {
        const DWORD bytes = (DWORD)w * (DWORD)h * 4;
        BITMAPFILEHEADER head = {0x4D42, sizeof head + sizeof(BITMAPINFOHEADER) + bytes, 0, 0, sizeof head + sizeof(BITMAPINFOHEADER)};
        BITMAPINFOHEADER info = {sizeof info, w, -h, 1, 32, BI_RGB, bytes, 0, 0, 0, 0};
        FILE *f = _wfopen(file, L"wb");
        if (f) {
            ok = fwrite(&head, sizeof head, 1, f) == 1 && fwrite(&info, sizeof info, 1, f) == 1 && fwrite(pixels, 1, bytes, f) == bytes;
            ok = fclose(f) == 0 && ok;
        }
    }
    cg_chart_destroy(c);
    if (!ok) fprintf(stderr, "The picture could not be made.\n");
    return ok ? 0 : 1;
}

int main(void) {
    int n = 0;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!wide) return 1;
    char *v[8] = {0};
    for (int i = 0; i < n && i < 8; ++i) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, NULL, 0, NULL, NULL);
        v[i] = malloc((size_t)size);
        if (!v[i]) return 1;
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, v[i], size, NULL, NULL);
    }
    SetConsoleOutputCP(CP_UTF8);
    if (n == 2 && strcmp(v[1], "--version") == 0) { puts(cg_version()); return 0; }
    if (n < 3 || n > 8) return usage();
    char message[200];
    cg_atlas *a = NULL;
    if (cg_atlas_open(v[1], &a, message, sizeof message) != CG_OK) { fprintf(stderr, "%s\n", message); return 1; }
    int result = 0;
    if (strcmp(v[2], "search") == 0 && n == 4) {
        cg_match m[20];
        const int32_t found = cg_search(a, v[3], m, 20);
        for (int32_t i = 0; i < found; ++i) show(a, &m[i]);
        result = found ? 0 : 1;
    } else if (strcmp(v[2], "countries") == 0 && n == 3) {
        for (int32_t i = 0; i < cg_layer_at(a, 0)->count; ++i) {
            const cg_place *p = cg_place_at(a, i);
            printf("%s\t%s\t%s\t%d\t%.4f\t%.4f\n", p->name, p->flag, p->capital, p->pinned, p->pin.x, p->pin.y);
        }
    } else if (strcmp(v[2], "cities") == 0 && n == 4) {
        int32_t i = 0, count;
        while (i < cg_layer_at(a, 0)->count && strcmp(cg_place_at(a, i)->name, v[3]) != 0) ++i;
        const int32_t first = cg_cities_of(a, i, &count);
        for (int32_t k = first; k < first + count; ++k) printf("%s%s\n", cg_city_at(a, k)->name, cg_city_at(a, k)->capital ? "\tcapital" : "");
        result = count ? 0 : 1;
    } else if (strcmp(v[2], "at") == 0 && n == 5) {
        const int32_t i = cg_pick(a, 0, (cg_point){strtof(v[3], NULL), strtof(v[4], NULL)});
        if (i >= 0) puts(cg_place_at(a, i)->name);
        result = i >= 0 ? 0 : 1;
    } else if (strcmp(v[2], "draw") == 0 && n >= 7) {
        result = draw(a, v[3], atoi(v[4]), atoi(v[5]), wide[6], n > 7 ? strtof(v[7], NULL) : 0);
    } else {
        result = usage();
    }
    cg_atlas_close(a);
    return result;
}
