#include "scene.h"
#include "desktop/policy.h"
#include "chrome.h"
#include "shell-ui.h"
#include "gallery.h"
#include "sdk/protocol.h"
#include "../desktop-style.h"
enum { NOTICE_WIDTH=512, NOTICE_TICKS=4*307200u };
/* Both clocks count 307200 Hz ticks. Wall time wraps at 24 bits,
 * while resource_charge saturates the per-generation CPU counter. */
void task_sample(TaskMeter *m,const GuiSessionView *v,u32 now,u32 memory){
 u32 elapsed=(now-m->stamp)&0xffffff;
 if(!v->state){*m=(TaskMeter){0};return;}
 if(!m->started||v->generation!=m->generation||v->cpu_ticks<m->cpu||elapsed>307200*5){
  *m=(TaskMeter){.generation=v->generation,.stamp=now,.cpu=v->cpu_ticks,.started=1};
 }else if(elapsed>=307200){
  u32 used=v->cpu_ticks-m->cpu;
  m->percent=used>=elapsed?100:(used*100+elapsed/2)/elapsed;
  m->valid=v->cpu_ticks!=~0u;m->cpu=v->cpu_ticks;m->stamp=now;
  m->load[m->next]=m->valid?m->percent:255;
  m->memory[m->next]=memory;
  m->next=(m->next+1)%TASK_SAMPLES;
  if(m->count<TASK_SAMPLES)m->count++;
 }
}
static int inside(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x-r.x<r.w&&y-r.y<r.h;}
static Rect covered(GuiWindow *w){return (Rect){w->r.x,w->r.y,w->r.w+6,w->r.h+6};}
static int clamp(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
static Rect enclosing(Rect a,Rect b){
 int x=a.x<b.x?a.x:b.x,y=a.y<b.y?a.y:b.y;
 int ax=a.x+a.w,bx=b.x+b.w,ay=a.y+a.h,by=b.y+b.h;
 return (Rect){x,y,(ax>bx?ax:bx)-x,(ay>by?ay:by)-y};
}
/* Keep exactly the bands not yet presented when input interrupts composition. */
void scene_resume_damage(Scene *s,unsigned index,int next_y){
 Rect *r=s->damage+index;
 r->h-=next_y-r->y;r->y=next_y;
 if(!r->h)index++;
 s->damage_count-=index;
 for(unsigned i=0;i<s->damage_count;i++)s->damage[i]=s->damage[i+index];
}
void scene_damage(Scene *s,Rect r){
 if(r.x<0){r.w+=r.x;r.x=0;}if(r.y<0){r.h+=r.y;r.y=0;}
 if(r.x+r.w>s->width)r.w=s->width-r.x;
 if(r.y+r.h>s->height)r.h=s->height-r.y;
 if(r.w<=0||r.h<=0)return;
 for(unsigned i=0;i<s->damage_count;){
  Rect q=s->damage[i],both=enclosing(r,q);
  int overlap=both.w<r.w+q.w&&both.h<r.h+q.h;
  if(overlap||(both.w*both.h==r.w*r.h+q.w*q.h&&both.w<=r.w+q.w&&both.h<=r.h+q.h)){
   r=both;s->damage[i]=s->damage[--s->damage_count];i=0;
  }else i++;
 }
 if(s->damage_count==SCENE_DAMAGE_LIMIT){
  for(unsigned i=0;i<s->damage_count;i++)r=enclosing(r,s->damage[i]);
  s->damage_count=0;
 }
 s->damage[s->damage_count++]=r;
}
/* Subtract only the opaque body. The shadow is painted separately. */
unsigned scene_subtract(Rect r,Rect cover,Rect out[4]){
 int l=r.x>cover.x?r.x:cover.x,t=r.y>cover.y?r.y:cover.y;
 int right=r.x+r.w<cover.x+cover.w?r.x+r.w:cover.x+cover.w;
 int bottom=r.y+r.h<cover.y+cover.h?r.y+r.h:cover.y+cover.h;
 if(l>=right||t>=bottom){out[0]=r;return 1;}
 unsigned n=0;
 if(t>r.y)out[n++]=(Rect){r.x,r.y,r.w,t-r.y};
 if(bottom<r.y+r.h)out[n++]=(Rect){r.x,bottom,r.w,r.y+r.h-bottom};
 if(l>r.x)out[n++]=(Rect){r.x,t,l-r.x,bottom-t};
 if(right<r.x+r.w)out[n++]=(Rect){right,t,r.x+r.w-right,bottom-t};
 return n;
}
/* Only invalidate visible pixels. Use the same bounded scratch as composition:
 * a deep stack of overlapping windows must not recurse once per layer.
 * Fragment overflow conservatively keeps the last complete region. */
void scene_window_damage(Scene *s,int id,Rect r){
 if(r.w<=0||r.h<=0)return;
 if(!s->window[id].open||s->window[id].hidden){s->suppressed++;return;}
 Rect a[VISIBLE_PARTS],b[VISIBLE_PARTS],*parts=a,*next=b;
 unsigned count=1;parts[0]=r;
 for(int n=s->slots+1;n>=0&&s->order[n]!=id;n--){
  GuiWindow *w=&s->window[s->order[n]];if(!w->open||w->hidden)continue;
  unsigned used=visible_fragments(parts,count,w->r,next);
  if(!used){s->suppressed++;return;}
  if(used>VISIBLE_PARTS)break;
  Rect *swap=parts;parts=next;next=swap;count=used;
 }
 for(unsigned i=0;i<count;i++)scene_damage(s,parts[i]);
}
Rect scene_title_control(Rect r,int close){
 return (Rect){r.x+r.w-(close?26:51),r.y+2,24,26};
}
Rect scene_notice_rect(const Scene *s){
 return (Rect){(s->width-NOTICE_WIDTH)/2,s->height-32-DESKTOP_SPACE_MEDIUM-DESKTOP_CONTROL_HEIGHT,
  NOTICE_WIDTH,DESKTOP_CONTROL_HEIGHT};
}
void scene_notice_set(Scene *s,unsigned kind){
 if(!s->notice&&!kind)return;
 if(kind)shell_notice(s,kind);
 s->notice=kind;s->notice_started=s->ticks;
 scene_damage(s,scene_notice_rect(s));
}
void scene_notice_tick(Scene *s,u32 ticks){
 s->ticks=ticks;
 /* The PC-98 307.2 kHz input timer wraps at 24 bits. */
 u32 elapsed=(ticks-s->notice_started)&0xffffff;
 if(s->notice&&elapsed>=NOTICE_TICKS&&elapsed<0x800000)scene_notice_set(s,GN_NONE);
}
static void launcher_page(Scene *s,int page){
 s->launcher_focus=0;
 s->help=page;
 scene_damage(s,s->window[0].r);
}
static int launch(Scene *s,int item){
 if(!item||s->launcher_focus)launcher_page(s,item?LAUNCHER_APPS:LAUNCHER_GUIDE);
 if(item==LAUNCHER_SEARCH){shell_search(s);return ACT_NOTICE_INPUT;}
 return scene_launcher_action(item);
}
void scene_init(Scene *s,int width,int height){
 *s=(Scene){.width=width,.height=height,.mx=320,.my=200,.active=0,.inline_order={3,2,1,0},.slots=2,.reserved_windows=6,.window_serial=2};
 s->window=s->inline_window;s->order=s->inline_order;s->task=s->inline_task;
 s->window[0]=(GuiWindow){.r={48,64,332,280},.open=1,.id=1};
 s->window[1]=(GuiWindow){.r={width-252,64,244,224},.open=1,.id=2};
 for(int i=0;i<2;i++)s->window[i+2].r=(Rect){16+i*8,40+i*8,width>688?656:width-32,height>576?496:height-80};
 scene_damage(s,(Rect){0,0,width,height});
}
void scene_slots(Scene *s,unsigned n){
 unsigned old=s->slots;
 if(n<old||n+2>s->reserved_windows||(!s->dynamic&&n!=2&&n!=4))return;
 for(unsigned i=old+2;i;i--)s->order[i-1+n-old]=s->order[i-1];
 for(unsigned i=0;i<n-old;i++)s->order[i]=n+1-i;
 for(unsigned i=old;i<n;i++)s->task[i]=(SceneSlot){0};
 for(unsigned i=old;i<n;i++)s->window[i+2]=(GuiWindow){.r={
  32+(int)(i%16)*8,40+(int)(i%16)*8,s->width>688?656:s->width-32,s->height>576?496:s->height-80}};
 s->slots=n;
}
/* Only empty trailing slots may leave the directory. Filter Z order
 * without renumbering any surviving process or window. */
void scene_trim(Scene *s,unsigned keep){
 if(!s->dynamic||keep<2||keep>=(unsigned)s->slots)return;
 unsigned n=0;
 for(int i=0;i<s->slots+2;i++)if(s->order[i]<(int)keep+2)s->order[n++]=s->order[i];
 if(s->active>=(int)keep+2)s->active=0;
 if(s->slot>=(int)keep)s->slot=0;
 for(unsigned i=0;i<4;i++)if(s->last_focus[i]>=(int)keep+2)s->last_focus[i]=-1;
 if(s->above>=(int)keep+2)s->above=0;
 if(s->resize>(int)keep+2)s->resize=0;
 if(s->drag>(int)keep+2){s->drag=s->dragging=0;s->preview=(Rect){0};}
 if(s->task_menu>keep+2)s->task_menu=0;
 if(s->shell_page==SHELL_END&&s->task_target>=keep)shell_tasks(s);
 if(s->shell_page==SHELL_TASKS&&s->shell_selected>=keep)s->shell_top=s->shell_selected=0;
 s->slots=keep;
 if(s->dynamic>keep)s->dynamic=keep;
}
void scene_window_store(Scene *s,GuiWindow *window,int *order,SceneSlot *task,unsigned n){
 for(int i=0;i<s->slots;i++)task[i]=s->task[i];
 s->task=task;
 for(int i=0;i<s->slots+2;i++){window[i]=s->window[i];order[i]=s->order[i];}
 s->window=window;s->order=order;s->reserved_windows=n;
}
/* The same mapping drives drawing and hit testing. Skip closed windows,
 * other desktops and secondary members of an application group. */
static int task_button(const Scene *s,int i){
 return s->window[i+2].open&&s->task[i].space_of==s->space&&
        (!s->task[i].task_group||s->task[i].task_group==(unsigned)i+1);
}
int task_position(const Scene *s,int slot){
 if(s->slots==dos_slots(s))return slot;
 int n=0;
 for(int i=0;i<slot;i++)n+=task_button(s,i);
 return n;
}
int scene_task_step(const Scene *s){
 int count=task_position(s,s->slots);
 return count<=2?146:(s->width-300)/count;
}
static void raise_order(Scene *s,int id){
 for(int i=0;i<s->slots+1;i++)if(s->order[i]==id){
  for(int j=i;j<s->slots+1;j++)s->order[j]=s->order[j+1];
  s->order[s->slots+1]=id;break;
 }
}
static void raise_window(Scene *s,int id){
 raise_order(s,id);
 if(s->above&&s->above!=id)raise_order(s,s->above);
 s->active=id;
}
/* Keep minimization (bit 0) independent of workspace visibility. Children
 * follow their root, and the window table retains its debugger ABI. */
void scene_space(Scene *s,unsigned space,int move_active){
 if(space>3||space==s->space||s->drag||s->resize)return;
 int old=s->active;
 if(move_active){
  if(old<2||!s->window[old].open||s->window[old].hidden)return;
  s->task[old-2].space_of=space;
 }
 s->last_focus[s->space]=move_active?-1:old;
 s->space=space;
 for(int i=0;i<s->slots;i++){
  GuiWindow *w=&s->window[i+2];
  w->hidden=(w->hidden&1)|(w->open&&s->task[i].space_of!=space?OTHER_SPACE:0);
  s->task[i].task_group=0;
 }
 s->task_menu=s->terminal_focus=s->launcher_focus=0;
 int target=move_active?old:s->last_focus[space];
 if(target<0||!s->window[target].open||s->window[target].hidden){
  target=0;
  for(int i=s->slots+1;i>=0;i--){
   int id=s->order[i];
   if(s->window[id].open&&!s->window[id].hidden){target=id;break;}
  }
 }
 raise_window(s,target);
 scene_damage(s,(Rect){0,0,s->width,s->height});
}
void scene_focus(Scene *s,int id){
 if(id>=2){
  if(!s->window[id].open)s->task[id-2].space_of=s->space;
  else if(s->task[id-2].space_of!=s->space){
   scene_space(s,s->task[id-2].space_of,0);
   if(s->task[id-2].space_of!=s->space)return;
  }
 }
 if(s->active==id&&s->window[id].open&&!s->window[id].hidden)return;
 s->terminal_focus=s->task_menu=s->launcher_focus=0;
 /* Raising one root leaves all other roots in the same relative order. */
 GuiWindow *old=&s->window[s->active];
 if(old->open&&!old->hidden)scene_damage(s,covered(old));
 raise_window(s,id);s->window[id].open=1;s->window[id].hidden=0;scene_damage(s,covered(&s->window[id]));
 scene_damage(s,shell_taskbar(s));
}
static void next_visible(Scene *s){
 s->terminal_focus=s->launcher_focus=0;
 scene_damage(s,shell_taskbar(s));
 for(int n=s->slots+1;n>=0;n--){int id=s->order[n];if(s->window[id].open&&!s->window[id].hidden){s->active=id;scene_damage(s,covered(&s->window[id]));return;}}
 s->active=0;
}
void scene_close(Scene *s,int id){
 GuiWindow *w=&s->window[id];
 if(s->above==id)s->above=0;
 if(id>=2&&(w->hidden&1))scene_damage(s,shell_taskbar(s));
 w->open=0;scene_damage(s,covered(w));if(s->active==id)next_visible(s);
}
static int terminal_scroll(Scene *s,int button){
 int id=s->slot;
 if(button==0)s->task[id].scroll_x=clamp(s->task[id].scroll_x-8,0,79);
 if(button==1)s->task[id].scroll_x=clamp(s->task[id].scroll_x+8,0,79);
 if(button==2)s->task[id].scroll_y=clamp(s->task[id].scroll_y-4,0,24);
 if(button==3)s->task[id].scroll_y=clamp(s->task[id].scroll_y+4,0,24);
 scene_damage(s,s->window[id+2].r);return ACT_SCROLL;
}
static void move(Scene *s,int id,int x,int y){
 GuiWindow *w=&s->window[id];scene_damage(s,covered(w));
 w->r.x=clamp(x,8,s->width-w->r.w-8);w->r.y=clamp(y,40,s->height-32-w->r.h-8);
 scene_damage(s,covered(w));
}
static Rect placement_rect(const Scene *s,int mode){
 int width=s->width-16,height=s->height-80;
 if(height>520)height=520;
 if(mode>=2)width=(width-8)/2;
 if(mode>=4)height=(height-8)/2;
 return (Rect){mode>=2&&(mode&1)?s->width-8-width:8,
               mode>=6?s->height-40-height:40,width,height};
}
void place_window(Scene *s,int id,int mode){
 GuiWindow *w=&s->window[id];
 Rect *restored=&s->task[id-2].restored;
 scene_damage(s,covered(w));
 if(!mode){
  if(restored->w)w->r=*restored;
  *restored=(Rect){0};
 }else{
  if(!restored->w)*restored=w->r;
  w->r=placement_rect(s,mode);
 }
 s->task[id-2].pan_x=s->task[id-2].pan_y=0;
 s->task[id-2].placement=mode;
 scene_damage(s,covered(w));
}
/* A tiled client keeps readable text and scrolls within the frame. */
Rect app_canvas(const Scene *s,unsigned id){
 Rect r=s->window[id+2].r;
 r.x+=8;r.y+=KG_CLIENT_TOP;r.w-=16;r.h-=KG_CLIENT_TRIM;
 if(s->task[id].placement>=4){
  /* Match free resize limits so clients reflow before scrolling. */
  if(r.w<344)r.w=344;
  if(r.h<168)r.h=168;
  r.x-=s->task[id].pan_x;r.y-=s->task[id].pan_y;
 }
 return r;
}
static int pan_limit(const Scene *s,unsigned id,int vertical){
 Rect view=s->window[id+2].r,canvas=app_canvas(s,id);
 return vertical?canvas.h-(view.h-KG_CLIENT_TRIM):canvas.w-(view.w-16);
}
int pan_available(const Scene *s,unsigned id,int dir){
 int offset=dir<2?s->task[id].pan_x:s->task[id].pan_y;
 return dir&1?offset<pan_limit(s,id,dir>=2):offset>0;
}
static void pan(Scene *s,unsigned id,int dir){
 Rect r=s->window[id+2].r;
 int step=dir<2?r.w-40:r.h-KG_CLIENT_TRIM-20;
 unsigned *offset=dir<2?&s->task[id].pan_x:&s->task[id].pan_y;
 *offset=clamp((int)*offset+(dir&1?step:-step),0,pan_limit(s,id,dir>=2));
 scene_damage(s,r);
}
static void drag_window(Scene *s){
 int id=s->drag-1,x=s->mx-s->dx,y=s->my-s->dy;
 int release=!(s->buttons&1);
 Rect origin=s->drag_origin;
 if(s->preview.w){scene_damage(s,s->preview);s->preview=(Rect){0};}
 if(id<2)move(s,id,x,y);
 else if(s->dragging||x<origin.x-5||x>origin.x+5||y<origin.y-5||y>origin.y+5){
  s->title_id=0;s->dragging=1;
  int side=s->mx<28?2:s->mx>=s->width-28?3:0;
  int mode=side?side+(s->my<80?2:s->my>=s->height-80?4:0):0;
  if(release&&mode){
   scene_damage(s,covered(&s->window[id]));
   s->window[id].r=origin;
   place_window(s,id,mode);
  }else{
   if(s->task[id-2].placement&&release){
    place_window(s,id,0);
    x=s->mx-s->dx*s->window[id].r.w/origin.w;
   }
   move(s,id,x,y);
   if(mode){s->preview=placement_rect(s,mode);scene_damage(s,s->preview);}
  }
 }
 if(release)s->drag=s->dragging=0;
}
void scene_restore_window(Scene *s,int id,Rect r,unsigned mode){
 GuiWindow *w=&s->window[id];scene_damage(s,covered(w));
 if(id>=2){
  r.w=clamp(r.w,176,s->width-16);r.h=clamp(r.h,184,s->height-80);
  s->task[id-2].restored=(Rect){0};s->task[id-2].placement=0;
 }
 r.x=clamp(r.x,8,s->width-r.w-8);r.y=clamp(r.y,40,s->height-40-r.h);w->r=r;
 if(id>=2&&mode)place_window(s,id,mode);
 scene_damage(s,covered(w));
}
int scene_event(Scene *s,const GuiEvent *e){
 if(e->type==GUI_TIMER){
  shell_timer(s,e->key);
  for(int i=0;i<2;i++){
   s->counters[i]=e->counters[i];s->states[i]=e->states[i];
  }
  return ACT_NONE;
 }
 if(e->type==GUI_KEY){
  if(e->key==289)return ACT_EXIT;
  int shell=shell_key(s,e);if(shell>=0)return shell;
  if((e->buttons&KG_MOD_ALT)&&s->active>=2){
   int id=s->active;
   if(e->key==283){s->slot=id-2;if(!s->task[id-2].guarded_close)scene_close(s,id);return ACT_END;}
   if(e->key>=256&&e->key<=259){static const unsigned mode[]={1,0,2,3};place_window(s,id,mode[e->key-256]);return ACT_NONE;}
  }
  if(e->key==281){
   scene_focus(s,0);launcher_page(s,LAUNCHER_APPS);
   s->launcher_focus=3; /* Calculator, first row of applications. */
   return ACT_NONE;
  }
  if(!s->active&&s->launcher_focus){
   int i=s->launcher_focus-1;
   if(e->key==13||e->key==' ')return launch(s,i);
   if(e->key==27){launcher_page(s,LAUNCHER_APPS);return ACT_NONE;}
   if(e->key>=256&&e->key<=259){
    /* Search and Memo follow Calendar in the table, wrapping to the top. */
    if(i>=LAUNCHER_SEARCH&&launcher_count()>LAUNCHER_BUTTONS&&e->key>=258)
     i=LAUNCHER_SEARCH+(i-LAUNCHER_SEARCH+(e->key==258?2:1))%3;
    else if(i==LAUNCHER_BUTTONS)i=e->key==256?9:1;
    else if(e->key>=258)i^=1;
    else i=(i+LAUNCHER_BUTTONS+(e->key==256?-2:2))%LAUNCHER_BUTTONS;
    s->launcher_focus=i+1;scene_damage(s,s->window[0].r);return ACT_NONE;
   }
  }
  if(s->active>=2&&!s->task[s->active-2].graphical&&!s->task[s->active-2].command){
   int toggle=e->key==9&&(e->buttons&KG_MOD_CTRL);
   if(toggle||s->terminal_focus){
    s->slot=s->active-2;
    scene_damage(s,s->window[s->active].r);
    if(toggle||e->key==27)s->terminal_focus=!s->terminal_focus;
    else if(e->key==9||e->key==258||e->key==259){
     unsigned reverse=e->key==258||(e->key==9&&(e->buttons&KG_MOD_SHIFT));
     s->terminal_focus=1+(s->terminal_focus-1+(reverse?8:1))%9;
    }else if(e->key==13){
     unsigned index=s->terminal_focus-1;s->terminal_focus=0;
     static const int actions[]={ACT_RUN,ACT_PAUSE,ACT_RESUME,ACT_END,ACT_RESTART};
     return index<5?actions[index]:terminal_scroll(s,index-5);
    }
    return ACT_NONE;
   }
  }
  if(s->active==0&&e->key==280){launcher_page(s,s->help?LAUNCHER_APPS:LAUNCHER_GUIDE);return ACT_NONE;}
  if(s->active==0&&e->key==27&&s->help){launcher_page(s,s->help==LAUNCHER_GALLERY?LAUNCHER_GUIDE:LAUNCHER_APPS);return ACT_NONE;}
  if(s->active==0&&s->help==LAUNCHER_GUIDE&&(e->key=='g'||e->key=='G')){
   launcher_page(s,LAUNCHER_GALLERY);return ACT_NONE;
  }
  if(e->key==9&&s->active>=2&&s->task[s->active-2].shell&&!s->task[s->active-2].command&&
     !(e->buttons&(KG_MOD_SHIFT|KG_MOD_CTRL|KG_MOD_ALT))){
   s->slot=s->active-2;s->key=9;return ACT_KEY;
  }
  if(e->key==9){
   int id=(s->active+1)%(s->slots+2);
   while(id>=2&&id!=s->active&&(!s->window[id].open||(s->window[id].hidden&OTHER_SPACE)))id=(id+1)%(s->slots+2);
   scene_focus(s,id);return ACT_NONE;
  }
  if(s->active>=2&&s->window[s->active].open&&!s->window[s->active].hidden){
   s->slot=s->active-2;s->key=e->key;
   if(e->key==12)return ACT_RUN;
   if(e->key==16)return ACT_PAUSE;
   if(e->key==18)return ACT_RESUME;
   if(e->key==5)return ACT_END;
   return ACT_KEY;
  }
  if(e->key==288)return ACT_SETTINGS;
  if(e->key==283)return ACT_MEMO;
  if(e->key=='q'||e->key=='Q')return ACT_EXIT;
  if(e->key=='t'||e->key=='T')return ACT_START;
  if(e->key=='s'||e->key=='S')return ACT_STOP;
  GuiWindow *w=&s->window[s->active];
  if(e->key>=256&&e->key<=259&&w->open&&!w->hidden)
   move(s,s->active,w->r.x+(e->key==258?-8:e->key==259?8:0),w->r.y+(e->key==256?-8:e->key==257?8:0));
  return ACT_NONE;
 }
 int down=(e->buttons&1)&&!(s->buttons&1);
 s->mx=e->x;s->my=e->y;s->buttons=e->buttons;
 if(s->resize){
  GuiWindow *w=&s->window[s->resize-1];scene_damage(s,covered(w));
  w->r.w=clamp(s->mx-w->r.x+s->dx,360,s->width-w->r.x-8);
  w->r.h=clamp(s->my-w->r.y+s->dy,s->resize>=3&&s->task[s->resize-3].graphical?232:208,s->height-40-w->r.y);
  scene_damage(s,covered(w));if(!(s->buttons&1))s->resize=0;return ACT_NONE;
 }
 if(s->drag){drag_window(s);return ACT_NOTICE_INPUT;}
 int shell=shell_mouse(s,e,down);if(shell>=0)return shell;
 if(s->notice_click){
  if(!(s->buttons&1))s->notice_click=0;
  return ACT_NOTICE_INPUT;
 }
 Rect notice=scene_notice_rect(s);
 if(down&&s->notice&&inside(notice,s->mx,s->my)&&
    (s->notice<GN_SAVED||s->mx>=notice.x+notice.w-32)){
  scene_notice_set(s,GN_NONE);s->notice_click=1;return ACT_NOTICE_INPUT;
 }
 if(!down)return ACT_NONE;
 int status=shell_status_y(s);
 int exit_width=notice_button(s).x==280?120:72;
 if(inside((Rect){s->width-exit_width-8,status+3,exit_width,26},s->mx,s->my))return ACT_EXIT;
 int dos=dos_slots(s);
 for(int i=0;i<dos;i++)if(inside((Rect){s->width-(dos==2?312:360)+i*(dos==2?92:56),status+3,dos==2?84:52,28},s->mx,s->my)){
  s->slot=i;scene_focus(s,i+2);return ACT_NEW;
 }
 if(inside(shell_taskbar(s),s->mx,s->my)){
  if(s->mx<146)scene_focus(s,0);else if(s->mx<220)scene_focus(s,1);
  else if(s->mx<300)scene_space(s,(s->mx-220)/20,0);
  else {
   int step=scene_task_step(s),at=(s->mx-300)/step;
   if(step>8&&(s->mx-300)%step>=step-4)return ACT_NONE;
   for(int i=0;i<s->slots;i++)if(task_button(s,i)&&task_position(s,i)==at){
    unsigned group=s->task[i].task_group;
    if(!group)scene_focus(s,i+2);
    else if(group==(unsigned)i+1){
     int next=i;
     if(s->active>=2&&group==s->task[s->active-2].task_group){
      for(int offset=1;offset<=s->slots;offset++){
       next=(s->active-2+offset)%s->slots;
       if(s->task[next].task_group==group)break;
      }
     }
     scene_focus(s,next+2);
    }
    break;
   }
  }
  return ACT_NONE;
 }
 for(int n=s->slots+1;n>=0;n--){
  int id=s->order[n];GuiWindow *w=&s->window[id];
  if(!w->open||w->hidden||!inside(w->r,s->mx,s->my))continue;
  scene_focus(s,id);
  s->terminal_focus=0;
  if(inside(scene_title_control(w->r,1),s->mx,s->my)){
   if(id<2||!s->task[id-2].guarded_close)scene_close(s,id);
   if(id>=2){s->slot=id-2;return ACT_END;}
   return ACT_NONE;
  }
  if(inside(scene_title_control(w->r,0),s->mx,s->my)){w->hidden=1;scene_damage(s,covered(w));next_visible(s);return ACT_NONE;}
  if(id>=2){
   s->slot=id-2;
   if(inside((Rect){w->r.x+w->r.w-84,w->r.y+2,32,26},s->mx,s->my)){
    place_window(s,id,s->task[id-2].placement==1?0:1);return ACT_NONE;
   }
   if(inside((Rect){w->r.x+w->r.w-120,w->r.y+2,32,26},s->mx,s->my)){
    int mode=s->task[id-2].placement;
    place_window(s,id,mode==3?0:mode==2?3:2);return ACT_NONE;
   }
   if((s->task[id-2].command||s->task[id-2].shell)&&s->my>=w->r.y+w->r.h-30){
    int offset=s->mx-w->r.x-command_start(w->r.w);
    if(offset>=0&&offset<60){s->key=s->task[id-2].command?13:3;return ACT_KEY;}
    if(offset>=64&&offset<124){s->key=s->task[id-2].command?27:4;return ACT_KEY;}
   }
   if(s->task[id-2].menu&&inside((Rect){w->r.x+8,w->r.y+3,56,26},s->mx,s->my)){s->key=KG_MENU_KEY;return ACT_KEY;}
   if(!s->task[id-2].restored.w&&inside((Rect){w->r.x+w->r.w-18,w->r.y+w->r.h-18,18,18},s->mx,s->my)){
    s->resize=id+1;s->dx=w->r.x+w->r.w-s->mx;s->dy=w->r.y+w->r.h-s->my;return ACT_NONE;
   }
   if(!s->task[id-2].graphical&&inside((Rect){w->r.x+8,w->r.y+36,w->r.w-16,28},s->mx,s->my)){
    int b=(s->mx-w->r.x-8)/task_step(w->r.w);
    return b==0?ACT_RUN:b==1?ACT_PAUSE:b==2?ACT_RESUME:b==3?ACT_END:b==4?ACT_RESTART:ACT_NONE;
   }
   if(s->task[id-2].graphical){
    if(inside((Rect){w->r.x+8,w->r.y+w->r.h-32,72,28},s->mx,s->my)){
     s->task_menu=s->task_menu==(unsigned)id+1?0:(unsigned)id+1;scene_damage(s,w->r);return ACT_NOTICE_INPUT;
    }
    if(s->task[id-2].placement>=4&&!s->task[id-2].faulted&&inside((Rect){w->r.x+86,w->r.y+w->r.h-32,200,28},s->mx,s->my)){
     pan(s,id-2,(s->mx-w->r.x-86)/50);return ACT_NOTICE_INPUT;
    }
    if(s->task_menu==(unsigned)id+1){
     s->task_menu=0;scene_damage(s,w->r);
     if(inside((Rect){w->r.x+8,w->r.y+w->r.h-64,5*task_step(w->r.w),28},s->mx,s->my)){
      const int actions[]={ACT_RUN,ACT_PAUSE,ACT_RESUME,ACT_END,ACT_RESTART};
      return actions[(s->mx-w->r.x-8)/task_step(w->r.w)];
     }
    }
   }
   if(s->task[id-2].graphical&&s->task[id-2].faulted&&
      inside((Rect){w->r.x+w->r.w-108,w->r.y+w->r.h-32,80,28},s->mx,s->my))return ACT_RESTART;
   if(!s->task[id-2].graphical&&s->my>=w->r.y+w->r.h-30){
    int b=(s->mx-w->r.x-8)/(w->r.w<336?42:48);
    return terminal_scroll(s,b);
   }
  }
  if(s->my<w->r.y+30){
   unsigned elapsed=(s->ticks-s->title_time)&0xffffff;
   if(id>=2&&id==s->title_id&&elapsed&&elapsed<=153600&&
      inside((Rect){s->title_x-6,s->title_y-6,13,13},s->mx,s->my)){
    s->title_id=0;place_window(s,id,s->task[id-2].placement==1?0:1);return ACT_NONE;
   }
   s->title_time=s->ticks;s->title_x=s->mx;s->title_y=s->my;s->title_id=id;
   s->drag_origin=w->r;s->drag=id+1;s->dx=s->mx-w->r.x;s->dy=s->my-w->r.y;return ACT_NONE;}
  if(!id){
   int x=s->mx-w->r.x,y=s->my-w->r.y;
   if(s->help==LAUNCHER_GALLERY){
    if(inside((Rect){KGALLERY_BACK_X,KGALLERY_BACK_Y,KGALLERY_BACK_W,KGALLERY_BACK_H},x,y))launcher_page(s,LAUNCHER_GUIDE);
    return ACT_NONE;
   }
   if(s->help==LAUNCHER_GUIDE){
    if(inside(scene_launcher_button(0),x,y))launcher_page(s,LAUNCHER_APPS);
    if(inside(scene_launcher_button(1),x,y))launcher_page(s,LAUNCHER_GALLERY);
    return ACT_NONE;
   }
   for(unsigned i=0;i<launcher_count();i++){
    if(inside(scene_launcher_button(i),x,y))return launch(s,i);
   }
  }
  if(id==1){
   int x=w->r.x+10,y=w->r.y;
   if(inside((Rect){x,y+30,224,34},s->mx,s->my)){
    shell_tasks(s);s->shell_swallow=1;return ACT_NOTICE_INPUT;
   }
   for(int i=0;i<2;i++)if(inside((Rect){x+i*114,y+96,110,48},s->mx,s->my)){
    scene_space(s,i,0);return ACT_NOTICE_INPUT;
   }
   if(inside((Rect){x,y+184,224,36},s->mx,s->my))return ACT_SETTINGS;
  }
  /* A window always owns its hit, even when a shortcut lies behind it. */
  return ACT_NONE;
 }
 if(s->mx<48&&s->my>=44){
  unsigned index=(s->my-44)/52;
  if(inside(shortcut_button(index),s->mx,s->my)){
   int act=shell_shortcut(s,index);
   if(act>=0)return act;
  }
 }
 return ACT_NONE;
}

int scene_event4(Scene *s,const GuiEvent4 *e){
 if(e->base.type==GUI_TIMER){
  for(int i=2;i<s->slots&&i<4;i++){
   s->states[i]=e->extra_states[i-2];s->counters[i]=e->extra_counters[i-2];
  }
 }
 return scene_event(s,&e->base);
}
