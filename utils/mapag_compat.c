/* Minimal MapAg implementation for the LUI/toolkit build.
 * Keys and values are opaque char* pointers (often integer quarks cast to
 * char*), so simple pointer equality is sufficient.
 */
#include "MapAg.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    char *a, *b, *c;
    char *data;
} MapAgEntry;

struct _MapAgRec {
    MapAgEntry *entries;
    int count;
    int cap;
};

MapAg MapAg_New(void)
{
    return (MapAg)calloc(1, sizeof(struct _MapAgRec));
}

void MapAg_DoFree(MapAg ag)
{
    if (!ag) return;
    free(ag->entries);
    free(ag);
}

static int same_key(const MapAgEntry *e, char *a, char *b, char *c)
{
    return e->a == a && e->b == b && e->c == c;
}

void MapAg_DoDefine(MapAg ag, char *a, char *b, char *c, char *data)
{
    int i;
    if (!ag) return;
    for (i = 0; i < ag->count; i++) {
        if (same_key(&ag->entries[i], a, b, c)) {
            ag->entries[i].data = data;
            return;
        }
    }
    if (ag->count == ag->cap) {
        int cap = ag->cap ? ag->cap * 2 : 16;
        MapAgEntry *p = (MapAgEntry *)realloc(ag->entries,
                                             (size_t)cap * sizeof(*p));
        if (!p) return;
        ag->entries = p;
        ag->cap = cap;
    }
    ag->entries[ag->count].a = a;
    ag->entries[ag->count].b = b;
    ag->entries[ag->count].c = c;
    ag->entries[ag->count].data = data;
    ag->count++;
}

char *MapAg_DoFind(MapAg ag, char *a, char *b, char *c)
{
    int i;
    if (!ag) return NULL;
    for (i = 0; i < ag->count; i++) {
        if (same_key(&ag->entries[i], a, b, c))
            return ag->entries[i].data;
    }
    return NULL;
}

void MapAg_DoForget(MapAg ag, char *a, char *b, char *c)
{
    int i;
    if (!ag) return;
    for (i = 0; i < ag->count; i++) {
        if (same_key(&ag->entries[i], a, b, c)) {
            ag->entries[i] = ag->entries[ag->count - 1];
            ag->count--;
            return;
        }
    }
}

void MapAg_DoPurge(MapAg ag, char *data)
{
    int i = 0;
    if (!ag) return;
    while (i < ag->count) {
        if (ag->entries[i].data == data) {
            ag->entries[i] = ag->entries[ag->count - 1];
            ag->count--;
        } else {
            i++;
        }
    }
}

void MapAg_AssertLooksOk(MapAg ag, char *file, int line)
{
    (void)ag; (void)file; (void)line;
}
