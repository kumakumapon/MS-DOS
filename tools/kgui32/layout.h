#ifndef KGUI32_LAYOUT_H
#define KGUI32_LAYOUT_H
#include "scene.h"

enum { LAYOUT_APPS=16, LAYOUT_MAGIC=0x31594c4b };
/* The v1/v2 prefix retains one preferred geometry per app. Last session
 * can append a KLS1 snapshot with independent, front-to-back instances. */
enum { LAYOUT_SPACE=8, LAYOUT_REOPEN=16, LAYOUT_CURRENT=4, LAYOUT_SPACE_HI=32 };
typedef struct { char program[16]; Rect rect; unsigned mode; } AppLayout;
typedef struct { AppLayout app; char path[KG_RECENT_PATH]; } SessionWindow;
enum { SESSION_MAGIC=0x31534c4b };
typedef struct {
 unsigned magic,version,panes,next;
 Rect pane[2];
 AppLayout apps[LAYOUT_APPS];
 unsigned session,count;
 SessionWindow windows[LAYOUT_APPS];
} WindowLayout;
#define LAYOUT_PREFIX __builtin_offsetof(WindowLayout,session)
_Static_assert(LAYOUT_PREFIX==624&&sizeof(WindowLayout)==1848,"layout disk format");
void layout_capture_app(AppLayout *,const Scene *,int,const char *);
void layout_apply_app(const AppLayout *,Scene *,int);
unsigned layout_size(const WindowLayout *);
int layout_valid_session(const WindowLayout *);

unsigned layout_index(const WindowLayout *,const char *);
int layout_validate(WindowLayout *);
int layout_restore(const WindowLayout *,Scene *,int,const char *);
int layout_remember(WindowLayout *,const Scene *,int,const char *);
#endif
