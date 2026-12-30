/* Cartograph's atlas: places, cities, search and the map picture. C17, no GUI.
   Text is UTF-8. An atlas never changes once it is open, so threads may share it.
   A chart belongs to one thread at a time. */
#ifndef CARTOGRAPH_H
#define CARTOGRAPH_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum cg_status { CG_OK, CG_ERR_IO, CG_ERR_FORMAT, CG_ERR_MEMORY, CG_ERR_ARGUMENT, CG_STOPPED } cg_status;
const char *cg_version(void);

typedef struct cg_point { float x, y; } cg_point;                 /* longitude, latitude */
typedef struct cg_path {
    const cg_point *points;
    int32_t count;                                                /* at least one */
    float left, bottom, right, top;
} cg_path;

typedef struct cg_place {
    const char *name, *continent, *country, *capital, *flag, *summary, *details;
    cg_point pin;                                                 /* of the capital, if pinned */
    bool pinned, eligible;                                        /* eligible: may be asked in a round */
    int32_t layer;
    int32_t ring_count, neighbour_count, focus;                   /* focus: the ring to zoom to */
    const cg_path *rings;                                         /* inside an odd number of them is inside */
    const int32_t *neighbours;                                    /* places that share a border, ascending */
} cg_place;

/* Layer 0 is the world. Each other one holds the divisions of a country. */
typedef struct cg_layer { const char *country; int32_t first, count; } cg_layer;

/* The capital and the biggest cities of a country */
typedef struct cg_city {
    const char *name, *region, *zone;                             /* region and zone may be empty */
    cg_point at;
    int32_t home;                                                 /* the country */
    bool capital;
} cg_city;

typedef struct cg_atlas cg_atlas;
/* `message` receives a sentence about a failure. It may be NULL. */
cg_status cg_atlas_open(const char *folder, cg_atlas **atlas, char *message, size_t message_size);
void      cg_atlas_close(cg_atlas *atlas);

int32_t         cg_layer_count(const cg_atlas *a);
const cg_layer *cg_layer_at(const cg_atlas *a, int32_t i);
int32_t         cg_layer_of(const cg_atlas *a, const char *country);          /* -1: no divisions */
int32_t         cg_place_count(const cg_atlas *a);
const cg_place *cg_place_at(const cg_atlas *a, int32_t i);
int32_t         cg_city_count(const cg_atlas *a);
const cg_city  *cg_city_at(const cg_atlas *a, int32_t i);
int32_t         cg_cities_of(const cg_atlas *a, int32_t country, int32_t *count);    /* the first; the biggest come first */
int32_t         cg_river_count(const cg_atlas *a);
const cg_path  *cg_river_at(const cg_atlas *a, int32_t i);
int32_t         cg_lake_count(const cg_atlas *a);
const cg_path  *cg_lake_at(const cg_atlas *a, int32_t i);

int32_t cg_pick(const cg_atlas *a, int32_t layer, cg_point at);   /* the place there, or -1 */

/* Letters and digits only, lower case, without accents. Returns the length it needs;
   the result is cut off, but always ended, if `size` is not more than that. */
size_t cg_fold(const char *text, char *out, size_t size);

typedef struct cg_match { int32_t score; bool city; int32_t index; } cg_match;
/* The best matches first. Returns how many, at most `limit`. */
int32_t cg_search(const cg_atlas *a, const char *query, cg_match *out, int32_t limit);

/* ---- The map picture: north up, equirectangular ---- */

typedef struct cg_chart cg_chart;
cg_chart *cg_chart_create(void);
void      cg_chart_destroy(cg_chart *c);
cg_status cg_chart_resize(cg_chart *c, int32_t width, int32_t height);
void      cg_chart_view(cg_chart *c, cg_point center, float zoom);
void      cg_chart_fit(cg_chart *c, const cg_path *area, float padding);
void      cg_chart_magnify(cg_chart *c, float factor, float x, float y);      /* around a point on screen */
cg_point  cg_chart_center(const cg_chart *c);
float     cg_chart_zoom(const cg_chart *c);
float     cg_chart_scale(const cg_chart *c);                                  /* pixels per degree of longitude */
cg_point  cg_chart_screen(const cg_chart *c, cg_point geo);
cg_point  cg_chart_geo(const cg_chart *c, cg_point screen);

/* The cities to name in this view, in the order they should get their place. Returns how many there are; no more than
   `limit` are written. `ui` is the size of the interface: 1 at 96 dpi. */
int32_t cg_chart_cities(const cg_chart *c, const cg_atlas *a, int32_t layer, int32_t selected, float ui, int32_t *out, int32_t limit);

typedef struct cg_scene {
    int32_t layer, selected, wrong;                               /* -1: none */
    bool water;
    float ui;
} cg_scene;
/* 0xffRRGGBB, rows from the top, valid until the next draw or resize. NULL without memory. */
const uint32_t *cg_chart_draw(cg_chart *c, const cg_atlas *a, const cg_scene *scene);

#ifdef __cplusplus
}
#endif
#endif
