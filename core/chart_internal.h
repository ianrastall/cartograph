#ifndef CG_CHART_INTERNAL_H
#define CG_CHART_INTERNAL_H
#include "atlas_internal.h"
#include "streets_internal.h"

typedef struct row { float *x; int32_t count, room; } row;

/* Where a line may show once the shores are detailed. "Known" is what the tiles cover. */
typedef enum cg_rule {
    CG_ANYWHERE,
    CG_BORDER,                                       /* of places: where known, only between two of them */
    CG_BORDER_BEHIND,                                /* the same, but not on the layer in front */
    CG_COAST,                                        /* in `clip` and beside land; with `around`, only beside that place */
    CG_FINE_BORDER,                                  /* in `clip`, between two places */
    CG_COARSE_RIVER,                                 /* where nothing is known */
    CG_FINE_RIVER                                    /* in `clip`, and not on water */
} cg_rule;
enum { KNOWN = 1, OCEAN = 2, WATER = 4, FOUND = 8, SEA = 16, BORDER = 32, SPARE = 64 };      /* found: land that the outlines miss; sea: in the same tile;
                                                        spare: of the country in front, but in none of its divisions */

typedef struct box { int32_t left, top, right, bottom; } box;       /* right and bottom are outside */

struct pieces;                                       /* see borders.c */
typedef struct seam { int32_t at; uint16_t here, left, above; } seam;      /* a pixel, and labels, 0 if not found */

struct cg_chart {
    int32_t w, h;
    cg_point center;
    float zoom, scale, vertical;
    uint32_t *pixels;
    row *rows;                                       /* where outlines cross each row */
    int32_t low, high;                               /* rows in use */
    bool failed;
    uint8_t *glow, *brush;
    int32_t *lit, lit_count, radius;
    float brush_ui;
    bool peaked;
    /* For detailed shores */
    uint16_t *labels;                                /* of each pixel: 1 + the place there, or 0 */
    uint8_t *wet;
    bool labelled;                                   /* labels fit the picture and the view */
    uint32_t *paint;                                 /* the color of each label */
    int32_t around;                                  /* a label, or 0 */
    int32_t front_first, front_end;                  /* labels of the layer in front */
    box clip;
    struct cg_chart *wide;                           /* the land around the view, cut into pieces by the borders of the tiles */
    struct pieces *wide_pieces;
    const cg_atlas *wide_atlas;
    int64_t wide_number;                             /* of the streets it was made from, or 0 */
    int32_t wide_layer;
    bool sorted;                                     /* the borders of the tiles count in this picture */
    seam *seams;                                     /* borders in land that was found */
    int32_t seam_count, seam_room;
};

static inline float least(float a, float b) { return a < b ? a : b; }
static inline float most(float a, float b) { return a > b ? a : b; }
static inline int32_t least_int(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t most_int(int32_t a, int32_t b) { return a > b ? a : b; }

bool     cg_visible(const cg_chart *c, const cg_path *r);
uint32_t cg_mix(uint32_t a, uint32_t b, float k);
void     cg_stroke(cg_chart *c, cg_point p, cg_point q, uint32_t color, float opacity, bool glowing, cg_rule rule);
void     cg_draw_path(cg_chart *c, const cg_path *r, uint32_t color, float opacity, bool glowing, cg_rule rule);
void     cg_outline(cg_chart *c, const cg_path *r);   /* collects crossings in the rows from low to high */
void     cg_sort_row(row *r);
uint32_t cg_land_color(const cg_chart *c, const cg_scene *s, int32_t place, bool dim, int32_t *turn);

/* Finds whose outline is nearest. */
typedef struct stretch { float left, bottom, right, top; const cg_path *ring; int32_t from; uint16_t label; } stretch;
typedef struct finder {
    double x, y, squeeze;                            /* the middle of the view; degrees north against degrees east */
    stretch *near;           int32_t count, room;    /* all that can be nearest to anything in view */
    uint16_t *corners;       int32_t columns, rows, first_column, first_row;       /* of squares on earth; 0: not asked yet */
    float *distances;                                /* of the corners, in degrees */
    double size;
    int32_t last;                                    /* the stretch that was nearest before */
    bool failed;
} finder;
finder   cg_find_start(const cg_chart *c, const cg_atlas *a, int32_t layer, int32_t parent);
uint16_t cg_find_owner(finder *f, cg_point at, bool sea);
uint16_t cg_find_allowed(finder *f, cg_point at, bool (*allowed)(void *, uint16_t), void *with);     /* 0: none is near */
void     cg_find_end(finder *f);

/* borders.c: gives land to the right side of the borders in the tiles. Labels, and what is sea, must be there. */
void cg_sort_land(cg_chart *c, const cg_atlas *a, const cg_scene *s, int32_t parent);
void cg_forget_wide(cg_chart *c);

/* ground.c */
bool cg_prepare_ground(cg_chart *c, const cg_atlas *a);
void cg_mark_wet(cg_chart *c, const cg_streets *s);
void cg_clear_spare(cg_chart *c, int32_t parent);
void cg_label_places(cg_chart *c, const cg_atlas *a, int32_t layer, const cg_scene *s);              /* `s` NULL: no colors */
void cg_draw_limits(cg_chart *c, const cg_streets *s, uint32_t color, float opacity, bool glowing);  /* borders of the tiles */
bool cg_allowed(const cg_chart *c, cg_rule rule, bool flat, int32_t along, int32_t across);
bool cg_draw_ground(cg_chart *c, const cg_atlas *a, const cg_scene *s);      /* false without memory: nothing was drawn */
void cg_draw_found(cg_chart *c, uint32_t color, float opacity, bool glowing);    /* the seams */
void cg_draw_shores(cg_chart *c, const cg_streets *s, uint32_t color, float opacity, bool glowing);
#endif
