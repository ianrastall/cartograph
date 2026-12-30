/* Cartograph's atlas: places, localities, search and the map picture. C17, no GUI.
   Text is UTF-8. An atlas never changes once it is open, so threads may share it.
   A chart belongs to one thread at a time, and so do the maps with streets. */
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

typedef struct cg_town {
    const char *name, *country, *region, *code, *state_code, *zone, *year;
    cg_point at;
    int32_t rank, population;                                     /* 0: not known */
} cg_town;

typedef struct cg_road { cg_path line; int32_t rank; } cg_road;

typedef struct cg_atlas cg_atlas;
/* `message` receives a sentence about a failure. It may be NULL. */
cg_status cg_atlas_open(const char *folder, cg_atlas **atlas, char *message, size_t message_size);
void      cg_atlas_close(cg_atlas *atlas);

int32_t         cg_layer_count(const cg_atlas *a);
const cg_layer *cg_layer_at(const cg_atlas *a, int32_t i);
int32_t         cg_layer_of(const cg_atlas *a, const char *country);          /* -1: no divisions */
int32_t         cg_place_count(const cg_atlas *a);
const cg_place *cg_place_at(const cg_atlas *a, int32_t i);
int32_t         cg_town_count(const cg_atlas *a);       /* the major ones first, then the rest by degree square */
int32_t         cg_major_town_count(const cg_atlas *a);
int32_t         cg_locality_count(const cg_atlas *a);
const cg_town  *cg_town_at(const cg_atlas *a, int32_t i);
const char     *cg_town_fold(const cg_atlas *a, int32_t i);
int32_t         cg_river_count(const cg_atlas *a);
const cg_path  *cg_river_at(const cg_atlas *a, int32_t i);
int32_t         cg_lake_count(const cg_atlas *a);
const cg_path  *cg_lake_at(const cg_atlas *a, int32_t i);
int32_t         cg_road_count(const cg_atlas *a);
const cg_road  *cg_road_at(const cg_atlas *a, int32_t i);

int32_t cg_pick(const cg_atlas *a, int32_t layer, cg_point at);   /* the place there, or -1 */
int32_t cg_home_of(const cg_atlas *a, int32_t town);              /* the country to show with a town */

/* Letters and digits only, lower case, without accents. Returns the length it needs;
   the result is cut off, but always ended, if `size` is not more than that. */
size_t cg_fold(const char *text, char *out, size_t size);

typedef struct cg_match { int32_t score; bool town; int32_t index; } cg_match;
/* The best matches first. Returns how many, at most `limit`. */
int32_t cg_search(const cg_atlas *a, const char *query, cg_match *out, int32_t limit);

/* ---- Streets, shores, water and borders, from the regions installed by Offline Maps. Their files are only read. ---- */

typedef struct cg_street {
    cg_path line;
    int32_t rank;                                                 /* 0 motorways to 3 side streets */
    const char *name;                                             /* a line that only places this name, or NULL: one to be drawn */
} cg_street;
typedef struct cg_maps cg_maps;
typedef struct cg_streets cg_streets;                             /* water and borders too; never changes; any thread may use or close it */

/* `folder` holds the installed regions. `atlas` says where on earth each one is. */
cg_status cg_maps_open(const char *atlas, const char *folder, cg_maps **maps);
void      cg_maps_close(cg_maps *m);
/* The streets for a view, in a detail that suits it. `stop` may be NULL; it is asked before each square of the map,
   and ends the search with CG_STOPPED. After any other failure `streets` holds what could be read. */
cg_status cg_maps_streets(cg_maps *m, cg_point north_west, cg_point south_east, bool (*stop)(void *), void *with, cg_streets **streets);
/* The same with exact borders, for which it looks around the view. `s` stays as it is. */
cg_status cg_maps_borders(cg_maps *m, const cg_streets *s, bool (*stop)(void *), void *with, cg_streets **streets);
void      cg_streets_close(cg_streets *s);
int32_t   cg_streets_count(const cg_streets *s);
int32_t   cg_streets_parts(const cg_streets *s);
const cg_street *cg_streets_part(const cg_streets *s, int32_t part, int32_t *count);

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

/* The towns to name at this zoom, in the order they should get their place. Returns how many there are;
   no more than `limit` are written. */
int32_t cg_chart_towns(const cg_chart *c, const cg_atlas *a, int32_t *out, int32_t limit);

/* The names of streets that fit this zoom, and where on screen, in the order they should get their place */
typedef struct cg_street_name { cg_point at; const char *text; } cg_street_name;
int32_t cg_chart_street_names(const cg_chart *c, const cg_streets *s, float ui, cg_street_name *out, int32_t limit);

typedef struct cg_scene {
    int32_t layer, selected, wrong;                               /* -1: none */
    bool water, roads;
    float ui;                                                     /* size of the interface: 1 at 96 dpi */
    const cg_streets *streets;                                    /* or NULL */
    bool detailed;                                                /* shores, water and borders from there too, not the coarse ones */
} cg_scene;
/* The place on screen, or -1. Along detailed shores it is what the last picture shows, until the view changes. */
int32_t cg_chart_pick(const cg_chart *c, const cg_atlas *a, int32_t layer, cg_point screen);
/* 0xffRRGGBB, rows from the top, valid until the next draw or resize. NULL without memory. */
const uint32_t *cg_chart_draw(cg_chart *c, const cg_atlas *a, const cg_scene *scene);

#ifdef __cplusplus
}
#endif
#endif
