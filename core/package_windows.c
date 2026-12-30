/* Reads MBTiles with the SQLite that is part of Windows. "immutable" keeps it from locking or repairing anything. */
#include "streets_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsqlite/winsqlite3.h>

struct cg_package { sqlite3 *db; sqlite3_stmt *find; };

cg_package *cg_package_open(const char *file) {
    const size_t n = strlen(file);
    char *address = malloc(n * 3 + 40);
    cg_package *p = calloc(1, sizeof *p);
    bool ok = false;
    if (address && p) {
        char *to = address + sprintf(address, file[0] && file[1] == ':' ? "file:///" : "file:");
        for (const char *c = file; *c; ++c) {
            if (*c == '\\') *to++ = '/';
            else if ((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || strchr("/:-_.", *c)) *to++ = *c;
            else to += sprintf(to, "%%%02X", (unsigned char)*c);
        }
        strcpy(to, "?immutable=1");
        ok = sqlite3_open_v2(address, &p->db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_NOMUTEX, NULL) == SQLITE_OK &&
             sqlite3_prepare_v2(p->db, "SELECT tile_data FROM tiles WHERE zoom_level=? AND tile_column=? AND tile_row=? LIMIT 1", -1, &p->find, NULL) == SQLITE_OK;
    }
    free(address);
    if (ok) return p;
    cg_package_close(p);
    return NULL;
}
void cg_package_close(cg_package *p) {
    if (!p) return;
    sqlite3_finalize(p->find);
    sqlite3_close(p->db);
    free(p);
}
cg_status cg_package_tile(cg_package *p, int32_t zoom, int32_t x, int32_t y, const unsigned char **data, size_t *size) {
    *data = NULL;
    *size = 0;
    sqlite3_reset(p->find);
    sqlite3_bind_int(p->find, 1, zoom);
    sqlite3_bind_int(p->find, 2, x);
    sqlite3_bind_int(p->find, 3, (1 << zoom) - 1 - y);
    const int got = sqlite3_step(p->find);
    if (got == SQLITE_DONE) return CG_OK;
    if (got != SQLITE_ROW) return CG_ERR_IO;
    const void *blob = sqlite3_column_blob(p->find, 0);
    const int n = sqlite3_column_bytes(p->find, 0);
    if (n > 16 << 20) return CG_ERR_FORMAT;
    if (blob && n >= 2) { *data = blob; *size = (size_t)n; }
    return CG_OK;
}
