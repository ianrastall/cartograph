#ifndef CG_ATLAS_INTERNAL_H
#define CG_ATLAS_INTERNAL_H
#include "cartograph.h"

typedef struct cg_block { struct cg_block *next; size_t used, size; } cg_block;

/* A city as it is searched */
typedef struct city_folds { const char *name, *region, *country; } city_folds;

struct cg_atlas {
    cg_block *memory;
    cg_layer *layers;     int32_t layer_count;
    cg_place *places;     int32_t place_count, place_room;
    const char **place_folds;                        /* name and capital of each */
    cg_city  *cities;     int32_t city_count;        /* those of a country are together */
    city_folds *folds;
    int32_t  *first_cities;                          /* of each country, and the end */
    cg_path  *rivers;     int32_t river_count;
    cg_path  *lakes;      int32_t lake_count;
};

/* The whole file, or NULL. Free it with free(). */
unsigned char *cg_read_file(const char *folder, const char *name, size_t *size);
#endif
