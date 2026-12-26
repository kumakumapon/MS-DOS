#include "shell-ui.h"
#include "sdk/protocol.h"

static const char *const menu_items[] = {
 "About KGUI32", "Settings", "New DOS", "Find apps", "Switch windows", "Exit to DOS",
};

Rect shell_button(void){return (Rect){8,3,80,26};}
Rect shell_panel(const Scene *s){return (Rect){8,34,s->shell_page==SHELL_TASKS?584:312,s->shell_page==SHELL_TASKS?322:284};}
/* Largest / free is a share, not the fraction of XMS in use. The
 * high-memory profile has distinct low and high pools even when idle. */
unsigned shell_block_share(const GuiStatus *s){
 if(!s->free_kib||s->free_kib==~0u||s->largest_kib>s->free_kib)return ~0u;
 return s->largest_kib*100/s->free_kib;
}
unsigned shell_app_room(const GuiStatus *s,unsigned dos_kib,unsigned empty,unsigned grow){
 if(s->free_kib==~0u||dos_kib==~0u)return ~0u;
 /* 96 KiB contiguous image plus up to 20 KiB of separate PM32 state. */
 if(s->largest_kib<96)return 0;
 if(grow>dos_kib/8)grow=dos_kib/8;
 unsigned room=s->free_kib/116;
 return room<empty+grow?room:empty+grow;
}
Rect shell_close(const Scene *s){
 Rect r=shell_panel(s);return (Rect){r.x+r.w-36,r.y,36,26};
}
Rect shell_row(unsigned row){return (Rect){16,94+(int)row*34,296,32};}
static int inside(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static char upper(char c){return c>='a'&&c<='z'?c-32:c;}
static int contains(const char *text,const char *query){
 if(!*query)return 1;
 for(;*text;text++){
  unsigned n=0;while(query[n]&&text[n]&&upper(text[n])==upper(query[n]))n++;
  if(!query[n])return 1;
 }
 return 0;
}
int shell_item(const Scene *s,unsigned index){
 if(s->shell_page==SHELL_TASKS)return index<(unsigned)s->slots?(int)index:-1;
 if(s->shell_page==SHELL_END)return index<2+s->task_fault?(int)index:-1;
 if(s->shell_page==SHELL_NOTICES)return index<s->notice_count?(int)index:-1;
 if(s->shell_page==SHELL_APPS){const ShellApp *app=registry_nth(index);return app?app->action:-1;}
 if(s->shell_page==SHELL_PACKAGES)return index<PKG_COUNT?(int)index:-1;
 if(s->shell_page==SHELL_PACKAGE_CONFIRM)return index<3?(int)index:-1;
 if(s->shell_page==SHELL_TXT||s->shell_page==SHELL_BMP){
  const ShellApp *app=registry_handler(s->shell_page==SHELL_BMP,index);
  return app?app->action:-1;
 }
 if(s->shell_page==SHELL_OPEN){
  const ShellApp *app=registry_handler(s->pending_document.bitmap,index);
  return app?app->action:-1;
 }
 if(s->shell_page==SHELL_KUMA)return index<SHELL_ROWS?(int)index:-1;
 if(s->shell_page==SHELL_SEARCH){
  for(int pinned=1;pinned>=0;pinned--)for(unsigned i=0;i<SHELL_APP_LIMIT;i++){
   if(!registry_at(i))continue;
   if(pinned!=(int)!!(s->app_pins&(1u<<i)))continue;
   if(!contains(registry_at(i)->name,s->shell_query)&&!contains(registry_at(i)->command,s->shell_query))continue;
   if(!index)return registry_at(i)->action;
   index--;
  }
 }else if(s->shell_page==SHELL_SWITCH){
  for(int i=s->slots+1;i>=0;i--){int id=s->order[i];if(s->window[id].open&&!(s->window[id].hidden&OTHER_SPACE)){if(!index)return id;index--;}}
 }else if(s->shell_page==SHELL_RECENT){
  for(int pinned=1;pinned>=0;pinned--)
   for(unsigned i=0;i<s->history.document_count;i++)if((int)s->history.documents[i].pinned==pinned){
    if(!index)return DOCUMENT_ITEM+i;
    index--;
   }
  if(index<s->history.recent_apps)return registry_at(s->history.app_recent[index])->action;
 }else if(s->shell_page==SHELL_REBOOT)return index<2?(int)index:-1;
 return -1;
}
unsigned shell_count(const Scene *s){
 unsigned n=0;while(shell_item(s,n)>=0)n++;return n;
}
const char *shell_package_action(unsigned operation){
 return operation==1?"Install":operation==2?"Update":operation==3?"Remove":operation==4?"Recover":"Unavailable";
}
static unsigned package_op(unsigned flags){
 if(flags&12)return 4;
 if(flags&2)return (flags&1)?2:1;
 return 0;
}
const char *shell_label(const Scene *s,unsigned index){
 int i=shell_item(s,index);if(i<0)return "";
 if(s->shell_page==SHELL_PACKAGE_CONFIRM){
  if(!i)return shell_package_action(package_op(s->package[s->package_index]));
  return i==1?"Remove":"Cancel";
 }
 if(s->shell_page==SHELL_END){
  if(!i&&s->task_fault)return "Run (no args)";
  return index==s->task_fault?"End task":"Cancel";
 }
 if(s->shell_page==SHELL_KUMA)return menu_items[i];
 if(s->shell_page==SHELL_REBOOT)return i?"Cancel":"Restart computer";
 const ShellDocument *doc=shell_document(s,i);
 if(doc){const char *name=doc->path;for(const char *c=name;*c;c++)if(*c=='\\')name=c+1;return name;}
 const ShellApp *app=shell_app(i);
 return app?app->name:"";
}
static void open_page(Scene *s,unsigned page){
 if(s->shell_page==SHELL_TASKS)scene_damage(s,shell_panel(s));
 s->shell_page=page;s->shell_alt=0;s->shell_selected=s->shell_top=s->shell_length=0;s->shell_query[0]=0;
 if(page==SHELL_REBOOT)s->shell_selected=1;
 if(page==SHELL_END)s->shell_selected=1+s->task_fault;
 scene_damage(s,shell_panel(s));
}
/* The eight placement choices and two capture commands share hit boxes. */
Rect desktop_choice(unsigned i){
 return (Rect){16+150*(int)(i%2),66+50*(int)(i/2),146,44};
}
int desktop_enabled(const Scene *s,unsigned i){
 int id=s->active;
 return i==8||(id>=0&&s->window[id].open&&!s->window[id].hidden&&(i==9||id>=2));
}
static int choose_desktop(Scene *s,unsigned i){
 if(!desktop_enabled(s,i))return ACT_NOTICE_INPUT;
 open_page(s,SHELL_CLOSED);
 if(i>=8)return i==8?ACT_CAPTURE_SCREEN:ACT_CAPTURE_WINDOW;
 place_window(s,s->active,i);
 return ACT_NOTICE_INPUT;
}
void shell_choose(Scene *s,const ShellDocument *doc){
 s->pending_document=*doc;open_page(s,SHELL_OPEN);
}
static int workspace(Scene *s,unsigned target,int move){
 open_page(s,SHELL_CLOSED);
 scene_space(s,target,move);
 return ACT_NOTICE_INPUT;
}
static int toggle_timeline(Scene *s){
 s->timeline^=1;scene_damage(s,shell_panel(s));return ACT_NOTICE_INPUT;
}
void shell_packages(Scene *s){open_page(s,SHELL_PACKAGES);}
void shell_tasks(Scene *s){open_page(s,SHELL_TASKS);}
static int confirm_task(Scene *s){
 unsigned id=s->shell_selected;
 if(id<(unsigned)s->slots&&s->task[id].task_generation){
  /* Freeze the choices, including the default Cancel, for this generation. */
  s->task_target=id;s->task_expected=s->task[id].task_generation;
  s->task_fault=s->task[id].faulted;open_page(s,SHELL_END);
 }
 return ACT_NOTICE_INPUT;
}
void shell_search(Scene *s){open_page(s,SHELL_SEARCH);}
static void select_row(Scene *s,int step){
 unsigned n=shell_count(s);if(!n)return;
 s->shell_selected=(s->shell_selected+n+step)%n;
 if(s->shell_page==SHELL_PACKAGE_CONFIRM&&s->shell_selected==1&&(s->package[s->package_index]&13)!=1)
  s->shell_selected=step>0?2:0;
 if(s->shell_page==SHELL_TASKS)s->shell_top=s->shell_selected/SHELL_ROWS*SHELL_ROWS;
 else if(s->shell_selected<s->shell_top)s->shell_top=s->shell_selected;
 if(s->shell_selected>=s->shell_top+SHELL_ROWS)s->shell_top=s->shell_selected-SHELL_ROWS+1;
 scene_damage(s,shell_panel(s));
}
static int notice_action(Scene *s,int remove){
 unsigned at=s->shell_selected;
 if(at>=s->notice_count)return ACT_NOTICE_INPUT;
 if(remove){
  s->notice_count--;
  for(unsigned i=at;i<s->notice_count;i++)s->notices[i]=s->notices[i+1];
  if(at&&at==s->notice_count)s->shell_selected--;
  if(s->shell_top>s->shell_selected)s->shell_top=s->shell_selected;
 }else s->notices[at]|=128;
 scene_damage(s,notice_button(s));scene_damage(s,shell_panel(s));
 return ACT_NOTICE_INPUT;
}
static int activate(Scene *s){
 int item=shell_item(s,s->shell_selected),page=s->shell_page;
 if(item<0)return ACT_NOTICE_INPUT;
 if(page==SHELL_PACKAGES){
  s->package_index=item;
  if(!s->package[item])return ACT_NOTICE_INPUT;
  open_page(s,SHELL_PACKAGE_CONFIRM);s->shell_selected=2;
  return ACT_NOTICE_INPUT;
 }
 if(page==SHELL_PACKAGE_CONFIRM){
  unsigned flags=s->package[s->package_index];
  if(item==2){shell_packages(s);return ACT_NOTICE_INPUT;}
  if(item==1&&(!(flags&1)||(flags&12)))return ACT_NOTICE_INPUT;
  s->package_operation=item?3:package_op(flags);
  if(!s->package_operation)return ACT_NOTICE_INPUT;
  shell_packages(s);return ACT_PACKAGE_CHANGE;
 }
 if(page==SHELL_TASKS){
  if(s->window[item+2].open){open_page(s,SHELL_CLOSED);scene_focus(s,item+2);}
  return ACT_NOTICE_INPUT;
 }
 if(page==SHELL_END){
  unsigned id=s->task_target;
  if((unsigned)item>s->task_fault||id>=(unsigned)s->slots||!s->task_expected||
     s->task[id].task_generation!=s->task_expected||s->task[id].faulted!=s->task_fault){
   shell_tasks(s);return ACT_NOTICE_INPUT;
  }
  open_page(s,SHELL_CLOSED);s->slot=id;
  return !item&&s->task_fault?ACT_TASK_RECOVER:ACT_TASK_END;
 }
 if(page==SHELL_NOTICES)return notice_action(s,0);
 if(page==SHELL_TXT||page==SHELL_BMP){
  unsigned char *p=&s->preferred[page==SHELL_BMP];
  unsigned slot=item-ACT_CALCULATOR+1;
  *p=*p==slot?0:slot;
  scene_damage(s,shell_panel(s));return ACT_PIN_CHANGED;
 }
 open_page(s,SHELL_CLOSED);
 if(page==SHELL_OPEN){s->pending_action=item;return ACT_OPEN_WITH;}
 if(page==SHELL_SWITCH){scene_focus(s,item);return ACT_NOTICE_INPUT;}
 if(page==SHELL_REBOOT)return item?ACT_NOTICE_INPUT:ACT_REBOOT;
 if(page==SHELL_RECENT&&item>=DOCUMENT_ITEM){s->document_index=item;return ACT_OPEN_RECENT;}
 if(page==SHELL_SEARCH||page==SHELL_RECENT||page==SHELL_APPS)return item;
 switch(item){
 case 0:open_page(s,SHELL_ABOUT);return ACT_NOTICE_INPUT;
 case 1:return ACT_SETTINGS;
 case 2:return ACT_SHELL;
 case 3:open_page(s,SHELL_SEARCH);return ACT_NOTICE_INPUT;
 case 4:open_page(s,SHELL_SWITCH);return ACT_NOTICE_INPUT;
 default:return ACT_EXIT;
 }
}
static int toggle_pin(Scene *s){
 int action=shell_item(s,s->shell_selected);
 if(s->shell_page==SHELL_RECENT){
  const ShellDocument *doc=shell_document(s,action);
  if(!doc)return ACT_NOTICE_INPUT;
  unsigned pins=0;
  for(unsigned i=0;i<s->history.document_count;i++)pins+=s->history.documents[i].pinned;
  if(!doc->pinned&&pins==SHELL_PIN_LIMIT){scene_notice_set(s,GN_DOCUMENT_PIN_LIMIT);return ACT_NOTICE_INPUT;}
  s->history.documents[action-DOCUMENT_ITEM].pinned^=1;
  if(!doc->volume)s->history_dirty=1;
  s->shell_selected=s->shell_top=0;scene_damage(s,shell_panel(s));
  return ACT_HISTORY_CHANGED;
 }
 for(unsigned i=0;i<SHELL_APP_LIMIT;i++)if(registry_at(i)&&registry_at(i)->action==action){
  s->app_pins^=1u<<i;s->shell_selected=s->shell_top=0;scene_damage(s,shell_panel(s));return ACT_PIN_CHANGED;
 }
 return ACT_NOTICE_INPUT;
}
static int forget_recent(Scene *s){
 if(s->shell_page!=SHELL_RECENT)return ACT_NOTICE_INPUT;
 ShellHistory *h=&s->history;
 int action=shell_item(s,s->shell_selected);
 const ShellDocument *doc=shell_document(s,action);
 if(doc){
  for(unsigned i=action-DOCUMENT_ITEM;i+1<h->document_count;i++)h->documents[i]=h->documents[i+1];
  h->document_count--;
 }else{
  unsigned i=0;while(i<h->recent_apps&&registry_at(h->app_recent[i])->action!=action)i++;
  if(i==h->recent_apps)return ACT_NOTICE_INPUT;
  for(;i+1<h->recent_apps;i++)h->app_recent[i]=h->app_recent[i+1];
  h->recent_apps--;
 }
 s->shell_selected=s->shell_top=0;s->history_dirty=1;scene_damage(s,shell_panel(s));
 return ACT_HISTORY_CHANGED;
}
void shell_timer(Scene *s,unsigned modifiers){
 if(s->shell_alt&&!(modifiers&KG_MOD_ALT))activate(s);
}
int shell_key(Scene *s,const GuiEvent *e){
 if(e->key==281&&s->shell_page){open_page(s,SHELL_CLOSED);return -1;}
 if(e->key==11){open_page(s,e->buttons&KG_MOD_SHIFT?SHELL_KUMA:SHELL_SEARCH);return ACT_NOTICE_INPUT;}
 if(e->key==9&&(e->buttons&KG_MOD_ALT)){
  if(s->shell_page!=SHELL_SWITCH)open_page(s,SHELL_SWITCH);
  s->shell_alt=1;select_row(s,e->buttons&KG_MOD_SHIFT?-1:1);return ACT_NOTICE_INPUT;
 }
 if(!s->shell_page||e->key==289||e->key==287)return -1;
 if(e->key==27||s->shell_page==SHELL_ABOUT){open_page(s,SHELL_CLOSED);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_KUMA&&upper(e->key)=='D'){open_page(s,SHELL_DESKTOP);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_KUMA&&(e->key=='1'||e->key=='2'))return workspace(s,e->key-'1',0);
 if((s->shell_page==SHELL_KUMA||s->shell_page==SHELL_DESKTOP)&&upper(e->key)=='M')return workspace(s,!s->space,1);
 if(s->shell_page==SHELL_TASKS){
  if((e->key==258||e->key==259)&&s->slots>SHELL_ROWS){
   unsigned pages=(s->slots+SHELL_ROWS-1)/SHELL_ROWS;
   unsigned page=(s->shell_top/SHELL_ROWS+(e->key==258?pages-1:1))%pages;
   s->shell_top=s->shell_selected=page*SHELL_ROWS;
   scene_damage(s,shell_panel(s));return ACT_NOTICE_INPUT;
  }
  if(upper(e->key)=='M')return ACT_RECLAIM;
  if(upper(e->key)=='D'){open_page(s,SHELL_CLOSED);return ACT_MORE_DOS;}
  if(upper(e->key)=='H')return toggle_timeline(s);
  if(upper(e->key)=='T')return ACT_START;
  if(upper(e->key)=='S')return ACT_STOP;
 }
 if(s->shell_page==SHELL_DESKTOP){
  if(e->key>='0'&&e->key<='9')return choose_desktop(s,e->key-'0');
  return ACT_NOTICE_INPUT;
 }
 if(s->shell_page==SHELL_KUMA&&(e->key=='t'||e->key=='T')){shell_tasks(s);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_TASKS&&(e->key==264||e->key=='e'||e->key=='E'))return confirm_task(s);
 if(s->shell_page==SHELL_APPS&&upper(e->key)=='P')return ACT_PACKAGES;
 if(s->shell_page==SHELL_KUMA&&(e->key=='a'||e->key=='A')){open_page(s,SHELL_APPS);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_KUMA&&(e->key=='n'||e->key=='N')){open_page(s,SHELL_NOTICES);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_NOTICES&&(e->key==264||e->key=='d'||e->key=='D'))return notice_action(s,1);
 if(s->shell_page>=SHELL_APPS&&(e->key==258||e->key==259)){
  open_page(s,SHELL_APPS+(s->shell_page-SHELL_APPS+(e->key==258?2:1))%3);return ACT_NOTICE_INPUT;
 }
 if(s->shell_page==SHELL_KUMA&&(e->key=='r'||e->key=='R')){open_page(s,SHELL_RECENT);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_KUMA&&(e->key=='b'||e->key=='B')){open_page(s,SHELL_REBOOT);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_REBOOT&&(e->key=='r'||e->key=='R')){s->shell_selected=0;return activate(s);}
 if((s->shell_page==SHELL_SEARCH||s->shell_page==SHELL_APPS||s->shell_page==SHELL_RECENT)&&e->key==16)return toggle_pin(s);
 if(s->shell_page==SHELL_RECENT&&(e->key==264||e->key=='d'||e->key=='D'))return forget_recent(s);
 if(e->key==13)return activate(s);
 if(e->key==256||e->key==257||e->key==9){select_row(s,e->key==256||(e->key==9&&(e->buttons&KG_MOD_SHIFT))?-1:1);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_SEARCH){
  if(e->key==8&&s->shell_length)s->shell_length--;
  else if(e->key>=32&&e->key<=126&&s->shell_length+1<sizeof s->shell_query)s->shell_query[s->shell_length++]=e->key;
  s->shell_query[s->shell_length]=0;s->shell_selected=s->shell_top=0;scene_damage(s,shell_panel(s));
 }
 return ACT_NOTICE_INPUT;
}
int shell_mouse(Scene *s,const GuiEvent *e,int down){
 if(s->shell_swallow){
  if(!(e->buttons&1))s->shell_swallow=0;
  return ACT_NOTICE_INPUT;
 }
 if(!down)return s->shell_page?ACT_NOTICE_INPUT:-1;
 if(inside((Rect){182,0,48,30},e->x,e->y)){
  open_page(s,s->shell_page==SHELL_TASKS?SHELL_CLOSED:SHELL_TASKS);
  s->shell_swallow=1;return ACT_NOTICE_INPUT;
 }
 if(inside(notice_button(s),e->x,e->y)){
  open_page(s,s->shell_page==SHELL_NOTICES?SHELL_CLOSED:SHELL_NOTICES);s->shell_swallow=1;return ACT_NOTICE_INPUT;
 }
 if(inside(shell_button(),e->x,e->y)){
  open_page(s,s->shell_page?SHELL_CLOSED:SHELL_KUMA);s->shell_swallow=1;return ACT_NOTICE_INPUT;
 }
 if(!s->shell_page)return -1;
 s->shell_swallow=1;
 if(s->shell_page==SHELL_ABOUT||inside(shell_close(s),e->x,e->y)){open_page(s,SHELL_CLOSED);return ACT_NOTICE_INPUT;}
 if(s->shell_page==SHELL_KUMA&&inside((Rect){140,34,136,26},e->x,e->y)){
  open_page(s,SHELL_DESKTOP);return ACT_NOTICE_INPUT;
 }
 if(s->shell_page==SHELL_TASKS){
  if(inside((Rect){16,298,120,28},e->x,e->y)){open_page(s,SHELL_CLOSED);return ACT_MORE_DOS;}
  if(inside((Rect){144,298,148,28},e->x,e->y))return ACT_RECLAIM;
  if(inside((Rect){156,34,132,26},e->x,e->y))return toggle_timeline(s);
  if(inside((Rect){320,34,110,26},e->x,e->y))return ACT_START;
  if(inside((Rect){438,34,102,26},e->x,e->y))return ACT_STOP;
 }
 if(s->shell_page==SHELL_DESKTOP){
  if(s->active>=2&&inside((Rect){138,34,140,26},e->x,e->y))return workspace(s,!s->space,1);
  for(unsigned i=0;i<10;i++)if(inside(desktop_choice(i),e->x,e->y))return choose_desktop(s,i);
  open_page(s,SHELL_CLOSED);return ACT_NOTICE_INPUT;
 }
 if(s->shell_page==SHELL_APPS&&inside((Rect){160,34,116,26},e->x,e->y))return ACT_PACKAGES;
 if(s->shell_page>=SHELL_APPS){
  for(unsigned i=0;i<3;i++)if(inside((Rect){16+68*(int)i,61,64,28},e->x,e->y)){
   open_page(s,SHELL_APPS+i);return ACT_NOTICE_INPUT;
  }
 }
 if(s->shell_page==SHELL_KUMA){
  if(inside((Rect){236,61,76,28},e->x,e->y)){open_page(s,SHELL_APPS);return ACT_NOTICE_INPUT;}
  if(inside((Rect){16,61,92,28},e->x,e->y)){open_page(s,SHELL_RECENT);return ACT_NOTICE_INPUT;}
  if(inside((Rect){112,61,120,28},e->x,e->y)){open_page(s,SHELL_REBOOT);return ACT_NOTICE_INPUT;}
 }
 for(unsigned i=0;i<SHELL_ROWS;i++)if(inside(shell_row(i),e->x,e->y-(s->shell_page==SHELL_PACKAGE_CONFIRM?68:0))){
  if(s->shell_top+i>=shell_count(s))return ACT_NOTICE_INPUT;
  /* A second tap on End or Retry must not confirm at the same coordinates. */
  if(s->shell_page==SHELL_END&&i<=s->task_fault&&e->x>=238)return ACT_NOTICE_INPUT;
  s->shell_selected=s->shell_top+i;
  if(s->shell_page==SHELL_TASKS&&e->x>=244)return confirm_task(s);
  if(s->shell_page==SHELL_NOTICES&&e->x>=244)return notice_action(s,1);
  if(s->shell_page==SHELL_RECENT&&e->x>=174&&e->x<238)return forget_recent(s);
  if((s->shell_page==SHELL_SEARCH||s->shell_page==SHELL_APPS||(s->shell_page==SHELL_RECENT&&shell_document(s,shell_item(s,s->shell_selected))))&&e->x>=244)return toggle_pin(s);
  return activate(s);
 }
 if((s->shell_page==SHELL_SEARCH||s->shell_page==SHELL_RECENT||s->shell_page==SHELL_SWITCH||s->shell_page>=SHELL_OPEN)&&inside((Rect){224,61,88,28},e->x,e->y)){
  unsigned count=shell_count(s);
  if(count>SHELL_ROWS){
   s->shell_top+=SHELL_ROWS;
   if(s->shell_top>=count)s->shell_top=0;
   s->shell_selected=s->shell_top;scene_damage(s,shell_panel(s));
  }
  return ACT_NOTICE_INPUT;
 }
 if(!inside(shell_panel(s),e->x,e->y))open_page(s,SHELL_CLOSED);
 return ACT_NOTICE_INPUT;
}
