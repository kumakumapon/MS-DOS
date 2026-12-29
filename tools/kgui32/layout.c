#include "layout.h"
#include "shell-ui.h"
static int same_program(const char *a,const char *b){
 for(unsigned i=0;i<16;i++){if(a[i]!=b[i])return 0;if(!a[i])return 1;}return 0;
}
unsigned layout_index(const WindowLayout *layout,const char *program){
 for(unsigned i=0;i<LAYOUT_APPS;i++)
  if(same_program(layout->apps[i].program,program))return i;
 return LAYOUT_APPS;
}
static int equal_rect(Rect a,Rect b){return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
static int valid_rect(Rect r){return r.x>=0&&r.x<800&&r.y>=0&&r.y<600&&r.w>0&&r.w<=800&&r.h>0&&r.h<=600;}
static int valid_app(const AppLayout *a,unsigned legacy){
 return !a->program[15]&&valid_rect(a->rect)&&a->rect.w>=176&&a->rect.h>=184&&a->mode<=(legacy?7u:63u);
}
int layout_valid_session(const WindowLayout *layout){
 if(layout->version!=2||layout->session!=SESSION_MAGIC||!layout->count||layout->count>LAYOUT_APPS)return 0;
 for(unsigned i=0;i<layout->count;i++){
  const SessionWindow *w=&layout->windows[i];
  if(!*w->app.program||!valid_app(&w->app,0)||w->path[KG_RECENT_PATH-1])return 0;
  if(*w->path){
   ShellDocument doc={.bitmap=same_program(w->app.program,"KGIMAGE.EXE")};
   if(!doc.bitmap&&!same_program(w->app.program,"KGEDIT.EXE"))return 0;
   for(unsigned j=0;j<KG_RECENT_PATH;j++)doc.path[j]=w->path[j];
   if(!shell_valid_document(&doc))return 0;
  }
 }
 return 1;
}
unsigned layout_size(const WindowLayout *layout){
 /* Do not change disk size for sessions representable by v2 alone. */
 for(unsigned i=0;i<layout->count;i++){
  if(layout->windows[i].path[0])return sizeof *layout;
  for(unsigned j=0;j<i;j++)
   if(same_program(layout->windows[i].app.program,layout->windows[j].app.program))return sizeof *layout;
 }
 return LAYOUT_PREFIX;
}
int layout_validate(WindowLayout *layout){
 if(layout->magic!=LAYOUT_MAGIC||(layout->version!=1&&layout->version!=2)||layout->next>=LAYOUT_APPS){
  *layout=(WindowLayout){.magic=LAYOUT_MAGIC,.version=2};return 0;
 }
 unsigned legacy=layout->version==1;
 layout->version=2;
 layout->panes&=legacy?3:15;
 for(unsigned i=0;i<2;i++)if(!valid_rect(layout->pane[i]))layout->panes&=~(1u<<i);
 for(unsigned i=0;i<LAYOUT_APPS;i++){
  AppLayout *a=&layout->apps[i];
  if(!valid_app(a,legacy))*a=(AppLayout){0};
 }
 return 1;
}
void layout_apply_app(const AppLayout *a,Scene *s,int id){
 s->task[id-2].space_of=(a->mode&LAYOUT_SPACE?1:0)+(a->mode&LAYOUT_SPACE_HI?2:0);
 scene_restore_window(s,id,a->rect,a->mode&7);
}
int layout_restore(const WindowLayout *layout,Scene *s,int id,const char *program){
 if(id<2){
  if(!(layout->panes&(1u<<id)))return 0;
  Rect r=s->window[id].r;r.x=layout->pane[id].x;r.y=layout->pane[id].y;
  scene_restore_window(s,id,r,0);return 1;
 }
 if(!program||!*program)return 0;
 unsigned i=layout_index(layout,program);
 if(i<LAYOUT_APPS){
  layout_apply_app(&layout->apps[i],s,id);return 1;
 }
 return 0;
}
void layout_capture_app(AppLayout *out,const Scene *s,int id,const char *program){
 unsigned mode=s->task[id-2].placement;
 Rect r=mode?s->task[id-2].restored:s->window[id].r;
 if(s->task[id-2].space_of&1)mode|=LAYOUT_SPACE;
 if(s->task[id-2].space_of&2)mode|=LAYOUT_SPACE_HI;
 *out=(AppLayout){.rect=r,.mode=mode};
 for(unsigned i=0;i<sizeof out->program-1&&program[i];i++)out->program[i]=program[i];
}
int layout_remember(WindowLayout *layout,const Scene *s,int id,const char *program){
 Rect r=s->window[id].r;
 if(id<2){
  unsigned bit=1u<<id;
  if((layout->panes&bit)&&equal_rect(layout->pane[id],r))return 0;
  layout->panes|=bit;layout->pane[id]=r;return 1;
 }
 if(!program||!*program)return 0;
 AppLayout next;layout_capture_app(&next,s,id,program);
 unsigned index=layout_index(layout,program);
 if(index<LAYOUT_APPS){
  AppLayout *a=&layout->apps[index];
  next.mode|=a->mode&LAYOUT_REOPEN;
  if(a->mode==next.mode&&equal_rect(a->rect,next.rect))return 0;
  *a=next;return 1;
 }
 layout->apps[layout->next]=next;
 layout->next=(layout->next+1)%LAYOUT_APPS;return 1;
}
