/* The only part of the core that knows the operating system: file names in UTF-8. */
#include "atlas_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

unsigned char *cg_read_file(const char *folder, const char *name, size_t *size) {
    const size_t length = strlen(folder) + strlen(name) + 2;
    char *path = malloc(length);
    if (!path) return NULL;
    snprintf(path, length, "%s/%s", folder, name);
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide = n > 0 ? malloc((size_t)n * sizeof *wide) : NULL;
    unsigned char *data = NULL;
    if (wide && MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, n) > 0) {
        HANDLE h = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        LARGE_INTEGER bytes;
        if (h != INVALID_HANDLE_VALUE) {
            if (GetFileSizeEx(h, &bytes) && bytes.QuadPart <= 0x10000000 && (data = malloc((size_t)bytes.QuadPart + 1)) != NULL) {
                DWORD got = 0;
                if (ReadFile(h, data, (DWORD)bytes.QuadPart, &got, NULL) && got == (DWORD)bytes.QuadPart) {
                    data[got] = 0;
                    *size = got;
                } else {
                    free(data);
                    data = NULL;
                }
            }
            CloseHandle(h);
        }
    }
    free(wide);
    free(path);
    return data;
}
