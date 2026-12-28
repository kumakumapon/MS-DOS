#ifndef KGUI32_LAYOUT_H
#define KGUI32_LAYOUT_H
#include "scene.h"

enum { LAYOUT_APPS=16, LAYOUT_MAGIC=0x31594c4b };
/* Version 2 keeps the v1 disk size. Only whitelisted graphical apps can
 * participate in startup. No command lines or document paths are stored. */
enum { LAYOUT_SPACE=8, LAYOUT_REOPEN=16, LAYOUT_CURRENT=4, LAYOUT_SPACE_HI=32 };
typedef struct { char program[16]; Rect rect; unsigned mode; } AppLayout;
typedef struct {
 unsigned magic,version,panes,next;
 Rect pane[2];
 AppLayout apps[LAYOUT_APPS];
} WindowLayout;

unsigned layout_index(const WindowLayout *,const char *);
int layout_validate(WindowLayout *);
int layout_restore(const WindowLayout *,Scene *,int,const char *);
int layout_remember(WindowLayout *,const Scene *,int,const char *);
#endif
