#ifndef CG_STREETS_INTERNAL_H
#define CG_STREETS_INTERNAL_H
#include "cartograph.h"

/* Water and borders. A polygon is one or more rings, of which `last` ends it; inside an odd number of them is inside. */
typedef enum cg_shape_kind { CG_OCEAN, CG_WATER, CG_SHORE, CG_RIVER, CG_STREAM, CG_LIMIT } cg_shape_kind;    /* from the shore on lines; a limit is a border */
typedef struct cg_shape { cg_path line; cg_shape_kind kind; bool last; } cg_shape;

/* The streets and the water of one square of the map. Shared by the cache and by what was handed out; it never changes. */
typedef struct cg_tile {
    long volatile owners;
    int32_t column, row, across;
    cg_street *streets;   int32_t count;
    cg_shape *shapes;     int32_t shape_count;
    cg_point *points;     size_t point_count;
    char *text;
} cg_tile;

/* A vector tile, packed with gzip or not. `across` is how many tiles go around the world.
   `light`: only sea and borders. */
cg_status cg_tile_read(const unsigned char *data, size_t size, int32_t column, int32_t row, int32_t across, bool light, cg_tile **tile);
void      cg_tile_keep(cg_tile *t);
void      cg_tile_drop(cg_tile *t);                   /* NULL is fine */

/* Regions overlap. `twins`, if not NULL, marks the lines that an earlier tile of the same square has too:
   first the streets, then the shapes. */
typedef struct cg_part { cg_tile *tile; bool again; uint8_t *twins; } cg_part;
struct cg_streets {
    cg_part *parts;       int32_t tile_count, count;
    int64_t number;                                  /* no two that were read have the same */
    cg_streets *around;                              /* sea and borders of the view and what is around it, or NULL */
    cg_point north_west, south_east;                 /* what was asked for */
};

/* Unpacks a gzip file of one member, no larger than `limit`. Free the result with free(). */
cg_status cg_gunzip(const unsigned char *data, size_t size, size_t limit, unsigned char **out, size_t *length);

/* An MBTiles file. Nothing is ever written, not even a lock. */
typedef struct cg_package cg_package;
cg_package *cg_package_open(const char *file);
void        cg_package_close(cg_package *p);
/* `y` counts from the north. Size 0: there is none. The bytes last until the next call. */
cg_status   cg_package_tile(cg_package *p, int32_t zoom, int32_t x, int32_t y, const unsigned char **data, size_t *size);
#endif
