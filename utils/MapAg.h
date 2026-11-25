/* Minimal MapAg compatibility header for the LUI/toolkit build.
 * The full Wcl MapAg implementation is only needed by legacy .ad apps.
 */
#ifndef _MapAg_h_
#define _MapAg_h_

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _MapAgRec *MapAg;

MapAg MapAg_New(void);
void MapAg_DoFree(MapAg);
void MapAg_DoDefine(MapAg, char *a, char *b, char *c, char *data);
char *MapAg_DoFind(MapAg, char *a, char *b, char *c);
void MapAg_DoForget(MapAg, char *a, char *b, char *c);
void MapAg_DoPurge(MapAg, char *data);
void MapAg_AssertLooksOk(MapAg, char *file, int line);

#define MapAg_Define(ag,a,b,c,d) \
    (MapAg_DoDefine((ag),(char*)(a),(char*)(b),(char*)(c),(char*)(d)))
#define MapAg_Find(ag,a,b,c) \
    (MapAg_DoFind((ag),(char*)(a),(char*)(b),(char*)(c)))
#define MapAg_Forget(ag,a,b,c) \
    (MapAg_DoForget((ag),(char*)(a),(char*)(b),(char*)(c)))
#define MapAg_Purge(ag,data) \
    (MapAg_DoPurge((ag),(char*)(data)))
#define MapAg_Free(ag) \
    (MapAg_DoFree(ag))

#ifdef __cplusplus
}
#endif

#endif
