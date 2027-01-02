#include <assert.h>
#include <string.h>
#include "scene.h"
#include "desktop/cache-policy.h"
#include "shell-ui.h"
#include "layout.h"
#include "sdk/protocol.h"
static void mouse(Scene *s,int type,int x,int y,int buttons){
 GuiEvent e={.type=type,.x=x,.y=y,.buttons=buttons};scene_event(s,&e);
}
static void key(Scene *s,int k){GuiEvent e={.type=GUI_KEY,.key=k};scene_event(s,&e);}
static Rect damage_bounds(Scene *s){
 Rect r={0};
 for(unsigned i=0;i<s->damage_count;i++){
  Rect q=s->damage[i];
  if(!i){r=q;continue;}
  int right=r.x+r.w,bottom=r.y+r.h;
  if(q.x+q.w>right)right=q.x+q.w;
  if(q.y+q.h>bottom)bottom=q.y+q.h;
  if(q.x<r.x)r.x=q.x;
  if(q.y<r.y)r.y=q.y;
  r.w=right-r.x;r.h=bottom-r.y;
 }
 return r;
}
static void check(int width,int height){
 Scene s;scene_init(&s,width,height);s.damage_count=0;
 mouse(&s,GUI_MOTION,20,60,0);
 assert(s.mx==20&&s.my==60&&!s.damage_count);
 /* A release can carry the last motion: never leave a stuck drag or an old
  * rectangle, including odd indexed-colour coordinates. */
 mouse(&s,GUI_BUTTON,70,75,1);assert(s.drag==1);
 mouse(&s,GUI_BUTTON,83,84,0);
 assert(s.drag==0&&s.window[0].r.x==61&&s.window[0].r.y==73);
 Rect damage=damage_bounds(&s);
 assert(damage.x<=48&&damage.y<=64);
 assert(damage.x+damage.w>=s.window[0].r.x+s.window[0].r.w+6&&damage.y+damage.h>=s.window[0].r.y+s.window[0].r.h+6);
 /* Clamp both edges and retain space for taskbar/shadows. */
 mouse(&s,GUI_BUTTON,83,84,1);mouse(&s,GUI_MOTION,10000,10000,1);
 assert(s.window[0].r.x+s.window[0].r.w==width-8&&s.window[0].r.y+s.window[0].r.h==height-40);
 mouse(&s,GUI_MOTION,0,0,1);mouse(&s,GUI_BUTTON,0,0,0);
 assert(s.window[0].r.x==8&&s.window[0].r.y==40&&!s.drag);
 key(&s,9);assert(s.active==1);key(&s,258);
 assert(s.window[1].r.x==width-260);
 /* Minimize, restore and close/reopen through the actual taskbar hit test. */
 int x=s.window[1].r.x,y=s.window[1].r.y;
 mouse(&s,GUI_BUTTON,x+203,y+12,1);mouse(&s,GUI_BUTTON,x+203,y+12,0);
 assert(s.window[1].hidden);
 mouse(&s,GUI_BUTTON,180,height-16,1);mouse(&s,GUI_BUTTON,180,height-16,0);
 assert(!s.window[1].hidden&&s.active==1);
 mouse(&s,GUI_BUTTON,x+225,y+12,1);mouse(&s,GUI_BUTTON,x+225,y+12,0);
 assert(!s.window[1].open);key(&s,9);key(&s,9);assert(s.window[1].open);
 /* GUI input never falls through to workers; only explicit proof actions. */
 GuiEvent e={.type=GUI_KEY,.key='a'};assert(scene_event(&s,&e)==ACT_NONE);
 e.key='t';assert(scene_event(&s,&e)==ACT_START);
 e.key='s';assert(scene_event(&s,&e)==ACT_STOP);
 e.key='q';assert(scene_event(&s,&e)==ACT_EXIT);
 s.damage_count=0;e=(GuiEvent){.type=GUI_TIMER,.counters={123,456},.states={1,1}};scene_event(&s,&e);
 assert(!s.damage_count);
 s.damage_count=0;scene_event(&s,&e);assert(!s.damage_count);
 e.counters[1]++;scene_event(&s,&e);assert(!s.damage_count&&s.counters[1]==457);
 s.damage_count=0;scene_damage(&s,(Rect){-4,-9,20,30});
 damage=s.damage[0];assert(damage.x==0&&damage.y==0&&damage.w==16&&damage.h==21);
 scene_damage(&s,(Rect){width-2,height-3,50,50});
 assert(s.damage_count==2);
 damage=s.damage[1];assert(damage.x==width-2&&damage.y==height-3&&damage.w==2&&damage.h==3);
}
static void launcher(int width,int height){
 Scene s;scene_init(&s,width,height);
 Rect w=s.window[0].r,system=s.window[1].r;
 assert(w.x+w.w+6<=system.x&&system.x+system.w+6<=width);
 assert(w.y+w.h+6<=height-32&&system.y+system.h+6<=height-32);
 scene_slots(&s,4);assert(s.window[1].r.y+s.window[1].r.h+6<=height-32);
 for(unsigned i=0;i<LAUNCHER_BUTTONS;i++){
  Rect r=scene_launcher_button(i);
  assert(r.x>=0&&r.x+r.w<=w.w&&r.h>=32&&r.y+r.h<=LAUNCHER_HINT_Y);
  for(unsigned j=0;j<i;j++){
   Rect q=scene_launcher_button(j);
   assert(r.x>=q.x+q.w||q.x>=r.x+r.w||r.y>=q.y+q.h||q.y>=r.y+r.h);
  }
 }
 key(&s,280);assert(s.help);key(&s,27);assert(!s.help);
 key(&s,280);
 Rect components=scene_launcher_button(1);
 mouse(&s,GUI_BUTTON,w.x+components.x+10,w.y+components.y+10,1);
 mouse(&s,GUI_BUTTON,w.x+components.x+10,w.y+components.y+10,0);
 assert(s.help==LAUNCHER_GALLERY);
 key(&s,27);assert(s.help==LAUNCHER_GUIDE);
 key(&s,281);assert(s.help==LAUNCHER_APPS);
 assert(s.launcher_focus==3);
 key(&s,259);assert(s.launcher_focus==4);
 key(&s,257);assert(s.launcher_focus==6);
 GuiEvent enter={.type=GUI_KEY,.key=13};
 assert(scene_event(&s,&enter)==ACT_FILES&&!s.launcher_focus);
 key(&s,281);key(&s,256);key(&s,256);
 assert(s.launcher_focus==LAUNCHER_SEARCH+1);
 assert(scene_event(&s,&enter)==ACT_NOTICE_INPUT&&s.shell_page==SHELL_SEARCH);
 assert(shell_count(&s)>SHELL_ROWS&&shell_count(&s)<2*SHELL_ROWS);
 for(int i=0;i<2;i++){
  mouse(&s,GUI_BUTTON,260,74,1);mouse(&s,GUI_BUTTON,260,74,0);
  assert(s.shell_top==(i?0:SHELL_ROWS)&&s.shell_top==s.shell_selected);
 }
 GuiEvent back={.type=GUI_KEY,.key=9,.buttons=KG_MOD_SHIFT};
 assert(scene_event(&s,&back)==ACT_NOTICE_INPUT&&s.shell_selected+1==shell_count(&s));
 Rect close=shell_close(&s);
 mouse(&s,GUI_BUTTON,close.x+1,close.y+1,1);mouse(&s,GUI_BUTTON,close.x+1,close.y+1,0);
 assert(!s.shell_page&&!s.drag);
 key(&s,281);key(&s,27);key(&s,259);
 assert(!s.launcher_focus&&s.window[0].r.x==w.x+8);
 key(&s,281);key(&s,9);assert(s.active==1&&!s.launcher_focus);
 Rect minimize=scene_title_control(system,0);
 assert(minimize.w>=24&&minimize.h>=24&&minimize.x+minimize.w<=scene_title_control(system,1).x);
 mouse(&s,GUI_BUTTON,minimize.x+1,minimize.y+1,1);mouse(&s,GUI_BUTTON,minimize.x+1,minimize.y+1,0);
 assert(s.window[1].hidden);
 mouse(&s,GUI_BUTTON,170,height-1,1);mouse(&s,GUI_BUTTON,170,height-1,0);
 assert(!s.window[1].hidden&&s.active==1);
}
static void notices(void){
 Scene s;scene_init(&s,640,400);s.damage_count=0;
 const u32 start=0xfa0000,end=(start+4*307200u)&0xffffff;
 Rect r=scene_notice_rect(&s);
 assert(r.x>=0&&r.y>=32&&r.x+r.w<=640&&r.y+r.h<=400-32);
 scene_notice_tick(&s,start);scene_notice_set(&s,GN_WORKERS_STARTED);
 assert(s.notice==GN_WORKERS_STARTED&&s.damage_count==2&&s.damage[1].x==r.x&&s.damage[1].y==r.y&&s.damage[1].w==r.w&&s.damage[1].h==r.h);
 scene_notice_tick(&s,start-1);assert(s.notice==GN_WORKERS_STARTED);
 s.damage_count=0;scene_notice_tick(&s,end-1);assert(!s.damage_count);
 scene_notice_tick(&s,end);assert(s.notice==GN_NONE&&s.damage_count==1&&s.damage[0].w==r.w&&s.damage[0].h==r.h);

 scene_focus(&s,2);scene_notice_set(&s,GN_APP_FAULTED);
 GuiEvent click={.type=GUI_BUTTON,.x=r.x+16,.y=r.y+16,.buttons=1};
 assert(scene_event(&s,&click)==ACT_NOTICE_INPUT&&s.notice==GN_NONE&&s.active==2);
 click.buttons=0;assert(scene_event(&s,&click)==ACT_NOTICE_INPUT&&!s.notice_click);
}
static void sessions(int width,int height){
 Scene s;scene_init(&s,width,height);
 GuiEvent e={.type=GUI_BUTTON,.x=width-280,.y=15,.buttons=1};
 assert(scene_event(&s,&e)==ACT_NEW&&s.slot==0&&s.active==2);
 assert(s.window[2].open&&s.order[3]==2);
 s.damage_count=0;GuiEvent timer={.type=GUI_TIMER,.counters={1,0}};scene_event(&s,&timer);
 assert(!s.damage_count&&s.counters[0]==1);
 e.buttons=0;scene_event(&s,&e);
 e=(GuiEvent){.type=GUI_KEY,.key='q'};assert(scene_event(&s,&e)==ACT_KEY&&s.key=='q'&&s.slot==0);
 e.key='t';assert(scene_event(&s,&e)==ACT_KEY);e.key=12;assert(scene_event(&s,&e)==ACT_RUN);
 e.key=16;assert(scene_event(&s,&e)==ACT_PAUSE);e.key=18;assert(scene_event(&s,&e)==ACT_RESUME);
 e.key=5;assert(scene_event(&s,&e)==ACT_END);
 s.task[0].shell=1;e.key=9;e.buttons=0;
 assert(scene_event(&s,&e)==ACT_KEY&&s.key==9&&s.slot==0);
 s.task[0].shell=0;
 e.key=9;e.buttons=KG_MOD_CTRL;assert(scene_event(&s,&e)==ACT_NONE&&s.terminal_focus==1);
 e.buttons=KG_MOD_SHIFT;assert(scene_event(&s,&e)==ACT_NONE&&s.terminal_focus==9);
 e.key=13;e.buttons=0;assert(scene_event(&s,&e)==ACT_SCROLL&&s.task[0].scroll_y==4&&!s.terminal_focus);
 e.key=9;e.buttons=KG_MOD_CTRL;assert(scene_event(&s,&e)==ACT_NONE&&s.terminal_focus==1);
 e.key=27;e.buttons=0;assert(scene_event(&s,&e)==ACT_NONE&&!s.terminal_focus);
 scene_focus(&s,3);assert(s.order[3]==3&&s.order[2]==2);
 Rect r=s.window[3].r;
 mouse(&s,GUI_BUTTON,r.x+r.w-8,r.y+r.h-8,1);assert(s.resize==4);
 mouse(&s,GUI_BUTTON,r.x+400-8,r.y+240-8,0);
 assert(!s.resize&&s.window[3].r.w==400&&s.window[3].r.h==240);
 r=s.window[3].r;
 mouse(&s,GUI_BUTTON,r.x+r.w-40,r.y+12,1);mouse(&s,GUI_BUTTON,r.x+r.w-40,r.y+12,0);
 assert(s.window[3].hidden&&s.active==2);
 mouse(&s,GUI_BUTTON,480,height-16,1);mouse(&s,GUI_BUTTON,480,height-16,0);
 assert(!s.window[3].hidden&&s.active==3);
 e=(GuiEvent){.type=GUI_BUTTON,.x=r.x+r.w-16,.y=r.y+12,.buttons=1};
 assert(scene_event(&s,&e)==ACT_END&&s.slot==1&&!s.window[3].open&&s.active==2);
 e=(GuiEvent){.type=GUI_TIMER,.states={2,3},.counters={12,24}};scene_event(&s,&e);
 assert(s.states[0]==2&&s.states[1]==3&&s.active==2);
}
static void clients(int width,int height){
 Scene s;scene_init(&s,width,height);scene_focus(&s,2);s.task[0].graphical=1;
 /* App letters are delivered to the app; launcher shortcuts are consumed
  * even when both app windows are open and the launcher is minimized. */
 GuiEvent e={.type=GUI_KEY,.key='t'};
 assert(scene_event(&s,&e)==ACT_KEY&&s.slot==0&&s.key=='t');
 s.task[0].menu=1;scene_focus(&s,2);
 e=(GuiEvent){.type=GUI_BUTTON,.x=s.window[2].r.x+20,.y=s.window[2].r.y+16,.buttons=1};
 assert(scene_event(&s,&e)==ACT_KEY&&s.key==KG_MENU_KEY&&!s.drag&&s.slot==0);
 e.buttons=0;scene_event(&s,&e);e.type=GUI_KEY;
 s.window[0].hidden=1;e.key=281;
 assert(scene_event(&s,&e)==ACT_NONE&&s.active==0&&!s.window[0].hidden);
 scene_focus(&s,3);e.key=11;
 assert(scene_event(&s,&e)==ACT_NOTICE_INPUT&&s.shell_page);
 key(&s,281);assert(s.active==0&&s.order[3]==0);
 Rect r=s.window[0].r;
 e=(GuiEvent){.type=GUI_BUTTON,.x=r.x+40,.y=r.y+128,.buttons=1};
 assert(scene_event(&s,&e)==ACT_CALCULATOR);
 mouse(&s,GUI_BUTTON,e.x,e.y,0);e.x=r.x+190;
 assert(scene_event(&s,&e)==ACT_CLOCK);
 mouse(&s,GUI_BUTTON,e.x,e.y,0);e.x=r.x+40;e.y=r.y+164;
 assert(scene_event(&s,&e)==ACT_SHELL);
 mouse(&s,GUI_BUTTON,e.x,e.y,0);e.y=r.y+236;assert(scene_event(&s,&e)==ACT_SHELL32);
 mouse(&s,GUI_BUTTON,e.x,e.y,0);
 scene_focus(&s,2);Rect original=s.window[2].r;
 mouse(&s,GUI_BUTTON,original.x+original.w-70,original.y+12,1);
 mouse(&s,GUI_BUTTON,original.x+original.w-70,original.y+12,0);
 Rect maximized=s.window[2].r;
 assert(maximized.w==width-16&&maximized.h<=520&&s.task[0].restored.w==original.w);
 mouse(&s,GUI_BUTTON,maximized.x+maximized.w-70,maximized.y+12,1);
 mouse(&s,GUI_BUTTON,maximized.x+maximized.w-70,maximized.y+12,0);
 r=s.window[2].r;assert(r.x==original.x&&r.y==original.y&&r.w==original.w&&r.h==original.h);
 for(int mode=2;mode<=7;mode++){
  GuiEvent menu={.type=GUI_KEY,.key=11,.buttons=KG_MOD_SHIFT|KG_MOD_CTRL};
  scene_event(&s,&menu);key(&s,'d');assert(s.shell_page==SHELL_DESKTOP);
  key(&s,'0'+mode);
  Rect q=s.window[2].r;
  assert(s.task[0].placement==mode&&q.w==(width-24)/2);
  assert(q.h==(mode<4?height-80:(height-88)/2));
  assert(q.x==((mode&1)?width-8-q.w:8)&&q.y==(mode>=6?height-40-q.h:40));
  WindowLayout saved={0};layout_validate(&saved);
  assert(layout_remember(&saved,&s,2,"TEST.EXE")&&layout_validate(&saved));
  place_window(&s,2,0);
  assert(layout_restore(&saved,&s,2,"TEST.EXE")&&s.task[0].placement==mode);
  place_window(&s,2,0);
  assert(!memcmp(&original,&s.window[2].r,sizeof original));
 }
 for(unsigned transition=0;transition<3;transition++){
  Rect frame=s.window[2].r;
  mouse(&s,GUI_BUTTON,frame.x+frame.w-106,frame.y+12,1);
  mouse(&s,GUI_BUTTON,frame.x+frame.w-106,frame.y+12,0);
  if(!transition)assert(s.task[0].placement==2&&s.window[2].r.x==8);
  else if(transition==1)assert(s.task[0].placement==3&&s.window[2].r.x+s.window[2].r.w==width-8);
  else assert(s.task[0].placement==0&&s.window[2].r.x==original.x);
 }
 s.task[0].shell=1;
 e=(GuiEvent){.type=GUI_BUTTON,.x=r.x+230,.y=r.y+r.h-16,.buttons=1};
 assert(scene_event(&s,&e)==ACT_KEY&&s.key==3);
 e.buttons=0;scene_event(&s,&e);
 s.task[0].command=1;e.x=r.x+292;e.buttons=1;
 assert(scene_event(&s,&e)==ACT_KEY&&s.key==27);
 e.buttons=0;scene_event(&s,&e);s.task[0].command=s.task[0].shell=0;
 /* Client controls remain usable at the minimum size. Text windows keep
  * their previous smaller minimum, including a final motion on release. */
 scene_focus(&s,2);r=s.window[2].r;
 mouse(&s,GUI_BUTTON,r.x+r.w-8,r.y+r.h-8,1);
 assert(s.resize==3);mouse(&s,GUI_BUTTON,r.x+100,r.y+100,0);
 assert(!s.resize&&s.window[2].r.w==360&&s.window[2].r.h==232);
 scene_focus(&s,3);r=s.window[3].r;
 mouse(&s,GUI_BUTTON,r.x+r.w-8,r.y+r.h-8,1);
 mouse(&s,GUI_BUTTON,r.x+100,r.y+100,0);
 assert(!s.resize&&s.window[3].r.h==208);
}
static void four(int width,int height){
 Scene s;scene_init(&s,width,height);scene_slots(&s,4);assert(s.slots==4&&s.window[1].r.h==224);
 for(int i=0;i<4;i++){
  GuiEvent e={.type=GUI_BUTTON,.x=width-360+i*56+24,.y=15,.buttons=1};assert(scene_event(&s,&e)==ACT_NEW&&s.slot==i&&s.active==i+2&&s.order[5]==i+2);
  e.buttons=0;scene_event(&s,&e);
 }
 for(int i=0;i<4;i++){int step=(width-300)/4;mouse(&s,GUI_BUTTON,300+i*step+20,height-16,1);mouse(&s,GUI_BUTTON,300+i*step+20,height-16,0);assert(s.active==i+2);}
 GuiEvent4 timer={.base={.type=GUI_TIMER,.states={1,2},.counters={10,20}},.extra_states={3,4},.extra_counters={30,40}};
 assert(scene_event4(&s,&timer)==ACT_NONE&&s.states[3]==4&&s.counters[2]==30);
 scene_focus(&s,5);key(&s,16);assert(s.slot==3);scene_close(&s,5);assert(s.active!=5&&!s.window[5].open);
}
static void shell_and_layout(void){
 Scene s;scene_init(&s,800,600);
 mouse(&s,GUI_BUTTON,40,16,1);mouse(&s,GUI_BUTTON,40,16,0);
 assert(s.shell_page==SHELL_KUMA);
 key(&s,11);assert(s.shell_page==SHELL_SEARCH);
 for(const char *q="kgclock";*q;q++)key(&s,*q);
 assert(shell_count(&s)==1&&shell_item(&s,0)==ACT_CLOCK);
 GuiEvent enter={.type=GUI_KEY,.key=13};
 assert(scene_event(&s,&enter)==ACT_CLOCK&&s.shell_page==SHELL_CLOSED);
 scene_focus(&s,2);scene_focus(&s,3);
 GuiEvent alt_tab={.type=GUI_KEY,.key=9,.buttons=KG_MOD_ALT};
 assert(scene_event(&s,&alt_tab)==ACT_NOTICE_INPUT&&s.shell_page==SHELL_SWITCH);
 GuiEvent timer={.type=GUI_TIMER};scene_event(&s,&timer);
 assert(!s.shell_page&&s.active==2);
 GuiEvent keys={.type=GUI_KEY,.key=11,.buttons=KG_MOD_SHIFT|KG_MOD_CTRL};
 assert(scene_event(&s,&keys)==ACT_NOTICE_INPUT&&s.shell_page==SHELL_KUMA);
 key(&s,27);
 keys.key=258;keys.buttons=KG_MOD_ALT;scene_event(&s,&keys);
 assert(s.task[0].placement==2&&s.window[2].r.x==8);
 keys.key=257;scene_event(&s,&keys);assert(!s.task[0].placement);
 s.window[2].r=(Rect){385,120,400,280};
 WindowLayout layout={0};layout_validate(&layout);
 assert(layout_remember(&layout,&s,2,"KGCALC.EXE"));
 assert(!layout_remember(&layout,&s,2,"KGCALC.EXE"));
 Scene pegc;scene_init(&pegc,640,400);
 assert(layout_restore(&layout,&pegc,3,"KGCALC.EXE"));
 assert(pegc.window[3].r.x==232&&pegc.window[3].r.y==80);
 assert(!layout_restore(&layout,&pegc,2,"KGCLOCK.EXE"));
 assert(layout_size(&layout)==624&&LAYOUT_PREFIX==624);
 layout.version=1;
 assert(layout_validate(&layout)&&layout.version==2);
 s.task[0].space_of=1;
 assert(layout_remember(&layout,&s,2,"KGCALC.EXE"));
 unsigned i=layout_index(&layout,"KGCALC.EXE");
 assert(i<LAYOUT_APPS);
 layout.apps[i].mode|=LAYOUT_REOPEN;
 layout.panes|=LAYOUT_CURRENT;
 assert(layout_validate(&layout)&&(layout.panes&LAYOUT_CURRENT));
 assert(layout_restore(&layout,&pegc,3,"KGCALC.EXE"));
 assert(pegc.task[1].space_of==1&&!pegc.task[1].placement);
 assert(!layout_remember(&layout,&s,2,"KGCALC.EXE"));
 assert(layout.apps[i].mode==(LAYOUT_SPACE|LAYOUT_REOPEN));
 layout.apps[i].mode|=LAYOUT_SPACE_HI;
 assert(layout_validate(&layout)&&layout_restore(&layout,&pegc,3,"KGCALC.EXE")&&pegc.task[1].space_of==3);
 layout.apps[i].mode=64;
 assert(layout_validate(&layout)&&!layout_restore(&layout,&pegc,3,"KGCALC.EXE"));
 layout.version=99;
 assert(!layout_validate(&layout)&&!layout.panes);
 layout.session=SESSION_MAGIC;layout.count=1;
 layout_capture_app(&layout.windows[0].app,&s,2,"KGEDIT.EXE");
 assert(layout_size(&layout)==624&&layout_valid_session(&layout));
 strcpy(layout.windows[0].path,"DOCS\\TEXT.TXT");
 assert(layout_size(&layout)==sizeof layout&&layout_valid_session(&layout));
 layout.windows[0].path[0]=0;
 layout.count=2;
 s.task[0].space_of=3;
 place_window(&s,2,2);
 layout_capture_app(&layout.windows[1].app,&s,2,"KGEDIT.EXE");
 assert(layout_size(&layout)==sizeof layout&&layout_valid_session(&layout));
 layout_apply_app(&layout.windows[0].app,&pegc,2);
 layout_apply_app(&layout.windows[1].app,&pegc,3);
 assert(pegc.task[0].space_of==1&&pegc.task[0].placement==0);
 assert(pegc.task[1].space_of==3&&pegc.task[1].placement==2);
 strcpy(layout.windows[1].path,"..\\BAD.TXT");assert(!layout_valid_session(&layout));
 strcpy(layout.windows[1].path,"OTHER.BMP");assert(!layout_valid_session(&layout));
 strcpy(layout.windows[1].path,"OTHER.TXT");assert(layout_valid_session(&layout));
 layout.windows[1].app.mode=64;assert(!layout_valid_session(&layout));
 layout.windows[1].app.mode=1;layout.count=LAYOUT_APPS+1;assert(!layout_valid_session(&layout));
}
static void document_history(void){
 Scene s;scene_init(&s,640,400);s.shell_page=SHELL_RECENT;
 ShellDocument doc={.path="DOCS\\FIRST.TXT"};
 assert(shell_accept_document(&s,&doc));
 GuiEvent pin={.type=GUI_KEY,.key=16};
 assert(shell_key(&s,&pin)==ACT_HISTORY_CHANGED&&shell_pinned(&s,shell_item(&s,0)));
 for(unsigned i=0;i<12;i++){
  ShellDocument next={.path="DOC00.TXT"};
  next.path[3]='0'+i/10;next.path[4]='0'+i%10;
  assert(shell_accept_document(&s,&next));
 }
 assert(s.history.document_count==SHELL_DOC_LIMIT);
 assert(!strcmp(shell_label(&s,0),"FIRST.TXT")&&shell_pinned(&s,shell_item(&s,0)));
 assert(!strcmp(shell_label(&s,1),"DOC11.TXT"));
 ShellDocument bad={.path="..\\WORK.TXT"};
 assert(!shell_accept_document(&s,&bad));
 s.history.version=1;
 assert(shell_history_valid(&s.history));
 shell_follow_move(&s,"docs","ARCHIVE\\NEW");
 assert(!strcmp(shell_document(&s,shell_item(&s,0))->path,"ARCHIVE\\NEW\\FIRST.TXT"));
 assert(shell_pinned(&s,shell_item(&s,0)));
 shell_follow_move(&s,"ARCHIVE\\NEW\\FIRST.TXT","ARCHIVE\\NEW\\RENAMED.TXT");
 assert(!strcmp(shell_label(&s,0),"RENAMED.TXT"));
 assert(shell_pinned(&s,shell_item(&s,0))&&shell_history_valid(&s.history));
 GuiEvent forget={.type=GUI_KEY,.key=264};
 assert(shell_key(&s,&forget)==ACT_HISTORY_CHANGED&&s.history.document_count==SHELL_DOC_LIMIT-1);
 assert(!strcmp(shell_label(&s,0),"DOC11.TXT"));
 s.history.documents[0]=bad;
 assert(!shell_history_valid(&s.history));
}
static void background_damage(void){
 Scene s;scene_init(&s,800,600);
 s.window[0].r=(Rect){20,40,80,96};s.window[1].r=(Rect){100,40,80,96};
 s.window[2].open=1;s.window[2].r=(Rect){20,40,160,96};
 s.window[3].open=1;s.window[3].r=(Rect){480,320,100,100};
 s.damage_count=0;
 scene_window_damage(&s,2,s.window[2].r); /* covered by two higher roots */
 assert(!s.damage_count&&s.suppressed==1);
 s.window[1].hidden=1;
 scene_window_damage(&s,2,s.window[2].r);
 assert(s.damage_count==1&&s.damage[0].x==100&&s.damage[0].w==80&&s.suppressed==1);
 s.damage_count=0;
 scene_window_damage(&s,1,s.window[1].r);
 s.window[2].hidden=OTHER_SPACE;
 scene_window_damage(&s,2,s.window[2].r);
 assert(!s.damage_count&&s.suppressed==3);
 s.window[2].hidden=0;
 scene_focus(&s,2);
 assert(s.active==2&&s.damage_count==2); /* raised root and taskbar */
 for(unsigned n=0;n<s.damage_count;n++)assert(s.damage[n].y>=568||s.damage[n].x+s.damage[n].w<=186);
 s.damage_count=0;
 scene_window_damage(&s,2,s.window[2].r);
 assert(s.damage_count==1&&s.damage[0].w==160);
}
static void occlusion(void){
 background_damage();
 Rect r={2,3,12,9},out[4];
 assert(scene_covers(r,r));
 for(int x=-2;x<=16;x++)for(int y=0;y<=14;y++){
  Rect band={x,y,4,3};
  assert(scene_covers(r,band)==(scene_subtract(band,r,out)==0));
 }
 assert(!scene_subtract(r,r,out));
 assert(scene_subtract(r,(Rect){14,4,3,2},out)==1&&out[0].w==12);
 Rect cover={5,5,3,4};
 assert(scene_subtract(r,cover,out)==4);
 for(int y=r.y;y<r.y+r.h;y++)for(int x=r.x;x<r.x+r.w;x++){
  int hits=0;for(unsigned i=0;i<4;i++)hits+=x>=out[i].x&&x<out[i].x+out[i].w&&y>=out[i].y&&y<out[i].y+out[i].h;
  assert(hits==!(x>=5&&x<8&&y>=5&&y<9));
 }
}
#include "desktop/policy.h"
static void desktop_parts(void){
 Rect r=intersect((Rect){1,2,10,20},(Rect){5,5,20,4});
 assert(r.x==5&&r.y==5&&r.w==6&&r.h==4);
 assert(!intersect(r,(Rect){11,5,3,3}).w);
 assert(point_in(r,5,5)&&!point_in(r,11,5)&&!point_in(r,9,9));
 assert(limit(1,8,50)==8&&limit(72,8,50)==50);
 char label[8];
 task_ratio(label,3,10);assert(!strcmp(label,"3/10"));
 task_ratio(label,144,256);assert(!strcmp(label,"144/256"));

 Rect parts[VISIBLE_PARTS],next[VISIBLE_PARTS];
 for(unsigned i=0;i<VISIBLE_PARTS;i++)parts[i]=(Rect){0,0,100,100};
 assert(visible_fragments(parts,1,(Rect){10,10,20,20},next)==4);
 assert(visible_fragments(parts,VISIBLE_PARTS,(Rect){10,10,20,20},next)>VISIBLE_PARTS);
 GuiWindow root={.r={600,390,200,200},.open=1};
 Rect child=child_bounds(&root,(Rect){0,0,100,100},640,400);
 assert(child.x+child.w==632&&child.y+child.h==360);
 root.hidden=1;assert(!child_bounds(&root,r,640,400).w);
 char digits[2];two_digits(digits,7);assert(digits[0]=='0'&&digits[1]=='7');
}
#include "registry-data.h"
enum {TEST_BYTES=8+12*sizeof(ShellApp)};
static void sign_catalog(unsigned char *b,unsigned size){
 unsigned hash=2166136261u;
 for(unsigned j=0;j<size-4;j++)hash=(hash^b[j])*16777619u;
 for(unsigned j=0;j<4;j++)b[size-4+j]=hash>>(8*j);
}
static void registration(void){
 unsigned char data[TEST_BYTES]="KGA1";
 ShellApp extra={11,4,1,0,"Writer","Writer","WRITE.EXE"};
 memcpy(data+4,defaults,11*sizeof extra);
 for(unsigned i=0;i<11;i++)data[4+i*sizeof extra]=i;
 unsigned offset=4+11*sizeof extra;
 memcpy(data+offset,&extra,sizeof extra);sign_catalog(data,sizeof data);
 assert(!registry_install(data,sizeof data)&&registry_count()==12);
 assert(launcher_count()==13&&scene_launcher_action(12)==ACT_EXTRA);
 Rect b=scene_launcher_button(12);
 assert(b.x+b.w<=332&&b.x>=scene_launcher_button(11).x+scene_launcher_button(11).w);
 Scene s;scene_init(&s,640,400);shell_search(&s);
 strcpy(s.shell_query,"writ");
 assert(shell_count(&s)==1&&shell_item(&s,0)==ACT_EXTRA);
 assert(registry_handler(0,1)==shell_app(ACT_EXTRA)&&!registry_handler(1,1));
 ShellDocument d={.path="NOTE.TXT"};
 shell_choose(&s,&d);assert(shell_count(&s)==2);
 key(&s,257);
 assert(shell_key(&s,&(GuiEvent){.type=GUI_KEY,.key=13})==ACT_OPEN_WITH);
 assert(s.pending_action==ACT_EXTRA&&!strcmp(s.pending_document.path,d.path));
 shell_choose(&s,&d);key(&s,27);assert(!s.shell_page);
 assert(registry_install(data,sizeof data-1)==-22&&!shell_app(ACT_EXTRA));
 data[offset]=0;sign_catalog(data,sizeof data);assert(registry_install(data,sizeof data)==-22);
 data[offset]=11;data[offset+1]=255;sign_catalog(data,sizeof data);assert(registry_install(data,sizeof data)==-22);
 data[offset+1]=0;data[offset+48]='/';sign_catalog(data,sizeof data);assert(registry_install(data,sizeof data)==-22);
 data[offset+48]='W';assert(registry_install(data,sizeof data)==-22);
 ShellHistory saved={.version=1,.recent_apps=2,.app_recent={11,3},.document_count=1,.documents={d}};
 assert(shell_restore_history(&s,&saved)&&s.history.recent_apps==1&&s.history.app_recent[0]==3);
 assert(s.history.document_count==1);
 assert(registry_handler(0,0)==shell_app(ACT_EDITOR)&&registry_handler(1,0)==shell_app(ACT_IMAGE));
}
static void tap_shell(Scene *s,int x,int y){
 mouse(s,GUI_BUTTON,x,y,1);mouse(s,GUI_BUTTON,x,y,0);
}
static void many_tasks(int width,int height){
 Scene s;scene_init(&s,width,height);
 GuiWindow rows[K386_SLOT_LIMIT+2];int order[K386_SLOT_LIMIT+2];
 SceneSlot task[K386_SLOT_LIMIT];
 scene_window_store(&s,rows,order,task,K386_SLOT_LIMIT+2);
 s.dynamic=2;scene_slots(&s,8);
 for(int i=2;i<10;i++)scene_focus(&s,i);
 assert(dos_slots(&s)==2&&scene_task_step(&s)==(width-300)/8);
 tap_shell(&s,200,15);assert(s.shell_page==SHELL_TASKS&&shell_count(&s)==8);
 key(&s,259);assert(s.shell_top==6);
 key(&s,258);assert(!s.shell_top);
 tap_shell(&s,260,74);assert(s.shell_top==6);
 tap_shell(&s,100,109);assert(s.active==8&&!s.shell_page);
 scene_close(&s,3);
 scene_space(&s,1,1);scene_space(&s,0,0);
 s.task[0].task_group=s.task[2].task_group=1;
 assert(task_position(&s,7)==4&&task_position(&s,8)==5);
 tap_shell(&s,310+4*scene_task_step(&s),height-16);assert(s.active==9);
 tap_shell(&s,310,height-16);assert(s.active==2);
 tap_shell(&s,310,height-16);assert(s.active==4);
 scene_slots(&s,K386_SLOT_LIMIT);scene_focus(&s,14);scene_focus(&s,2);
 tap_shell(&s,200,15);
 key(&s,258);assert(s.shell_top==(K386_SLOT_LIMIT-1)/SHELL_ROWS*SHELL_ROWS);
 scene_focus(&s,34);scene_focus(&s,2);
 s.task[0].task_group=s.task[32].task_group=1;
 assert(task_position(&s,33)==task_position(&s,32));
 scene_close(&s,34);s.task[32].task_group=0;
 scene_focus(&s,92);s.task[90].task_group=1;
 assert(task_active(&s,0)&&!task_active(&s,2)&&task_position(&s,91)==task_position(&s,90));
 scene_close(&s,92);s.task[90].task_group=s.task[0].task_group=0;
 key(&s,259);assert(!s.shell_top);
 for(unsigned i=1;i<=2;i++){key(&s,259);assert(s.shell_top==i*SHELL_ROWS);}
 tap_shell(&s,100,109);assert(s.active==14);
 tap_shell(&s,200,15);
 assert(shell_key(&s,&(GuiEvent){.type=GUI_KEY,.key='m'})==ACT_RECLAIM);
 scene_close(&s,14);
 s.last_focus[1]=92;s.drag=93;s.task_menu=93;s.task_target=90;s.shell_page=SHELL_END;
 scene_trim(&s,8);
 assert(s.last_focus[1]==-1&&!s.drag&&!s.task_menu&&s.shell_page==SHELL_TASKS);
 assert(s.slots==8&&!s.shell_top&&s.shell_selected<8);
 unsigned seen=0;
 for(int i=0;i<10;i++){assert((unsigned)s.order[i]<10);seen|=1u<<s.order[i];}
 assert(seen==1023);
 assert(shell_key(&s,&(GuiEvent){.type=GUI_KEY,.key='D'})==ACT_MORE_DOS&&!s.shell_page);
 scene_slots(&s,13);assert(s.slots==13&&s.order[0]==14);
 s.dynamic=6;scene_trim(&s,6);
 assert(s.dynamic==6&&dos_slots(&s)==4);
 shell_tasks(&s);tap_shell(&s,80,280);assert(s.active==7);
 scene_close(&s,7);scene_trim(&s,4);assert(s.dynamic==4);
}
static void task_manager(void){
 Scene s;scene_init(&s,640,400);
 tap_shell(&s,450,105);
 assert(s.shell_page==SHELL_TASKS&&shell_count(&s)==2);
 tap_shell(&s,270,144);assert(s.shell_page==SHELL_TASKS);
 s.task[1].task_generation=5;tap_shell(&s,270,144);
 assert(s.shell_page==SHELL_END&&s.task_expected==5&&s.shell_selected==1);
 tap_shell(&s,270,108);assert(s.shell_page==SHELL_END&&s.shell_selected==1);
 key(&s,13);assert(s.shell_page==SHELL_TASKS);
 key(&s,257);key(&s,'e');s.task[1].task_generation=6;
 key(&s,256);key(&s,13);assert(s.shell_page==SHELL_TASKS);
 tap_shell(&s,270,144);key(&s,256);
 assert(shell_key(&s,&(GuiEvent){.type=GUI_KEY,.key=13})==ACT_TASK_END);
 assert(!s.shell_page&&s.slot==1&&s.task_expected==6);
 /* A fault during a confirmation must not turn Cancel into End. */
 shell_tasks(&s);tap_shell(&s,270,144);s.task[1].faulted=1;
 key(&s,13);assert(s.shell_page==SHELL_TASKS);
 tap_shell(&s,270,144);
 assert(s.shell_page==SHELL_END&&s.shell_selected==2&&shell_count(&s)==3);
 assert(!strcmp(shell_label(&s,0),"Run (no args)")&&!strcmp(shell_label(&s,1),"End task")&&!strcmp(shell_label(&s,2),"Cancel"));
 tap_shell(&s,270,144);tap_shell(&s,270,108);assert(s.shell_selected==2&&s.shell_page==SHELL_END);
 key(&s,13);assert(s.shell_page==SHELL_TASKS);
 tap_shell(&s,270,144);s.task[1].task_generation++;
 tap_shell(&s,80,110);assert(s.shell_page==SHELL_TASKS);
 key(&s,257);key(&s,'e');key(&s,9);
 assert(shell_key(&s,&(GuiEvent){.type=GUI_KEY,.key=13})==ACT_TASK_RECOVER);
 assert(!s.shell_page&&s.slot==1&&s.task_expected==7);
 shell_tasks(&s);tap_shell(&s,270,144);
 assert(scene_event(&s,&(GuiEvent){.type=GUI_BUTTON,.x=80,.y=144,.buttons=1})==ACT_TASK_END);
 assert(!s.shell_page&&s.slot==1&&s.task_expected==7);
}
static void centers(void){
 Scene s;scene_init(&s,640,400);
 unsigned char data[REGISTRY_MAX]="KGA1";
 for(unsigned i=0;i<20;i++){
  ShellApp app=defaults[i<11?i:i==19?4:0];
  app.action=i;
  memcpy(data+4+i*sizeof app,&app,sizeof app);
 }
 sign_catalog(data,sizeof data);
 assert(!registry_install(data,sizeof data)&&registry_count()==20);
 s.history.version=1;
 for(unsigned i=0;i<20;i++)shell_record_launch(&s,registry_at(i)->action);
 assert(s.history.recent_apps==12&&s.history.app_recent[11]==8&&shell_history_valid(&s.history));
 tap_shell(&s,42,16);tap_shell(&s,275,75);
 assert(s.shell_page==SHELL_APPS&&shell_count(&s)==20);
 key(&s,256);key(&s,16);
 assert(s.app_pins==(1u<<19));
 key(&s,259);assert(s.shell_page==SHELL_TXT&&shell_count(&s)==2);
 tap_shell(&s,100,144);
 assert(shell_default(&s,0)==registry_at(19));
 key(&s,259);key(&s,13);assert(shell_default(&s,1)==registry_at(5));
 unsigned saved=shell_settings(&s);
 key(&s,13);assert(!shell_default(&s,1));
 shell_restore_settings(&s,1);assert(s.app_pins==1&&!shell_default(&s,0));
 shell_restore_settings(&s,saved);
 assert(shell_settings(&s)==saved&&shell_default(&s,0)==registry_at(19));
 assert(registry_install(data,sizeof data+1)<0);
 shell_restore_settings(&s,saved);
 assert(!s.app_pins&&!shell_default(&s,0)&&shell_default(&s,1)==registry_at(5));
 shell_restore_settings(&s,6u<<20);assert(!shell_default(&s,0));
 key(&s,27);
 for(unsigned i=0;i<14;i++)scene_notice_set(&s,i==13?GN_COPIED:GN_SAVED);
 scene_notice_set(&s,GN_NONE);tap_shell(&s,302,16);
 assert(s.shell_page==SHELL_NOTICES&&shell_unread(&s)==12&&s.notices[0]==GN_COPIED);
 key(&s,13);key(&s,13);assert(shell_unread(&s)==11);
 tap_shell(&s,270,108);assert(s.notice_count==11&&shell_unread(&s)==11);
 tap_shell(&s,260,74);assert(s.shell_top==6);
 tap_shell(&s,80,108);assert(shell_unread(&s)==10);
 for(unsigned i=0;i<12;i++)key(&s,264);
 assert(!shell_count(&s)&&!s.shell_selected&&!s.shell_top);
}
static void desktop_controls(int width,int height){
 Scene s;scene_init(&s,width,height);
 assert(!shell_status_y(&s)&&shell_taskbar(&s).y==height-32);
 assert(shell_shortcut(&s,0)<0);
 shell_search(&s);
 assert(shell_key(&s,&(GuiEvent){.key=16})==ACT_PIN_CHANGED);
 key(&s,27);
 assert(shell_shortcut(&s,0)==ACT_CALCULATOR&&shell_shortcut(&s,1)<0);
 GuiEvent tap={.type=GUI_BUTTON,.x=24,.y=65,.buttons=1};
 assert(scene_event(&s,&tap)==ACT_CALCULATOR);
 mouse(&s,GUI_BUTTON,24,65,0);
 s.window[1].r.x=8;s.window[1].r.y=40;
 assert(scene_event(&s,&tap)!=ACT_CALCULATOR&&s.active==1);
 mouse(&s,GUI_BUTTON,24,65,0);
 for(unsigned flag=0;flag<4;flag++){
  s.task_top=flag&1;s.task_large=flag>>1;
  Rect bar=shell_taskbar(&s);
  assert(bar.h==(flag&2?40:32)&&bar.y==(flag&1?0:height-bar.h));
  int y=shell_status_y(&s);
  assert(y==(flag&1?height-32:0));
  int edge=s.task_top?bar.h-2:bar.y+2;
  tap_shell(&s,24,edge);assert(!s.active);
  tap_shell(&s,160,edge);assert(s.active==1);
  shell_context(&s,-1,edge);assert(s.shell_page==SHELL_SWITCH);key(&s,27);
  tap_shell(&s,32,y+15);assert(s.shell_page==SHELL_KUMA);key(&s,27);
  tap_shell(&s,200,y+15);assert(s.shell_page==SHELL_TASKS);key(&s,27);
  tap_shell(&s,notice_button(&s).x+15,y+15);assert(s.shell_page==SHELL_NOTICES);key(&s,27);
  assert(scene_event(&s,&(GuiEvent){.type=GUI_BUTTON,.x=width-40,.y=y+12,.buttons=1})==ACT_EXIT);
  mouse(&s,GUI_BUTTON,width-40,y+12,0);
 }
}
static void resident_tray(int width,int height){
 Scene s;scene_init(&s,width,height);
 unsigned count=999;
 assert(!shell_resident(&s,&count)&&!count);
 scene_focus(&s,2);s.task[0].graphical=1;
 scene_space(&s,3,0);
 assert(!shell_resident(&s,&count)&&!count); /* D1 is hidden, not minimized */
 scene_focus(&s,3);s.task[1].graphical=1;
 Rect b=scene_title_control(s.window[3].r,0);
 tap_shell(&s,b.x+12,b.y+10);
 assert(shell_resident(&s,&count)==3&&count==1);
 scene_space(&s,0,0);
 b=scene_title_control(s.window[2].r,0);tap_shell(&s,b.x+12,b.y+10);
 assert(shell_resident(&s,&count)==2&&count==2);
 shell_notice(&s,GN_SAVED);
 tap_shell(&s,120,height-16);
 assert(s.active==2&&!s.space&&!s.window[2].hidden&&shell_unread(&s)==1);
 assert(shell_resident(&s,&count)==3&&count==1);
 tap_shell(&s,120,height-16);
 assert(s.active==3&&s.space==3&&!s.window[3].hidden&&!shell_resident(&s,0));
 tap_shell(&s,120,height-16);assert(s.active==0); /* Welcome fills the gap */
 s.window[3].hidden=1;s.damage_count=0;
 scene_close(&s,3);
 Rect tray=resident_button(&s);int damaged=0;
 for(unsigned i=0;i<s.damage_count;i++){
  Rect r=s.damage[i];
  if(r.x<=tray.x&&r.x+r.w>=tray.x+tray.w&&r.y+r.h>=height)damaged=1;
 }
 assert(damaged&&!shell_resident(&s,0));
}
static void switcher(int width,int height){
 Scene s;scene_init(&s,width,height);
 scene_focus(&s,2);scene_focus(&s,3);
 shell_context(&s,2,78);
 assert(s.shell_page==SHELL_DESKTOP&&s.active==2);
 key(&s,27);
 shell_context(&s,-1,height-10);
 assert(s.shell_page==SHELL_SWITCH&&shell_item(&s,1)==3);
 Rect card=switch_card(1);
 tap_shell(&s,card.x+5,card.y+5);
 assert(!s.shell_page&&s.active==3);
 shell_context(&s,-1,37);
 assert(s.shell_page==SHELL_KUMA);
 key(&s,'w');key(&s,259);key(&s,13);
 assert(!s.shell_page&&s.active==2);
 shell_context(&s,-1,height-1);
 tap_shell(&s,145,74); /* no accidental activation between toolbar and grid */
 assert(s.shell_page==SHELL_SWITCH);key(&s,27);
}
static void workspaces(int width,int height){
 Scene s;scene_init(&s,width,height);
 scene_focus(&s,2);s.task[0].graphical=1;
 tap_shell(&s,s.window[1].r.x+25,100);
 assert(s.active==2&&!s.shell_page);
 scene_focus(&s,3);
 Rect before=s.window[3].r;
 tap_shell(&s,42,16);key(&s,'d');tap_shell(&s,202,46);
 assert(s.space==1&&s.active==3&&s.window[2].hidden==OTHER_SPACE&&!s.window[3].hidden);
 assert(!memcmp(&s.window[3].r,&before,sizeof before));
 s.shell_page=SHELL_SWITCH;
 assert(shell_count(&s)==3&&shell_item(&s,0)==3);
 key(&s,27);
 tap_shell(&s,230,height-16);
 assert(!s.space&&s.active==2&&!s.window[2].hidden&&s.window[3].hidden==OTHER_SPACE);
 tap_shell(&s,42,16);key(&s,'2');
 assert(s.space==1&&s.active==3);
 s.window[3].hidden=1;scene_focus(&s,0);
 scene_space(&s,0,0);assert(s.window[3].hidden==3);
 scene_space(&s,1,0);assert(s.window[3].hidden==1);
 shell_tasks(&s);key(&s,'h');assert(s.timeline);
 tap_shell(&s,200,46);assert(!s.timeline);
 tap_shell(&s,80,108);assert(!s.space&&s.active==2);
 scene_close(&s,3);scene_focus(&s,3);
 assert(!s.space&&!s.task[1].space_of&&!s.window[3].hidden);
 tap_shell(&s,42,16);key(&s,'8');assert(s.space==3&&s.task[1].space_of==3);
 tap_shell(&s,42,16);key(&s,'1');assert(s.window[3].hidden==OTHER_SPACE);
 tap_shell(&s,42,16);key(&s,'4');assert(s.active==3);
 scene_notice_tick(&s,100);tap_shell(&s,before.x+30,before.y+10);
 scene_notice_tick(&s,10000);tap_shell(&s,before.x+30,before.y+10);
 assert(s.task[1].placement==1);
 tap_shell(&s,42,16);key(&s,'z');scene_focus(&s,0);assert(s.above==3&&s.order[3]==3);
 scene_close(&s,3);assert(!s.above);
}
static void meter_samples(void){
 TaskMeter m={0};
 GuiSessionView v={.state=1,.generation=1,.cpu_ticks=17};
 task_sample(&m,&v,0xffffff-153599,768);
 assert(!m.valid);
 v.cpu_ticks+=76800;
 task_sample(&m,&v,153599,768);assert(!m.valid);
 task_sample(&m,&v,153600,768);assert(m.valid&&m.percent==25);
 task_sample(&m,&v,460800,768);assert(m.valid&&!m.percent);
 v.cpu_ticks+=400000;task_sample(&m,&v,768000,768);assert(m.percent==100);
 assert(m.count==3&&m.load[0]==25&&m.memory[1]==768);
 v.generation++;task_sample(&m,&v,1075200,768);assert(!m.valid&&!m.count);
 v.cpu_ticks=~0u;task_sample(&m,&v,1382400,768);assert(!m.valid);
 v.state=0;task_sample(&m,&v,1689600,768);assert(!m.started);
 v.state=1;v.cpu_ticks=0;
 for(unsigned i=0;i<=TASK_SAMPLES+4;i++)task_sample(&m,&v,i*307200,100+i);
 assert(m.count==TASK_SAMPLES&&m.next==4&&m.memory[3]==124&&m.memory[4]==105);
}
static void drag_layout(int width,int height){
 Scene s;scene_init(&s,width,height);scene_focus(&s,2);
 s.task[0].graphical=1;
 Rect original=s.window[2].r;
 mouse(&s,GUI_BUTTON,original.x+96,original.y+12,1);
 mouse(&s,GUI_MOTION,14,height/2,1);
 assert(s.preview.w==(width-24)/2&&s.preview.h==height-80);
 mouse(&s,GUI_BUTTON,14,height/2,0);
 assert(s.task[0].placement==2&&!s.preview.w&&!s.drag);
 mouse(&s,GUI_BUTTON,104,52,1);
 mouse(&s,GUI_BUTTON,width-12,height-16,0);
 assert(s.task[0].placement==7);
 Rect r=s.window[2].r,c=app_canvas(&s,0);
 assert(c.w==(width==640?344:372)&&c.h==(width==640?168:192));
 assert(pan_available(&s,0,1)==(width==640)&&pan_available(&s,0,3)==(width==640));
 for(int i=0;i<4;i++){
  mouse(&s,GUI_BUTTON,r.x+250,r.y+r.h-18,1);
  mouse(&s,GUI_BUTTON,r.x+250,r.y+r.h-18,0);
 }
 assert(!pan_available(&s,0,3)&&pan_available(&s,0,2)==(width==640));
 mouse(&s,GUI_BUTTON,r.x+96,r.y+12,1);
 mouse(&s,GUI_BUTTON,r.x+96,r.y+12,0);
 assert(s.task[0].placement==7);
 place_window(&s,2,0);
 assert(!memcmp(&s.window[2].r,&original,sizeof original)&&!s.task[0].pan_y);
}
static void memory_pressure(void){
 Scene s;scene_init(&s,640,400);shell_tasks(&s);
 Rect panel=shell_panel(&s);
 assert(panel.y+panel.h>=350&&panel.y+panel.h<=s.height-32);
 GuiStatus status={.free_kib=696,.largest_kib=348};
 assert(shell_block_share(&status)==50);
 assert(shell_image_room(&status,100,2,10,48)==10);
 assert(shell_image_room(&status,100,2,10,256)==2);
 assert(shell_image_room(&status,100,2,10,349)==0);
 assert(shell_image_room(&status,4,0,10,48)==0);
 assert(shell_image_room(&status,100,2,10,0)==0);
 assert(shell_app_room(&status,24,2,10)==6);
 assert(shell_app_room(&status,4,2,10)==2);
 assert(shell_app_room(&status,5,2,10)==3);
 assert(shell_app_room(&status,128,2,10)==6);
 assert(shell_app_room(&status,128,2,0)==2);
 status.largest_kib=95;
 assert(shell_app_room(&status,128,2,10)==0);
 status.largest_kib=96;
 assert(shell_app_room(&status,0,1,2)==1);
 status.free_kib=65535;status.largest_kib=65534;
 assert(shell_block_share(&status)==99);
 status.largest_kib++;
 assert(shell_block_share(&status)==100);
 status.free_kib=status.largest_kib=0;
 assert(shell_block_share(&status)==~0u&&shell_app_room(&status,8,1,2)==0);
 status.free_kib=status.largest_kib=~0u;
 assert(shell_block_share(&status)==~0u&&shell_app_room(&status,8,1,2)==~0u);
}
static void external_catalog(void){
 Scene s;scene_init(&s,640,400);
 static PackageEntry pkg[260];
 for(unsigned i=0;i<260;i++){
  PackageEntry *p=pkg+i;
  strcpy(p->status.name,"KX000000");
  p->status.name[5]+=(i/100)%10;p->status.name[6]+=(i/10)%10;p->status.name[7]+=i%10;
  p->status.exists=3;strcpy(p->meta.extension,"CSV");registry_describe(p,i);
 }
 registry_publish(pkg,260);
 assert(registry_limit()==280&&package_count()==262);
 assert(registry_nth(270)==&pkg[259].app);
 shell_search(&s);strcpy(s.shell_query,"KX000259");
 int action=shell_item(&s,0);assert(action==ACT_CALCULATOR+279&&shell_count(&s)==1);
 assert(shell_key(&s,&(GuiEvent){.key=16})==ACT_PIN_CHANGED&&shell_pinned(&s,action));
 assert(shell_app(action)==&pkg[259].app&&registry_handler(2,259)==&pkg[259].app);
 s.preferred[2]=280;assert(shell_default(&s,2)==&pkg[259].app);
 assert(shell_valid_document(&(ShellDocument){.path="TABLE.CSV",.bitmap=2}));
 assert(!shell_valid_document(&(ShellDocument){.path="TABLE.TXT",.bitmap=2}));
 shell_record_launch(&s,action);assert(s.history.app_recent[0]==279);
 unsigned id=registry_key(279);
 PackageEntry temp=pkg[0];pkg[0]=pkg[259];pkg[259]=temp;
 registry_describe(pkg,0);registry_describe(pkg+259,259);
 assert(registry_find(id)==20&&registry_key(20)==id&&registry_find(~0u)==~0u);
 pkg[0].status.exists=35;
 shell_packages(&s);s.shell_selected=2;
 assert(shell_key(&s,&(GuiEvent){.key=13})==ACT_NOTICE_INPUT&&s.shell_selected==2);
 assert(shell_count(&s)==4);
 s.shell_selected=3;assert(shell_key(&s,&(GuiEvent){.key=13})==ACT_PACKAGE_CHANGE&&s.package_operation==5);
 registry_publish(0,0);
}
static void process_tree(void){
 Scene s;scene_init(&s,640,400);shell_tasks(&s);
 s.task[0].task_generation=2;s.task[0].proc=(KpStatus){.token=8,.parent=5,.parent_slot=1};
 s.task[1].task_generation=3;s.task[1].proc=(KpStatus){.token=5};
 assert(shell_key(&s,&(GuiEvent){.key='p'})==ACT_TASK_TREE);
 shell_tree_order(&s);
 assert(shell_item(&s,0)==1&&shell_item(&s,1)==0&&s.task[0].tree_depth==1);
 s.shell_selected=1;
 assert(shell_key(&s,&(GuiEvent){.key='+'})==ACT_TASK_PRIORITY&&s.slot==0&&s.task_expected==2);
 s.task[1].proc.token=9;shell_tree_order(&s);
 assert(shell_item(&s,0)==0&&s.task[0].tree_depth==0);
}
static void packages(void){
 Scene s;scene_init(&s,640,400);
 assert(registry_available(0)&&registry_available(1)&&!registry_available(2));
 registry_packages(3);
 const ShellApp *notes=registry_package(1);
 assert(registry_nth(11)==registry_package(0)&&registry_nth(12)==notes);
 shell_record_launch(&s,notes->action);s.app_pins=1u<<(PKG_FIRST+1);
 registry_packages(2);
 assert(!registry_at(PKG_FIRST)&&registry_nth(11)==notes&&!registry_nth(12));
 assert(shell_pinned(&s,notes->action)&&s.history.app_recent[0]==PKG_FIRST+1);
 shell_restore_settings(&s,shell_settings(&s));assert(shell_pinned(&s,notes->action));
 shell_search(&s);assert(shell_item(&s,0)==notes->action);
 s.package[0]=2;s.package[1]=3;
 shell_packages(&s);
 GuiEvent enter={.key=13},up={.key=256};
 assert(shell_key(&s,&enter)==ACT_NOTICE_INPUT&&s.shell_selected==2);
 assert(shell_key(&s,&enter)==ACT_NOTICE_INPUT&&s.shell_page==SHELL_PACKAGES);
 shell_key(&s,&enter);shell_key(&s,&up);
 assert(!s.shell_selected&&shell_key(&s,&enter)==ACT_PACKAGE_CHANGE&&s.package_operation==1);
 s.shell_selected=1;shell_key(&s,&enter);shell_key(&s,&up);
 assert(shell_key(&s,&enter)==ACT_PACKAGE_CHANGE&&s.package_operation==3);
 s.package[1]=6;s.shell_selected=1;shell_key(&s,&enter);shell_key(&s,&up);
 assert(shell_key(&s,&enter)==ACT_PACKAGE_CHANGE&&s.package_operation==4);
 registry_packages(0);
}
int main(void){
 {
  Scene s;scene_init(&s,800,600);scene_focus(&s,2);
  s.above=2;s.task[0].guarded_close=1;s.damage_count=0;
  GuiEvent quit={.type=GUI_KEY,.key=283,.buttons=KG_MOD_ALT};
  assert(scene_event(&s,&quit)==ACT_END&&s.slot==0);
  assert(s.active==2&&s.above==2&&s.window[2].open&&!s.damage_count);
  Rect r=scene_title_control(s.window[2].r,1);
  GuiEvent tap={.type=GUI_BUTTON,.buttons=1,.x=r.x+5,.y=r.y+5};
  assert(scene_event(&s,&tap)==ACT_END);
  assert(s.active==2&&s.above==2&&s.window[2].open);
  s.task[0].guarded_close=0;
  assert(scene_event(&s,&quit)==ACT_END&&!s.window[2].open&&!s.above);
 }
 {
  Scene s={.width=800,.height=600};
  scene_damage(&s,(Rect){0,0,10,60});
  scene_damage(&s,(Rect){40,10,300,250});
  scene_damage(&s,(Rect){590,80,40,8});
  scene_resume_damage(&s,1,130);
  assert(s.damage_count==2&&s.damage[0].y==130&&s.damage[0].h==130&&s.damage[1].x==590);
  scene_resume_damage(&s,0,260);
  assert(s.damage_count==1&&s.damage[0].x==590);
 }
 unsigned age=0;
 for(unsigned i=0;i<29;i++)assert(!idle_tail_ready(&age,1,30));
 assert(!idle_tail_ready(&age,0,30)&&age==0);
 for(unsigned i=0;i<60;i++)assert(idle_tail_ready(&age,1,30)==(i%30==29));
 assert(shell_image_need(96)==116&&shell_image_need(0)==~0u&&shell_image_need(4101)==~0u);
 assert(trim_delay(~0u,~0u,~0u,4)==30&&trim_delay(2048,2048,32,8)==8);
 assert(trim_delay(8192,1024,32,9)==4&&trim_delay(8192,8192,31,4)==4);
 assert(trim_delay(8192,1023,64,4)==2&&trim_delay(4096,4096,15,8)==2);
 for(unsigned i=0;i<10000;i++){
  assert(!idle_tail_ready(&age,1,8));
  assert(!idle_tail_ready(&age,0,2));
  assert(!idle_tail_ready(&age,1,4));
  assert(idle_tail_ready(&age,1,2)&&!age);
 }
 unsigned budget=CACHE_NORMAL;
 for(unsigned i=0;i<100000;i++){
  budget=cache_budget(budget,8192,1600);assert(budget==CACHE_SMALL);
  assert(cache_budget(budget,2200,~0u)==CACHE_SMALL);
  budget=cache_budget(budget,900,~0u);assert(!budget);
  assert(!cache_budget(budget,1200,1152));
  budget=cache_budget(budget,4096,~0u);assert(budget==CACHE_NORMAL);
 }
 assert(cache_older(2,~0u,1)&&!cache_older(2,1,~0u));
 external_catalog();process_tree();packages();
 memory_pressure();
 switcher(640,400);switcher(800,600);workspaces(640,400);workspaces(800,600);meter_samples();drag_layout(640,400);drag_layout(800,600);
 desktop_controls(640,400);desktop_controls(800,600);
 resident_tray(640,400);resident_tray(800,600);
 many_tasks(640,400);many_tasks(800,600);task_manager();centers();
 registration();
 desktop_parts();
 occlusion();document_history();shell_and_layout();four(640,400);four(800,600);launcher(640,400);launcher(800,600);notices();check(640,400);check(800,600);sessions(640,400);sessions(800,600);clients(640,400);clients(800,600);return 0;}
