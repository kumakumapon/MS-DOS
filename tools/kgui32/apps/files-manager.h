#ifndef KG_FILES_MANAGER_H
#define KG_FILES_MANAGER_H
#include "../sdk/kgui.h"
#include "../sdk/menu.h"
#include "../sdk/widgets.h"
#define FILE_VIEW 468
extern unsigned files_icons;
int files_index(const KwList *,KwRect,const KgEvent *);
int files_keys(KwList *,KwRect,const KgEvent *);
void files_icon(KwRect,const KwList *,unsigned,const K32DirEntry *);
void files_view_button(unsigned,unsigned);
enum { FILE_BACK=400,FILE_OPEN=16700,FILE_INFO,FILE_RENAME,FILE_COPY,FILE_DELETE };
KmMenu *files_manager_context(const KgEvent *);
KmMenu *files_actions(const K32DirEntry *,unsigned);
void files_manager_request(unsigned,const K32DirEntry *);
void files_properties(const K32DirEntry *);

void files_manager_open(const char *root,unsigned show_drive);
int files_manager_draw(void);
int files_manager_event(const KgEvent *event);
int files_manager_step(void);
void files_manager_close(void);
#endif
