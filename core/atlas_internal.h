#ifndef CG_ATLAS_INTERNAL_H
#define CG_ATLAS_INTERNAL_H
#include "cartograph.h"

typedef struct cg_block { struct cg_block *next; size_t used, size; } cg_block;

/* A town as it is searched */
typedef struct town_folds { const char *name, *country, *region, *code, *state_code; } town_folds;

struct cg_atlas {
    cg_block *memory;
    cg_layer *layers;     int32_t layer_count;
    cg_place *places;     int32_t place_count, place_room;
    const char **place_folds;                        /* name and capital of each */
    cg_town  *towns;      int32_t town_count, major_count, locality_count;
    town_folds *folds;
    int32_t  *cell_ends;                             /* where the minor towns of each degree square end */
    int32_t  *order;      int32_t order_count;       /* towns in the order the search looks at them */
    cg_path  *rivers;     int32_t river_count;
    cg_path  *lakes;      int32_t lake_count;
    cg_road  *roads;      int32_t road_count;
};

/* Degree squares: 400 to a row, from 180° W, 90° S */
enum { CG_CELL_ROW = 400, CG_CELLS = 181 * CG_CELL_ROW };

/* The whole file, or NULL. Free it with free(). */
unsigned char *cg_read_file(const char *folder, const char *name, size_t *size);
#endif
