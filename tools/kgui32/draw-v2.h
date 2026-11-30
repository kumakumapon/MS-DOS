#ifndef KGUI32_DRAW_V2_H
#define KGUI32_DRAW_V2_H
#include "sdk/protocol.h"

typedef struct {
 u8 *front,*staging;
 unsigned bytes,total,received,revision;
} KgDrawFrame;

/* Returns the size of one complete record or an error. */
int kg_draw_decode(KgDraw *,const void *,unsigned);
int kg_draw_validate(const void *,unsigned);
#endif
