#include "picker.h"
#include "../../k38632/sdk/libc.h"
#include "ui-picker.h"
static unsigned upper(unsigned c){return c>='a'&&c<='z'?c-32:c;}
static int match(const char *s,const char *f){if(!*f)return 1;for(;*s;s++){unsigned i=0;while(f[i]&&s[i]&&upper(f[i])==upper(s[i]))i++;if(!f[i])return 1;}return 0;}
enum { FILTER=697, FILES, NAME, ACCEPT=701, CANCEL, DRIVES, UP, BY_NAME, BY_SIZE };
static int compare(const void *ctx,unsigned a,unsigned b,unsigned column){
 const KpPicker *p=ctx;
 const K32DirEntry *x=&p->entries[a],*y=&p->entries[b];
 if(column==2){
  if((x->attributes^y->attributes)&16)return x->attributes&16?-1:1;
  if(x->bytes!=y->bytes)return x->bytes<y->bytes?-1:1;
 }
 for(unsigned i=0;i<12;i++){
  int diff=(int)upper(x->name[i])-(int)upper(y->name[i]);
  if(diff||!x->name[i])return diff;
 }
 return 0;
}
static void rebuild(KpPicker *p){
 KwList *list=&p->table.list;
 unsigned old=list->count?p->matches[list->selected]:~0u;
 list->count=0;list->selected=0;
 for(unsigned i=0;i<p->count;i++)if(match(p->entries[i].name,p->filter.text)){
  if(i==old)list->selected=list->count;
  p->matches[list->count++]=i;
 }
 kw_table_sort(&p->table,p->matches,0,compare,p);
 kw_reveal(list);
}
void kp_workspace_info(K32WorkInfo *out){
 *out=(K32WorkInfo){.flags=K32_WORK_FD,.max_bytes=K32_WORK_LIMIT,.root="A:\\WORK"};
 K32WorkInfo got;int e=k32_work_info(&got);
 if(e==-38)return; /* SDK4 hosts without the optional information operation */
 if(e<0){out->error=e;return;}
 if(got.version!=1||got.size!=sizeof got||got.drive>25||got.root[0]!=(char)('A'+got.drive)||got.root[1]!=':'||got.root[2]!='\\'||got.root[3]!='W'||got.root[4]!='O'||got.root[5]!='R'||got.root[6]!='K'||got.root[7]){out->error=-22;return;}
 *out=got;
}
static void browse(KpPicker *p){
 p->count=p->cursor=p->table.list.selected=p->table.list.top=p->table.list.count=0;
 p->table.scroll.dragging=p->accept_pending=0;p->loading=1;p->error=0;p->filter=(KwInput){0};
}
static void volume(KpPicker *p,unsigned next){p->volume=next;p->work=!next;p->folder[0]=0;browse(p);}
static void up(KpPicker *p){
 char *last=0;
 for(char *c=p->folder;*c;c++)if(*c=='\\')last=c;
 if(last)*last=0;else p->folder[0]=0;
 browse(p);
}
static int join(char out[K32_FS_PATH],const char *folder,const char *name){
 unsigned n=k32_len(folder),m=k32_len(name);
 if(!m||n+(n!=0)+m>=K32_FS_PATH)return 0;
 k32_memcpy(out,folder,n);if(n)out[n++]='\\';k32_memcpy(out+n,name,m+1);return 1;
}
void kp_close(KpPicker *p){p->cursor=p->loading=p->accept_pending=0;}
void kp_open_kind(KpPicker *p,unsigned kind){
 *p=(KpPicker){.panel.focus=FILTER,.table.list.rows=1,.kind=kind};
 kp_workspace_info(&p->location);
 K32Fs drives=k32_fs_request(K32_FS_DRIVES,0,0);
 p->drives=k32_fs(&drives)?1:drives.length;
 volume(p,p->location.flags&K32_WORK_HDD?0:1);
}
void kp_open(KpPicker *p){kp_open_kind(p,0);}
void kp_save_kind(KpPicker *p,const char *name,unsigned bytes,unsigned kind){
 kp_open_kind(p,kind);volume(p,0);p->document_bytes=bytes;p->saving=1;p->panel.focus=NAME;
 for(unsigned i=0;i<12&&name[i];i++){p->name.text[i]=name[i];p->name.length++;}
 p->name.cursor=p->name.length;
}
void kp_save_size(KpPicker *p,const char *name,unsigned bytes){kp_save_kind(p,name,bytes,0);}
void kp_save(KpPicker *p,const char *name){kp_save_size(p,name,0);}
int kp_tick(KpPicker *p){
 if(!p->loading)return 0;
 for(unsigned i=0;i<4;i++){
  K32Fs r=k32_fs_request(p->cursor?K32_FS_NEXT:p->work?K32_FS_LIST:K32_FS_DRIVE_LIST,p->folder,0);
  r.flags=p->cursor||p->work?0:p->volume-1;r.token=p->cursor;
  int e=k32_fs(&r);p->cursor=r.token;
  if(e||!p->cursor){p->error=e;p->cursor=p->loading=0;break;}
  char path[24];
  if(!(r.entry.attributes&16)&&k32_work_path_kind_at(0,r.entry.name,p->kind,path))continue;
  if(p->count==KP_ENTRIES){p->error=-28;p->cursor=p->loading=0;break;}
  p->entries[p->count++]=r.entry;
 }
 rebuild(p);return 1;
}
typedef struct {KwRect filter,name,headers,actions;int large;} Layout;
static Layout layout(KpPicker *p){
 int h=kg_height(),w=kg_width();
 int compact=h<(p->saving?228:192);
 int large=kg_large_text()&&!compact;
 int input=large?36:compact?22:28,button=compact?28:36;
 Layout l={.filter={8,compact?22:28,w-16,input},.large=large};
 l.actions=(KwRect){8,h-18-button,w-16,button};
 l.name=(KwRect){8,l.actions.y-input-3,w-16,input};
 l.headers=(KwRect){8,l.filter.y+input+2,w-40,compact?20:26};
 int top=l.headers.y+l.headers.h+2;
 int end=(p->saving?l.name.y:l.actions.y)-2;
 kw_table_layout(&p->table,(KwRect){8,top,w-16,end-top},large?32:16);
 /* The header leaves a gutter. Include it so even the shortest save
  * dialog has room for both scroll arrows and the thumb. */
 p->table.scroll.r.y=l.headers.y;
 p->table.scroll.r.h=end-l.headers.y;
 return l;
}
static int accept(KpPicker *p,const K32DirEntry *d,char name[13]){
 if(d&&(d->attributes&16)&&(!p->saving||p->panel.focus==FILES||!p->work)){
  char folder[K32_FS_PATH];
  if(!join(folder,p->folder,d->name)){p->error=-22;return 0;}
  k32_memcpy(p->folder,folder,k32_len(folder)+1);browse(p);return 0;
 }
 if(p->saving){
  char fixed[24];
  if(!p->work){p->error=-13;return 0;}
  if(k32_work_path_kind_at(0,p->name.text,p->kind,fixed)){p->error=-22;return 0;}
  k32_memcpy(name,fixed+8,k32_len(fixed+8)+1);
 }else{
  if(!d){
   /* A filter can reach the list before DOS has returned the matching row. */
   p->accept_pending=p->loading&&p->filter.length;
   return 0;
  }
  k32_memcpy(name,d->name,k32_len(d->name)+1);
 }
 if(!join(p->target,p->folder,name)){p->error=-22;return 0;}
 kp_close(p);return 1;
}
int kp_event(KpPicker *p,const KgEvent *e,char name[13]){
 KwList *list=&p->table.list;
 KwPanel *panel=&p->panel;
 if(!e){
  if(!p->accept_pending)return 0;
  p->accept_pending=0;
  return accept(p,list->count?&p->entries[p->matches[list->selected]]:0,name);
 }
 if(e->type==KG_KEY||(e->type==KG_MOUSE&&(e->key&1)))p->accept_pending=0;
 unsigned key=e->type==KG_KEY?e->key:0,source=panel->focus;
 int action=kw_panel_event(panel,e);
 if(action==KW_MOVED)return 0;
 if(key==6){panel->focus=FILTER;return 0;}
 if(key==14&&p->saving){panel->focus=NAME;return 0;}
 if(panel->focus==FILTER&&(key==256||key==257)){panel->focus=FILES;return 0;}
 if(key==27||action==CANCEL){kp_close(p);return -1;}
 if(key==23){volume(p,p->work?1:0);return 0;}
 if(action==DRIVES||key==4){
  unsigned next=p->volume;
  do{next=next==26?0:next+1;}while(next&&!(p->drives&(1u<<(next-1))));
  volume(p,next);panel->focus=FILTER;return 0;
 }
 if(action==UP||(key==8&&panel->focus==FILES)){up(p);panel->focus=FILES;return 0;}
 if(action==BY_NAME||action==BY_SIZE){
  kw_table_sort(&p->table,p->matches,action-BY_NAME+1,compare,p);
  return 0;
 }
 if(panel->focus==FILTER&&kw_input(&p->filter,e)==2){
  list->count=list->top=0;rebuild(p);
 }
 if(p->saving&&panel->focus==NAME)kw_input(&p->name,e);
 int selected=kw_table_event(&p->table,e,panel->focus==FILES);
 K32DirEntry *d=list->count?&p->entries[p->matches[list->selected]]:0;
 if(selected&&p->saving&&d&&!(d->attributes&16)&&
    (e->type==KG_KEY||(e->type==KG_MOUSE&&(e->key&1)&&kw_inside(p->table.body,e->x,e->y)))){
  p->name=(KwInput){0};
  for(unsigned i=0;i<12&&d->name[i];i++)p->name.text[p->name.length++]=d->name[i];
  p->name.cursor=p->name.length;
 }
 if(action!=ACCEPT&&!(key==13&&(panel->focus==FILES||panel->focus==NAME)))return 0;
 /* Clicking Save while a folder is selected navigates into it. */
 if(source==FILES||source==BY_NAME||source==BY_SIZE)panel->focus=FILES;
 return accept(p,d,name);
}
static void append(char *s,unsigned *n,const char *text){while(*text&&*n<79)s[(*n)++]=*text++;s[*n]=0;}
static void number(char *s,unsigned *n,unsigned value){char b[11];unsigned i=10;b[i]=0;do{b[--i]='0'+value%10;value/=10;}while(value);append(s,n,b+i);}
int kp_draw(KpPicker *p){Layout l=layout(p);unsigned w=kg_width(),h=kg_height();char title[80]={0},status[80]={0};unsigned n=0;
 if(p->work){append(title,&n,p->saving?KU("Save As / "):KU("Open / "));append(title,&n,p->location.root);if(p->folder[0]){append(title,&n,"\\");append(title,&n,p->folder);}
  else append(title,&n,p->location.flags&K32_WORK_HDD?" / HDD":" / FD");
 }else{
  char drive[]="A:";drive[0]='A'+p->volume-1;
  append(title,&n,p->saving?"Save As / ":"Open / ");append(title,&n,drive);
  if(p->folder[0]){append(title,&n,"\\");append(title,&n,p->folder);}
  else append(title,&n," root / read only");
 }
 n=0;
 if(p->error==-13&&!p->work)append(status,&n,"Read only / choose Work to save");
 else if(p->error)append(status,&n,p->kind?"Use 8.3 BMP / workspace unavailable":"Use 8.3 TXT / workspace unavailable");
 else if(p->loading)append(status,&n,"Loading...");
 else if(p->work&&p->location.error)append(status,&n,"Workspace unavailable / Esc: cancel");
 else if(p->work&&p->location.version){
  append(status,&n,KU("Free "));number(status,&n,p->location.free_bytes/1024);append(status,&n," KiB");
  unsigned c=p->location.sector_bytes*p->location.cluster_sectors;
  if(p->saving&&c&&c<=65536&&p->document_bytes<=K32_WORK_LIMIT){append(status,&n,KU(" / temp "));number(status,&n,((p->document_bytes+c-1)/c*c+1023)/1024);append(status,&n," KiB");}
 }else append(status,&n,"Tab: controls / Esc: cancel");
 KwPanel *panel=&p->panel;
 KwTable *t=&p->table;
 kw_reset(panel);
 kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 kw_text(8,4,title,(w-148)/8,DESKTOP_COLOR_INK);
 kw_add(panel,l.filter,FILTER,0,0,0);
 kw_add(panel,t->body,FILES,0,0,0);
 if(p->saving)kw_add(panel,l.name,NAME,0,0,0);
 kw_add(panel,kw_cell(l.actions,2,1,0),ACCEPT,KU(p->saving?"Save":"Open"),KW_PRIMARY,0);
 kw_add(panel,kw_cell(l.actions,2,1,1),CANCEL,KU("Cancel"),KW_SECONDARY,0);
 kw_add(panel,(KwRect){w-84,0,76,l.filter.y-2},DRIVES,KU("Drives"),KW_SECONDARY,0);
 kw_add(panel,(KwRect){w-138,0,50,l.filter.y-2},UP,KU("Up"),KW_SECONDARY,0);
 kw_table_header(panel,l.headers,t,BY_NAME,KU("Name"),KU("Bytes"));
 int error=kw_paint(panel);if(error)return error;
 kw_draw_input(l.filter,&p->filter,panel->focus==FILTER);
 kw_table_selection(t,panel->focus==FILES);
 int half=t->body.w/2;
 for(unsigned i=0;i<t->list.rows&&t->list.top+i<t->list.count;i++){
  const K32DirEntry *d=&p->entries[p->matches[t->list.top+i]];
  int y=t->body.y+i*t->list.line_height+(t->list.line_height-(l.large?32:16))/2;
  char bytes[80]={0};unsigned len=0;
  number(bytes,&len,d->bytes);
  const char *size=d->attributes&16?"<DIR>":bytes;
  if(l.large&&half>=200){
   kw_readable(12,y,d->name,half-8,DESKTOP_COLOR_INK);
   kw_readable(12+half,y,size,half-8,DESKTOP_COLOR_INK);
  }else{
   if(l.large)y+=8;
   kg_text(12,y,d->name,DESKTOP_COLOR_INK);
   kg_text(12+half,y,size,DESKTOP_COLOR_INK);
  }
 }
 kw_draw_scroll(&t->scroll);
 if(p->saving)kw_draw_input(l.name,&p->name,panel->focus==NAME);
 kw_text(8,h-16,status,(w-16)/8,0x20344a);return kg_present();}
