#ifndef KGUI32_WINDOW_UI_H
#define KGUI32_WINDOW_UI_H
#include "kgui.h"

typedef struct {
 unsigned id,view,width,height,capability;
} KgSheet;
void kg_sheet_show(KgSheet *,unsigned,unsigned,const char *,unsigned,unsigned);
void kg_document_file(const char *app,const char *name,const char *work_path);
void kg_document_title(const char *app,const char *name);
void kg_sheet_close(KgSheet *);
void kg_sheet_target(const KgSheet *);
int kg_sheet_event(KgSheet *,KgEvent *);
#endif
