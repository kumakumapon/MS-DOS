/* Original flat-pointer GUI: composition, cursor, hit testing and window state
 * execute only in CPL3 protected mode. No physical VRAM or I/O mapping. */
#include "scene.h"
#include "chrome.h"
#include "desktop-palette.h"
#include "draw-v2.h"
#include "shell-ui.h"
#include "layout.h"
#include "sdk/preferences.h"
#include "sdk/i18n.h"
#include "sdk/menu.h"
unsigned ku_language;
#include "sdk/protocol.h"
#include "sdk/text.h"
#include "surface.h"
#include "../k386/text.h"
#include "terminal-video.h"
#include "../k38632/sdk/k32x.h"
#include "../desktop-style.h"
#include "gallery.h"
#include "ui-desktop.h"
typedef struct {u32 magic,version,frames,events,mx,my,x0,y0,x1,y1,active,drag,presents,last_key,heartbeat,error;
 u32 terminal_magic,terminal0,terminal1,terminal_phase,terminal_valid;
 u32 terminal_geometry[2][6];
 u32 capacity,terminal2,terminal3,extra_geometry[2][6];
 u32 bitmap_magic,bitmap_meta,bitmap_pixels,bitmap_stride,bitmap_frames;
 u32 video_magic,video_cache,video_stride,video_generation,video_revision,video_valid;
 u32 surfaces_version,extra_meta,extra_pixels,extra_stride,surface_budget;
 u32 window_magic,window_table,window_stride,window_count,window_result;
 u32 layers_magic,layers,layers_stride,layers_capacity,primary_frames,layer_focus;
 u32 cache_magic,cache_bytes,cache_hits,cache_builds,cache_evictions,cursor_updates,scene_paints;
} GuiState;
volatile GuiState gui_state __attribute__((used,section(".data.gui_state")))={.magic=0x3147554b,.version=1,.terminal_magic=0x3254474b};
static GuiInfo info;static Scene scene;static u8 font[95*16];
static WindowLayout layout;
static K32Revision layout_revision;
static unsigned layout_available,layout_dirty,layout_changed;
static unsigned preference_revision;
static K32Revision pins_revision,history_revision;
static unsigned history_available,history_serial;
static unsigned pins_available;
static GuiStatus desktop_status;
static unsigned desktop_slots,desktop_ime,input_pending,input_sample;
static KgPreferences preferences;
static const Rect status_rect={96,0,180,32};
static void invalidate_canvases(void);
static void *desktop_alloc(unsigned);
static void apply_preferences(void){
 invalidate_canvases();
 ku_language=preferences.language;
 k32_call(GUI_LANGUAGE,ku_language|(preferences.large<<1),0);
 k32_call(GUI_OPTIONS,preferences.keyboard,preferences.mouse|(preferences.date<<2)|(preferences.time<<4));
}
static u32 desktop_clock_poll,drive_last[2];
static unsigned drive_counts[2],drive_lamps;
static void layout_save(void){
 if(!layout_dirty)return;
 int e=k32_io_save(KG_LAYOUT_FILE,&layout,sizeof layout,&layout_revision);
 if(e>=0){
  unsigned hash=2166136261u;const unsigned char *p=(const unsigned char *)&layout;
  for(unsigned i=0;i<sizeof layout;i++)hash=(hash^p[i])*16777619u;
  layout_revision=(K32Revision){1,sizeof layout,hash};
 }else scene_notice_set(&scene,GN_LAYOUT_SAVE_FAILED);
 layout_dirty=0;
}
static int same_rect(Rect a,Rect b){
 return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;
}
static struct {u32 code;u8 bitmap[32];} glyph_cache[128];
static unsigned glyph_slot;
enum { PAINT_ROWS=128 };
static u8 framebuffer[800*PAINT_ROWS*2] __attribute__((aligned(2)));
static u8 *paint_target;
static u8 bitmap_cube5[32],bitmap_cube6[64];
static Rect clip,tile;
static unsigned tile_pitch;
static inline u8 *pixel(int x,int y){return paint_target+(y-tile.y)*tile_pitch+(x-tile.x)*info.bpp;}
static int in_clip(Rect r){return r.w>0&&r.h>0&&r.x<clip.x+clip.w&&r.y<clip.y+clip.h&&r.x+r.w>clip.x&&r.y+r.h>clip.y;}
static GuiSessionView initial_views[4],*views,session_stage;
static int errors[K386_SLOT_LIMIT],editing[K386_SLOT_LIMIT],lengths[K386_SLOT_LIMIT];
static GuiTerminalView terminals[4],terminal_stage;
static KvCanvas *video_cache[4],*video_stage;
static u32 video_generation[4],video_revision[4],video_valid[4];
static u8 *video_pixels;
static unsigned video_pixel_bytes;
static u32 video_composed_slot,video_composed_revision,video_composed_generation,video_composed_phase;
static int video_read(unsigned id,const GuiSessionView *v,unsigned region,void *data,unsigned n){
 for(unsigned at=0;at<n;){unsigned count=n-at;if(count>KV_READ_BYTES)count=KV_READ_BYTES;
  GuiVideoRead r={.version=1,.size=sizeof r,.slot=id,.generation=v->generation,.region=region,.offset=at,.data=(u32)data+at,.bytes=count,.revision=v->text_revision};
  int e=k32_call(GUI_VIDEO_READ,(u32)&r,sizeof r);if(e)return e;at+=count;
 }return 0;
}
static void discard_video(unsigned id){
 video_generation[id]=video_valid[id]=0;
 if(video_cache[id]){k32_free(video_cache[id]);video_cache[id]=0;}
 if(video_composed_slot==id)video_composed_slot=~0u;
}
static void refresh_video(unsigned id,const GuiSessionView *v){
 GuiWindow *w=&scene.window[id+2];
 if(!(info.features&GUI_VIDEO_MODES)||!v->owned||v->kind||!v->generation||!w->open||w->hidden){discard_video(id);return;}
 if(video_generation[id]&&video_generation[id]!=v->generation)discard_video(id);
 if(video_generation[id]==v->generation&&video_revision[id]==v->text_revision)return;
 KvMeta meta;
 if(video_read(id,v,0,&meta,sizeof meta)||meta.version!=1||meta.size!=sizeof meta)return;
 KvCanvas *old=video_cache[id];
 if(kt_video_extra(&meta)){
  if(!video_stage)video_stage=desktop_alloc(sizeof *video_stage);
  if(!video_stage)return;
  meta.text_cursor=(meta.text_start+v->row*meta.text_pitch+v->column)&4095;
  video_stage->meta=meta;
  int e=0;
  if(old&&meta.font_writes==old->meta.font_writes)kg_transport_copy(video_stage->font,old->font,sizeof old->font);
  else e=video_read(id,v,1,video_stage->font,sizeof video_stage->font);
  if(!e&&(meta.flags&KV_GRAPH))for(unsigned p=0;p<4&&!e;p++)e=video_read(id,v,2+p,video_stage->planes[p],32768);
  if(!e)e=video_read(id,v,6,video_stage->codes,sizeof video_stage->codes);
  if(!e)e=video_read(id,v,7,video_stage->attributes,sizeof video_stage->attributes);
  if(e)return;
  video_cache[id]=video_stage;video_stage=old;video_valid[id]=1;
 }else if(old)discard_video(id);
 video_generation[id]=v->generation;video_revision[id]=v->text_revision;
 if(old||video_cache[id])scene_window_damage(&scene,id+2,w->r);
}
static unsigned terminal_valid[K386_SLOT_LIMIT],terminal_phase;static u32 terminal_tick;
static char paths[K386_SLOT_LIMIT][128];static unsigned following[K386_SLOT_LIMIT];
static KgRequest initial_clients[4],*clients,client_io;
static KgImage images[K386_SLOT_LIMIT],extra_images[K386_SLOT_LIMIT];
static u16 *image_pixels[K386_SLOT_LIMIT][2],*extra_pixels[K386_SLOT_LIMIT][2];
static unsigned exit_pending,closing_slot;
static KgDesktopSharedV2 shared;
_Static_assert((unsigned)KG_V2_SLOTS==(unsigned)K386_SLOT_LIMIT,"mailboxes cover every owned process");

enum { CHILD_LIMIT=12, CHILD_PER_OWNER=4, CHILD_BORDER=4, CHILD_TITLE=30 };
typedef struct {
 u32 id,owner,generation,token,kind,z;
 Rect relative,bounds;
 KgDrawFrame frame;
 char title[32];
} ChildWindow;
static ChildWindow children[CHILD_LIMIT];
static char document_titles[K386_SLOT_LIMIT][32];
static KgDrawFrame primary_frames[K386_SLOT_LIMIT];
static u32 child_focus[K386_SLOT_LIMIT],child_z;
static int layers_active;
static unsigned child_capture,child_capture_owner,child_pointer,child_swallow;
static int child_dx,child_dy;
enum { CHILD_INPUT=1,CHILD_DRAG,CHILD_RESIZE };

static unsigned scale_xmap[800];
static u32 close_generation[K386_SLOT_LIMIT],close_token[K386_SLOT_LIMIT],close_cancel[K386_SLOT_LIMIT];
static unsigned capture,capture_generation,capture_token;
enum { CANVAS_CACHE_LIMIT=448*1024, CANVAS_CACHE_COUNT=K386_SLOT_LIMIT+CHILD_LIMIT };
typedef struct {u8 *pixels;unsigned bytes,width,height,last,dirty;} CanvasCache;
static CanvasCache canvas_cache[CANVAS_CACHE_COUNT];
static unsigned canvas_used,canvas_clock;
static void drop_canvas(CanvasCache *c){
 if(!c->pixels)return;
 k32_free(c->pixels);canvas_used-=c->bytes;*c=(CanvasCache){0};
}
static int evict_canvas(void){
 CanvasCache *old=0;
 for(unsigned i=0;i<CANVAS_CACHE_COUNT;i++){
  CanvasCache *c=&canvas_cache[i];
  if(c->pixels&&(!old||c->last<old->last))old=c;
 }
 if(!old)return 0;
 drop_canvas(old);gui_state.cache_evictions++;return 1;
}
static void invalidate_canvases(void){for(unsigned i=0;i<CANVAS_CACHE_COUNT;i++)canvas_cache[i].dirty=1;}
static void invalidate_owner(unsigned owner){
 canvas_cache[owner].dirty=1;
 for(unsigned i=0;i<CHILD_LIMIT;i++)if(children[i].id&&children[i].owner==owner)canvas_cache[K386_SLOT_LIMIT+i].dirty=1;
}
static void *desktop_alloc(unsigned bytes){
 void *p;
 while(!(p=k32_alloc(bytes))&&evict_canvas()){}
 return p;
}
static int equal(const char *,const char *);
static void restore_app_layout(unsigned id,const char *program){
 if(!layout_available)return;
 for(unsigned peer=0;peer<(unsigned)scene.slots;peer++)
  if(peer!=id&&views[peer].owned&&views[peer].state&&equal(views[peer].program,program))return;
 layout_restore(&layout,&scene,id+2,program);
}
static void refresh_graphical(unsigned);
static int client_event(unsigned,const KgEvent *);
static int client_event_to(unsigned,unsigned,const KgEvent *);
static void drop_child_owner(unsigned);
static void sync_children(void);
static int process_mailboxes(void);
static int handle_child_event(const GuiEvent *);
static void follow_cursor(unsigned);
/* Grow the UI's private table before claiming a slot. Existing window IDs,
 * Z order and retained frames survive reallocating the table. */
static int reserve_windows(unsigned count){
 if(count+2<=scene.reserved_windows)return 0;
 if(count>K386_SLOT_LIMIT)return -16;
 unsigned limit=(scene.reserved_windows-2)*2;
 if(limit<count)limit=count;
 if(limit>K386_SLOT_LIMIT)limit=K386_SLOT_LIMIT;
 GuiWindow *rows=desktop_alloc((limit+2)*(sizeof(GuiWindow)+sizeof(int))+limit*(sizeof(GuiSessionView)+sizeof(KgRequest)));
 if(!rows)return -8;
 int *order=(int *)(rows+limit+2);
 GuiSessionView *new_views=(GuiSessionView *)(order+limit+2);
 KgRequest *new_clients=(KgRequest *)(new_views+limit);
 kg_transport_copy(new_views,views,scene.slots*sizeof *views);
 kg_transport_copy(new_clients,clients,scene.slots*sizeof *clients);
 GuiWindow *old=scene.window;
 scene_window_store(&scene,rows,order,limit+2);
 views=new_views;clients=new_clients;
 if(old!=scene.inline_window)k32_free(old);
 return 0;
}
static void sync_windows(void){
 if(!scene.dynamic)return;
 int count=k32_call(GUI_CAPACITY,0,0);
 if(count<=scene.slots)return;
 if(reserve_windows(count)){scene_notice_set(&scene,GN_NO_MEMORY);return;}
 scene_slots(&scene,count);
 scene_damage(&scene,(Rect){0,0,info.width,info.height});
}
static void terminal_report(void){
 gui_state.video_magic=0x3256474b;gui_state.video_cache=(u32)video_cache;gui_state.video_stride=sizeof(KvCanvas);gui_state.video_generation=(u32)video_generation;gui_state.video_revision=(u32)video_revision;gui_state.video_valid=(u32)video_valid;
 gui_state.terminal0=(u32)&terminals[0];gui_state.terminal1=(u32)&terminals[1];gui_state.terminal_valid=terminal_valid[0]|terminal_valid[1]<<1|terminal_valid[2]<<2|terminal_valid[3]<<3;gui_state.capacity=scene.slots;gui_state.terminal2=(u32)&terminals[2];gui_state.terminal3=(u32)&terminals[3];gui_state.terminal_phase=terminal_phase;
 gui_state.bitmap_frames=(u32)clients;gui_state.window_magic=0x3157474b;gui_state.window_table=(u32)scene.window;gui_state.window_stride=sizeof(GuiWindow);gui_state.window_count=scene.slots+2;
 gui_state.window_result=scene.action_result;
 for(unsigned id=0;id<(unsigned)scene.slots&&id<4;id++){Rect r=scene.window[id+2].r;u32 *g=(u32 *)(id<2?gui_state.terminal_geometry[id]:gui_state.extra_geometry[id-2]);g[0]=r.x;g[1]=r.y;g[2]=r.w;g[3]=r.h;g[4]=scene.scroll_x[id];g[5]=scene.scroll_y[id];}
}
static int session_command(unsigned slot,unsigned operation,unsigned key){
 GuiSessionCommand c={.version=1,.size=sizeof c,.slot=slot,.generation=operation==GS_CREATE?0:views[slot].generation,.operation=operation,.key=key};
 for(unsigned i=0;i<128;i++){c.path[i]=paths[slot][i];if(!c.path[i])break;}
 return k32_call(GUI_SESSION,(u32)&c,sizeof c);
}
static int equal(const char *,const char *);
static void refresh(void){
 sync_windows();
 for(unsigned id=0;id<(unsigned)scene.slots;id++){
  GuiSessionView *v=&session_stage;
  v->version=1;v->size=sizeof *v;v->slot=id;
  if(k32_call(GUI_SNAPSHOT,(u32)v,sizeof *v))continue;
  if(v->owned&&v->state==4&&(views[id].state!=4||views[id].generation!=v->generation))scene_notice_set(&scene,GN_APP_FAULTED);
  GuiWindow *w=&scene.window[id+2];
  int cell=preferences.large?16:8,line=cell*2;
  if(v->owned&&w->generation!=v->generation){
   w->id=++scene.window_serial;w->owner=id+1;w->generation=v->generation;
   scene.scroll_x[id]=scene.scroll_y[id]=0;following[id]=0;
  }
  if(v->generation!=views[id].generation||v->state!=views[id].state){
   if(scene.dynamic)scene_window_damage(&scene,1,(Rect){scene.window[1].r.x+16,scene.window[1].r.y+54+(int)id*18,208,18});
   scene_damage(&scene,(Rect){300,(int)info.height-32,(int)info.width-300,32});
  }
  if(v->owned&&!v->kind&&v->generation!=views[id].generation)restore_app_layout(id,v->program);
  if(v->kind||!v->owned){terminal_valid[id]=0;}
  else if(!terminal_valid[id]||terminals[id].generation!=v->generation||terminals[id].revision!=v->text_revision||terminals[id].state!=v->state){
   terminal_stage=(GuiTerminalView){.version=2,.size=sizeof terminal_stage,.slot=id,.generation=v->generation};
   if(!k32_call(GUI_SNAPSHOT,(u32)&terminal_stage,sizeof terminal_stage)){
    if(w->open&&!w->hidden)for(unsigned r=0;r<25;r++){int changed=!terminal_valid[id]||terminals[id].generation!=v->generation;
     for(unsigned c=0;c<80&&!changed;c++){unsigned at=r*80+c;if(terminal_stage.codes[at]!=terminals[id].codes[at]||terminal_stage.attributes[at]!=terminals[id].attributes[at])changed=1;}
     int row=(int)r-scene.scroll_y[id];
     if(changed&&row>=0&&row<(w->r.h-104)/line)scene_window_damage(&scene,id+2,(Rect){w->r.x+8,w->r.y+70+row*line,(w->r.w-16)/cell*cell,line});
    }
    terminals[id]=terminal_stage;terminal_valid[id]=1;
   }
  }
  if(w->open&&!w->hidden){
   int changed=v->generation!=views[id].generation||v->state!=views[id].state||v->owned!=views[id].owned;
   for(int i=0;i<16;i++)if(v->program[i]!=views[id].program[i])changed=1;
   if(changed)scene_window_damage(&scene,id+2,w->r);
   int cols=(w->r.w-16)/cell,rows=(w->r.h-104)/line;
   for(int row=0;row<rows;row++){
    int r=row+scene.scroll_y[id];if(r>=25)break;
    int dirty=(v->row==(u32)r||views[id].row==(u32)r)&&(v->row!=views[id].row||v->column!=views[id].column);
    for(int col=0;col<cols&&col+scene.scroll_x[id]<80;col++){
     int at=r*80+col+scene.scroll_x[id];if(v->screen[at]!=views[id].screen[at])dirty=1;
    }
    if(dirty)scene_window_damage(&scene,id+2,(Rect){w->r.x+8,w->r.y+70+row*line,cols*cell,line});
   }
  }
  if(id<4)refresh_video(id,v);
  views[id]=*v;refresh_graphical(id);if(following[id]){follow_cursor(id);following[id]--;}
 }
 for(int i=0;i<scene.slots;i++){
  unsigned group=0;
  if(scene.window[i+2].open&&scene.graphical[i]&&clients[i].token&&views[i].program[0]){
   group=1u<<i;
   for(int j=0;j<scene.slots;j++)if(j!=i&&scene.window[j+2].open&&scene.graphical[j]&&clients[j].token&&equal(views[i].program,views[j].program)){
    if(j<i){group=0;break;}
    group|=1u<<j;
   }
   /* A hidden duplicate carries a mask without its own bit. */
   if(!group)for(int j=0;j<i;j++)if(scene.task_group[j]&(1u<<i)){group=scene.task_group[j]&~(1u<<i);break;}
  }
  if(group!=scene.task_group[i]){
   scene.task_group[i]=group;scene_damage(&scene,(Rect){300,(int)info.height-32,(int)info.width-300,32});
  }
 }
 terminal_report();
}
static int client_event(unsigned id,const KgEvent *e){return client_event_to(id,0,e);}
static int client_event_to(unsigned id,unsigned window,const KgEvent *e){
 client_io=(KgRequest){.version=1,.size=sizeof client_io,.slot=id,.generation=views[id].generation,.token=clients[id].token,.count=window,.event=*e};
 return k32_call(GUI_CLIENT_EVENT,(u32)&client_io,sizeof client_io);
}
static void discard_pixels(u16 **banks){
 for(unsigned i=0;i<2;i++)if(banks[i]){k32_free(banks[i]);banks[i]=0;}
}
static int receive_surface(unsigned id,unsigned secondary){
 KgImage *im=secondary?&extra_images[id]:&images[id];
 u16 **banks=secondary?extra_pixels[id]:image_pixels[id];
 unsigned back=1-im->front,op=client_io.operation;
 if(op==KG_SURFACE_UPLOAD&&im->revision!=client_io.revision&&!banks[back]&&
    im->handle==kg_surface_word(&client_io,0)&&im->token==client_io.token&&im->generation==client_io.generation)
  banks[back]=desktop_alloc(im->width*im->height*2);
 int e=kg_surface_receive_n(im,banks[back],secondary?KG_SURFACE_EXTRA_PIXELS:KG_SURFACE_PIXELS,&client_io,views[id].generation,client_io.token);
 if(!e){
  if(op==KG_SURFACE_CREATE||op==KG_SURFACE_DESTROY)discard_pixels(banks);
  else if(im->front==back&&banks[1-back]){k32_free(banks[1-back]);banks[1-back]=0;}
 }
 return e;
}
static void refresh_graphical(unsigned id){
 client_io=(KgRequest){.version=1,.size=sizeof client_io,.slot=id};
 if(k32_call(GUI_CLIENT_VIEW,(u32)&client_io,sizeof client_io))return;
 /* The scheduler can run between the session and client snapshots. A
  * future owner must not consume the registration edge of this snapshot. */
 if(client_io.token&&(!views[id].owned||client_io.generation!=views[id].generation))return;
 if(kg_surface_operation(client_io.operation)&&client_io.token&&views[id].owned&&client_io.generation==views[id].generation){
  unsigned secondary=kg_surface_word(&client_io,16);if(secondary>1){errors[id]=-22;return;}
  KgImage *image=secondary?&extra_images[id]:&images[id];
  int e=receive_surface(id,secondary);
  if(!e){GuiSurfaceAck ack={1,sizeof ack,id,client_io.generation,client_io.token,client_io.revision};e=k32_call(GUI_SURFACE_ACK,(u32)&ack,sizeof ack);}
  if(e)errors[id]=e;
  else if(client_io.operation!=KG_SURFACE_UPLOAD||(image->valid&&image->uploaded==image->width*image->height*2)){
   invalidate_owner(id);scene_window_damage(&scene,id+2,scene.window[id+2].r);
   for(unsigned i=0;i<CHILD_LIMIT;i++)if(children[i].id&&children[i].owner==id)scene_damage(&scene,children[i].bounds);
  }
  return;
 }
 if(!client_io.token||client_io.generation!=views[id].generation||!views[id].owned){
  discard_pixels(image_pixels[id]);discard_pixels(extra_pixels[id]);
  images[id]=extra_images[id]=(KgImage){0};
 }
 if(clients[id].token&&(clients[id].token!=client_io.token||clients[id].generation!=client_io.generation))
  drop_child_owner(id);
 if(close_token[id]){
  if(close_generation[id]!=views[id].generation||close_generation[id]!=client_io.generation||close_cancel[id]!=client_io.event.key||(client_io.token&&client_io.token!=close_token[id]))close_token[id]=0;
  else if(!client_io.token){scene_close(&scene,id+2);close_token[id]=0;capture=0;}
 }
 unsigned yes=views[id].owned&&views[id].kind==1&&client_io.generation==views[id].generation&&client_io.revision;
 if(scene.graphical[id]!=(int)yes)
  scene_damage(&scene,(Rect){300,(int)info.height-32,(int)info.width-300,32});
 scene.graphical[id]=yes;scene.menu[id]=yes&&client_io.token&&(client_io.event.control&KG_INPUT_MENU);
 if(yes&&client_io.token&&(clients[id].token!=client_io.token||clients[id].generation!=client_io.generation)){
  document_titles[id][0]=0;
  GuiWindow *w=&scene.window[id+2];scene_damage(&scene,(Rect){w->r.x,w->r.y,w->r.w+6,w->r.h+6});
  scene.restored[id]=(Rect){0};scene.placement[id]=0;
  w->r.w=client_io.width+16;w->r.h=client_io.height+KG_CLIENT_TRIM;
  w->r.x=id?scene.width-w->r.w-16:16;w->r.y=id?scene.height-w->r.h-40:40;
  if(w->r.y<40)w->r.y=40;
  restore_app_layout(id,views[id].program);
  scene_focus(&scene,id+2);scene_damage(&scene,w->r);
 }
 if(exit_pending&&clients[id].event.key!=client_io.event.key)exit_pending=0;
 if(!client_io.operation&&clients[id].token==client_io.token&&clients[id].generation==client_io.generation&&client_io.token){clients[id].event=client_io.event;return;}
 if(clients[id].revision!=client_io.revision||clients[id].generation!=client_io.generation||clients[id].token!=client_io.token){
  if(yes&&scene.window[id+2].open&&!scene.window[id+2].hidden)scene_window_damage(&scene,id+2,scene.window[id+2].r);
  if(client_io.operation==KG_FRAME&&primary_frames[id].front){
   k32_free(primary_frames[id].front);primary_frames[id].front=0;primary_frames[id].bytes=0;
  }
  canvas_cache[id].dirty=1;
  clients[id]=client_io;
 }
}
static Rect child_content(const ChildWindow *w){
 return (Rect){w->bounds.x+CHILD_BORDER,w->bounds.y+CHILD_TITLE,w->relative.w,w->relative.h};
}
static Rect child_damage(Rect r){
 if(r.w){r.w+=5;r.h+=5;}
 return r;
}
static int point_in(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x-r.x<r.w&&y-r.y<r.h;}
static int limit(int n,int low,int high){return n<low?low:n>high?high:n;}
static ChildWindow *find_child(unsigned id,unsigned owner){
 if(id)for(unsigned i=0;i<CHILD_LIMIT;i++)if(children[i].id==id&&children[i].owner==owner)return &children[i];
 return 0;
}
static Rect locate_child(const ChildWindow *w){
 const GuiWindow *root=&scene.window[w->owner+2];
 if(!root->open||root->hidden)return (Rect){0};
 int width=w->relative.w+2*CHILD_BORDER,height=w->relative.h+CHILD_TITLE+CHILD_BORDER;
 int x=limit(root->r.x+w->relative.x,8,(int)info.width-width-8);
 int y=limit(root->r.y+w->relative.y,40,(int)info.height-height-40);
 return (Rect){x,y,width,height};
}
static void sync_children(void){
 for(unsigned i=0;i<CHILD_LIMIT;i++)if(children[i].id){
  ChildWindow *w=&children[i];
  Rect next=locate_child(w);
  if(!same_rect(w->bounds,next)||layers_active!=scene.active){
   scene_damage(&scene,child_damage(w->bounds));w->bounds=next;
   scene_damage(&scene,child_damage(next));
  }
 }
 layers_active=scene.active;
 gui_state.layer_focus=scene.active>=2?child_focus[scene.active-2]:0;
}
static void drop_frame(KgDrawFrame *f){
 if(f->front)k32_free(f->front);
 if(f->staging)k32_free(f->staging);
 *f=(KgDrawFrame){0};
}
static void destroy_child(ChildWindow *w){
 unsigned owner=w->owner,id=w->id;
 scene_damage(&scene,child_damage(w->bounds));
 if(child_focus[owner]==id)child_focus[owner]=0;
 if(child_capture==id)child_capture=0;
 drop_canvas(&canvas_cache[K386_SLOT_LIMIT+(w-children)]);
 drop_frame(&w->frame);*w=(ChildWindow){0};
}
static void drop_child_owner(unsigned owner){
 document_titles[owner][0]=0;
 for(unsigned i=0;i<CHILD_LIMIT;i++)if(children[i].id&&children[i].owner==owner)destroy_child(&children[i]);
 drop_canvas(&canvas_cache[owner]);
 drop_frame(&primary_frames[owner]);
}
static unsigned child_min_width(unsigned kind){return kind==KG_WINDOW_DIALOG?328:96;}
static unsigned child_min_height(unsigned kind){return kind==KG_WINDOW_DIALOG?168:48;}
static int window_spec(const KgWindowSpec *spec){
 if(spec->kind<KG_WINDOW_NORMAL||spec->kind>KG_WINDOW_TOOLTIP||kt_cstr(spec->title,sizeof spec->title)<1||
    spec->x < -800||spec->x>800||spec->y < -600||spec->y>600||
    spec->width<child_min_width(spec->kind)||spec->width>info.width-24||
    spec->height<child_min_height(spec->kind)||spec->height>info.height-80-CHILD_TITLE-CHILD_BORDER)return -22;
 return 0;
}
static int configure_child(unsigned owner,const KgV2Header *r,const KgWindowSpec *spec){
 int e=window_spec(spec);if(e)return e;
 ChildWindow *w=find_child(r->window,owner);
 if(r->op==KG_WINDOW_CREATE){
  unsigned count=0;ChildWindow *free=0;
  for(unsigned i=0;i<CHILD_LIMIT;i++){
   ChildWindow *q=&children[i];
   if(!q->id){if(!free)free=q;continue;}
   if(q->owner!=owner)continue;
   count++;
   if(q->kind==spec->kind&&(q->kind==KG_WINDOW_DIALOG||q->kind==KG_WINDOW_POPUP))return -16;
  }
  if(!free||count>=CHILD_PER_OWNER)return -28;
  w=free;
  if(++scene.window_serial>0x7fffffffu)scene.window_serial=3;
  w->id=scene.window_serial;w->owner=owner;w->generation=views[owner].generation;w->token=clients[owner].token;w->kind=spec->kind;
 }else if(!w||w->kind!=spec->kind||w->generation!=views[owner].generation||
           w->token!=clients[owner].token)return -116;
 w->relative=(Rect){spec->x,spec->y,(int)spec->width,(int)spec->height};
 w->z=++child_z;
 kg_transport_copy(w->title,spec->title,sizeof w->title);
 if(w->kind!=KG_WINDOW_TOOLTIP)child_focus[owner]=w->id;
 scene_damage(&scene,child_damage(w->bounds));
 return r->op==KG_WINDOW_CREATE?(int)w->id:0;
}
static void cancel_frame(KgDrawFrame *f){
 if(f->staging)k32_free(f->staging);
 f->staging=0;f->total=f->received=0;
}
static int frame_request(KgDrawFrame *f,const KgV2Header *r,const u8 *data,unsigned bytes){
 if(r->op==KG_DRAW_PART){
  if(!f->staging||r->value!=f->received||!bytes||bytes>f->total-f->received){cancel_frame(f);return -22;}
  kg_transport_copy(f->staging+f->received,data,bytes);f->received+=bytes;return 0;
 }
 if(bytes)return -22;
 if(r->op==KG_DRAW_START){
  cancel_frame(f);
  if(!r->value||r->value>KG_V2_FRAME_BYTES||(r->value&3))return -22;
  f->staging=desktop_alloc(r->value);
  if(!f->staging)return -12;
  f->total=r->value;return 0;
 }
 if(r->value)return -22;
 if(r->op==KG_DRAW_CANCEL){cancel_frame(f);return 0;}
 if(r->op!=KG_DRAW_COMMIT)return -22;
 int e=f->staging&&f->received==f->total?kg_draw_validate(f->staging,f->total):-22;
 if(e){cancel_frame(f);return e;}
 if(f->front)k32_free(f->front);
 f->front=f->staging;f->bytes=f->total;f->staging=0;f->total=f->received=0;f->revision++;
 return 0;
}
static int launch_document(const ShellDocument *);
static int window_request(unsigned owner,const KgV2Header *r,unsigned bytes){
 const u8 *data=(const u8 *)(r+1);bytes-=sizeof *r;
 if(r->op==KG_WINDOW_DOCUMENT){
  if(r->window||bytes!=KG_RECENT_PATH||(r->value&~0x1ffu))return -22;
  ShellDocument doc={.volume=r->value&255,.bitmap=r->value>>8};
  kg_transport_copy(doc.path,data,bytes);
  if(!shell_valid_document(&doc))return -22;
  return launch_document(&doc);
 }
 if(r->op==KG_WINDOW_TITLE){
  if(bytes!=32||r->window||r->value||kt_cstr((const char *)data,32)<1)return -22;
  kg_transport_copy(document_titles[owner],data,32);
  scene_window_damage(&scene,owner+2,scene.window[owner+2].r);
  return 0;
 }
 if(r->op==KG_WINDOW_CREATE||r->op==KG_WINDOW_SET){
  if(bytes!=sizeof(KgWindowSpec)||r->value||((r->op==KG_WINDOW_CREATE)!=(!r->window)))return -22;
  return configure_child(owner,r,(const KgWindowSpec *)data);
 }
 ChildWindow *w=find_child(r->window,owner);
 if(r->window&&(!w||w->generation!=views[owner].generation||w->token!=clients[owner].token))return -116;
 if(r->op==KG_WINDOW_DESTROY){
  if(!w||bytes||r->value)return -22;
  destroy_child(w);return 0;
 }
 KgDrawFrame *f=w?&w->frame:&primary_frames[owner];
 int e=frame_request(f,r,data,bytes);
 if(!e&&r->op==KG_DRAW_COMMIT){
  canvas_cache[w?K386_SLOT_LIMIT+(unsigned)(w-children):owner].dirty=1;
  if(w)scene_damage(&scene,child_damage(w->bounds));
  else scene_window_damage(&scene,owner+2,scene.window[owner+2].r);
 }
 return e;
}
static int process_mailboxes(void){
 int processed=0;
 static u32 packet[KG_V2_PACKET_BYTES/4];
 for(unsigned id=0;id<(unsigned)scene.slots;id++){
  KgV2Channel *c=&shared.channel[id];
  /* K32HOST publishes the exact byte count last and does not replace a
   * pending request of this owner. A later process may reuse the slot. */
  unsigned bytes=*(volatile u32 *)&c->header.bytes;
  if(!bytes||!views[id].owned||c->header.generation!=views[id].generation||
     !clients[id].token||c->header.token!=clients[id].token)continue;
  KgV2Mailbox owner=c->header;
  int result=-22;
  if(bytes>=sizeof(KgV2Header)&&bytes<=sizeof c->packet&&!(bytes&3)){
   kg_transport_copy(packet,c->packet,bytes);
   if(c->header.ticket!=owner.ticket||c->header.generation!=owner.generation||c->header.token!=owner.token||c->header.bytes!=bytes)continue;
   result=window_request(id,(const KgV2Header *)packet,bytes);
  }
  if(c->header.ticket==owner.ticket&&c->header.generation==owner.generation&&c->header.token==owner.token){
   c->header.result=result;
   __asm__ volatile("":::"memory");
   *(volatile u32 *)&c->header.bytes=0;
   processed=1;
  }
 }
 return processed;
}

static void launch_app(int act,const char *document){
 /* An app can finish between GUI timer events. Decide from the monitor's
  * current state rather than rejecting an available slot from the cache. */
 refresh();
 unsigned id=0;
 while(id<(unsigned)scene.slots&&(views[id].state==1||views[id].state==2||views[id].state==3||(views[id].state==4&&!views[id].owned)))id++;
 if(id==(unsigned)scene.slots){
  int grown=scene.dynamic&&id<K386_SLOT_LIMIT?reserve_windows(id+1):-16;
  if(!grown)grown=k32_call(GUI_CAPACITY,1,0);
  if(grown<0){
   scene.action_result=grown;scene_damage(&scene,scene.window[0].r);
   scene_notice_set(&scene,grown==-8?GN_NO_MEMORY:GN_SLOTS_FULL);return;
  }
  sync_windows();
  if(id>=(unsigned)scene.slots)return;
 }
 const ShellApp *app=shell_app(act);if(!app)return;
 const char *path=document?document:app->command;
 for(unsigned i=0;i<128;i++){paths[id][i]=path[i];if(!path[i])break;}
 errors[id]=session_command(id,GS_CREATE,0);scene.action_result=errors[id];
 if(!errors[id]){shell_record_launch(&scene,act);scene_focus(&scene,id+2);}
 else {
  scene_damage(&scene,scene.window[0].r);
  scene_notice_set(&scene,errors[id]==-2?GN_APP_MISSING:errors[id]==-8?GN_NO_MEMORY:GN_START_FAILED);
 }
 refresh();
}
static int launch_document(const ShellDocument *d){
 char command[64];const char *program=d->bitmap?"KGIMAGE.EXE":"KGEDIT.EXE";unsigned n=0;
 while(*program)command[n++]=*program++;
 command[n++]=' ';command[n++]='@';command[n++]=d->volume?'A'+d->volume-1:'-';command[n++]=' ';
 for(unsigned i=0;i<KG_RECENT_PATH;i++){
  char ch=d->path[i];command[n++]=ch;
  if(!ch){scene.action_result=-16;launch_app(d->bitmap?ACT_IMAGE:ACT_EDITOR,command);return scene.action_result;}
 }
 return -22;
}
static void launch_recent(void){
 const ShellDocument *d=shell_document(&scene,scene.document_index);
 if(d&&shell_valid_document(d))launch_document(d);
}
enum { PINS_MAGIC=0x3150474b };
static void load_pins(void){
 u32 data[2]={0};
 pins_available=layout_available&&!kg_state_read(KG_PINS_FILE,data,sizeof data,&pins_revision);
 if(pins_available&&data[0]==PINS_MAGIC)scene.app_pins=data[1]&0xfff;
}
static void save_pins(void){
 if(!pins_available)return;
 u32 data[]={PINS_MAGIC,scene.app_pins},hash=2166136261u;
 int e=k32_io_save(KG_PINS_FILE,data,sizeof data,&pins_revision);
 if(e>=0){
  for(unsigned i=0;i<sizeof data;i++)hash=(hash^((const u8 *)data)[i])*16777619u;
  pins_revision=(K32Revision){1,sizeof data,hash};
 }else scene_notice_set(&scene,GN_LAYOUT_SAVE_FAILED);
}
static void load_history(void){
 ShellHistory saved={0};
 history_available=!kg_state_read(KG_HISTORY_FILE,&saved,sizeof saved,&history_revision);
 if(!history_available||!history_revision.exists)return;
 if(shell_history_valid(&saved))scene.history=saved;
 else history_available=0;
}
static void save_history(void){
 if(!scene.history_dirty||!history_available)return;
 ShellHistory saved={.version=1,.recent_apps=scene.history.recent_apps};
 for(unsigned i=0;i<saved.recent_apps;i++)saved.app_recent[i]=scene.history.app_recent[i];
 for(unsigned i=0;i<scene.history.document_count;i++){
  ShellDocument *doc=&scene.history.documents[i];
  if(!doc->volume)saved.documents[saved.document_count++]=*doc;
 }
 int e=k32_io_save(KG_HISTORY_FILE,&saved,sizeof saved,&history_revision);
 if(e>=0){
  u32 hash=2166136261u;const u8 *p=(const u8 *)&saved;
  for(unsigned i=0;i<sizeof saved;i++)hash=(hash^p[i])*16777619u;
  history_revision=(K32Revision){1,sizeof saved,hash};
  scene.history_dirty=0;
 }else scene_notice_set(&scene,GN_HISTORY_SAVE_FAILED);
}
static void collect_history(void){
 const volatile KgRecentDocument *docs=shared.legacy.documents;
 for(;;){
  unsigned serial=~0u,index=KG_RECENT_COUNT;
  for(unsigned i=0;i<KG_RECENT_COUNT;i++)if(docs[i].serial>history_serial&&docs[i].serial<serial){
   serial=docs[i].serial;index=i;
  }
  if(index==KG_RECENT_COUNT)return;
  ShellDocument doc={.volume=docs[index].volume,.bitmap=docs[index].bitmap};
  char destination[KG_RECENT_PATH];
  for(unsigned i=0;i<KG_RECENT_PATH;i++){doc.path[i]=docs[index].path[i];destination[i]=docs[index].destination[i];}
  if(docs[index].serial!=serial)return;
  history_serial=serial;
  if(destination[0]){if(shell_follow_move(&scene,doc.path,destination))save_history();}
  else shell_accept_document(&scene,&doc);
 }
}
static void follow_cursor(unsigned id){
 int cell=preferences.large?16:8;
 GuiWindow *w=&scene.window[id+2];int cols=(w->r.w-16)/cell,rows=(w->r.h-104)/(cell*2);
 int x=scene.scroll_x[id],y=scene.scroll_y[id];
 if((int)views[id].column<x)x=views[id].column;
 if((int)views[id].column>=x+cols)x=(int)views[id].column-cols+1;
 if((int)views[id].row<y)y=views[id].row;
 if((int)views[id].row>=y+rows)y=(int)views[id].row-rows+1;
 if(x!=scene.scroll_x[id]||y!=scene.scroll_y[id]){scene.scroll_x[id]=x;scene.scroll_y[id]=y;scene_damage(&scene,w->r);}
}
static void begin_run(unsigned id){
 editing[id]=1;lengths[id]=0;paths[id][0]=0;
 GuiWindow *w=&scene.window[id+2];scene_damage(&scene,(Rect){w->r.x+8,w->r.y+70,w->r.w-16,72});
}
static unsigned key_modifiers;
static void action(int act){
 unsigned id=scene.slot;
 if(act==ACT_NOTICE_INPUT)return;
 if(act==ACT_PIN_CHANGED){save_pins();return;}
 if(act==ACT_HISTORY_CHANGED){save_history();return;}
 if(act==ACT_OPEN_RECENT){launch_recent();return;}
 if(act>=ACT_CALCULATOR){launch_app(act,0);return;}
 if(act==ACT_START||act==ACT_STOP){
  scene.action_result=k32_call(GUI_PROOF,act==ACT_START?1:2,0);scene_damage(&scene,scene.window[1].r);
  scene_notice_set(&scene,scene.action_result<0?GN_WORKER_FAILED:act==ACT_START?GN_WORKERS_STARTED:GN_WORKERS_STOPPED);
  refresh();return;
 }
 if(act<ACT_NEW)return;
 if(act==ACT_SCROLL){following[id]=0;return;}
 if(act==ACT_RUN){begin_run(id);return;}
 int was_editing=editing[id],old_error=errors[id];
 if(act==ACT_KEY&&editing[id]){
  unsigned k=scene.key;int n=lengths[id];
  if(k==27)editing[id]=0;
  else if(k==8&&n)paths[id][--n]=0;
  else if(k>=32&&k<=126&&n<127){paths[id][n++]=k;paths[id][n]=0;}
  else if(k==13&&n){
   errors[id]=session_command(id,GS_CREATE,0);
   if(!errors[id])editing[id]=0;
   else scene_notice_set(&scene,errors[id]==-2?GN_APP_MISSING:GN_SESSION_FAILED);
  }
  lengths[id]=n;
  scene_damage(&scene,scene.window[id+2].r);
 }else if(act==ACT_NEW){
  if(!views[id].owned&&!views[id].state){
   const char *p="KSH.EXE";for(int i=0;i<8;i++)paths[id][i]=p[i];
   errors[id]=session_command(id,GS_CREATE,0);
   if(errors[id])scene_notice_set(&scene,errors[id]==-2?GN_APP_MISSING:GN_SESSION_FAILED);
  }
 }else {
  unsigned op=act==ACT_KEY?GS_KEY:act==ACT_END?GS_END:act==ACT_PAUSE?GS_PAUSE:act==ACT_RESUME?GS_RESUME:GS_RESTART;
  if(act==ACT_KEY&&scene.graphical[id]){
   if(clients[id].token){KgEvent event={.type=KG_KEY,.key=scene.key,.control=scene.key==KG_MENU_KEY?0:key_modifiers};errors[id]=client_event(id,&event);}
  }else errors[id]=session_command(id,op,scene.key);
  if(act==ACT_KEY&&!scene.graphical[id])following[id]=3;
  if(act==ACT_RESTART&&!errors[id])scene.scroll_x[id]=scene.scroll_y[id]=0;
 }
 /* Enter in the desktop Run field is not a keystroke to the child. If a fast
  * child already printed, following its cursor here would scroll the newly
  * opened terminal away from its initial viewport. */
 refresh();if(act==ACT_KEY&&!was_editing&&!editing[id]&&!scene.graphical[id])follow_cursor(id);
 GuiWindow *w=&scene.window[id+2];
 if(act==ACT_KEY&&!was_editing&&!editing[id]){
  if(old_error!=errors[id])scene_damage(&scene,(Rect){w->r.x,w->r.y+w->r.h-32,w->r.w,32});
 }else if(act==ACT_KEY&&editing[id])scene_damage(&scene,(Rect){w->r.x+8,w->r.y+70,w->r.w-16,72});
 else scene_damage(&scene,w->r);
}
static void input_focus(void){
 unsigned id=scene.active>=2?(unsigned)scene.active-2:0;
 unsigned on=0;
 if(scene.shell_page||(!scene.active&&(scene.help||scene.launcher_focus)))on=2;
 else if(scene.active>=2&&scene.window[scene.active].open&&!scene.window[scene.active].hidden)on=editing[id]?2:views[id].owned?1:0;
 session_command(id,GS_FOCUS,on);
}

static u32 rgb(unsigned r,unsigned g,unsigned b){return info.bpp==1?16+(r+25)/51*36+(g+25)/51*6+(b+25)/51:(r>>3)<<11|(g>>2)<<5|(b>>3);}
static u32 color(unsigned n){
 if(preferences.theme==KG_THEME_CONTRAST){
  if(n==0||n==4||n==10||n==11)return rgb(0,0,0);
  if(n==2||n==3||n==7)return rgb(255,255,255);
 }
 u32 c=info.colors[n];return info.bpp==1?n:((c>>19)<<11)|(((c>>10)&63)<<5)|((c>>3)&31);
}
static void box(int x,int y,int w,int h,u32 c){
 int right=x+w,bottom=y+h;
 if(x<clip.x)x=clip.x;
 if(y<clip.y)y=clip.y;
 if(right>clip.x+clip.w)right=clip.x+clip.w;
 if(bottom>clip.y+clip.h)bottom=clip.y+clip.h;
 if(right<=x||bottom<=y)return;
 for(int row=y;row<bottom;row++){
  unsigned n=right-x;
  if(info.bpp==1){u8 *p=pixel(x,row);
   if(n==1)*p=(u8)c;else __asm__ volatile("cld; rep stosb":"+D"(p),"+c"(n):"a"(c):"memory","cc");
  }else {u16 *p=(u16 *)pixel(x,row);
   if(n==1)*p=(u16)c;else __asm__ volatile("cld; rep stosw":"+D"(p),"+c"(n):"a"(c):"memory","cc");
  }
 }
}
static const u8 *glyph(unsigned code){
 for(unsigned i=0;i<128;i++)if(glyph_cache[i].code==code)return glyph_cache[i].bitmap;
 unsigned i=glyph_slot++%128;GuiGlyph r={.version=1,.size=sizeof r,.code=code};
 if(k32_call(GUI_FONT,(u32)&r,sizeof r)||r.columns!=kt_glyph(code)){
  for(unsigned j=0;j<32;j++)r.bitmap[j]=font[('?' -32)*16+j%16];
 }
 glyph_cache[i].code=code;for(unsigned j=0;j<32;j++)glyph_cache[i].bitmap[j]=r.bitmap[j];return glyph_cache[i].bitmap;
}
static void text(int x,int y,const char *s,u32 c){
 if(y+16<=clip.y||y>=clip.y+clip.h)return;
 for(;*s;){unsigned cells=kt_unit(s,s[1]?2:1),ch=(u8)*s;
  if(!cells){cells=1;ch='?';}
  unsigned code=cells==2?(ch<<8)|(u8)s[1]:ch;const u8 *bits_data;
  s+=cells;int origin=x;x+=cells*8;
  if(ch==' '||x<=clip.x||origin>=clip.x+clip.w||y+16<=clip.y||y>=clip.y+clip.h)continue;
  bits_data=code>=32&&code<=126?font+(code-32)*16:glyph(code);
  for(int row=0;row<16;row++){
   int yy=y+row;if(yy<clip.y||yy>=clip.y+clip.h)continue;
   u8 *line=pixel(tile.x,yy);
   for(unsigned col=0;col<cells*8;col++)if((bits_data[col/8*16+row]&(128>>(col%8)))&&origin+(int)col>=clip.x&&origin+(int)col<clip.x+clip.w){
    u8 *p=line+(origin+(int)col-tile.x)*info.bpp;if(info.bpp==1)*p=(u8)c;else *(u16 *)p=(u16)c;
   }
  }
 }
}
/* Scale in half-pixels. At 150% adjacent source pixels alternate widths. */
static void text_scaled(int x,int y,const char *s,u32 c,unsigned scale){
 if(y+32<=clip.y||y>=clip.y+clip.h)return;
 for(;*s;){
  unsigned cells=kt_unit(s,s[1]?2:1),ch=(u8)*s;
  if(!cells){cells=1;ch='?';}
  unsigned code=cells==2?(ch<<8)|(u8)s[1]:ch;s+=cells;
  if(ch!=' '&&x<clip.x+clip.w&&x+(int)cells*16>clip.x&&y<clip.y+clip.h&&y+32>clip.y){
   const u8 *bits=code>=32&&code<=126?font+(code-32)*16:glyph(code);
   for(unsigned row=0;row<16;row++)for(unsigned col=0;col<cells*8;col++)
    if(bits[col/8*16+row]&(128>>(col%8))){
     unsigned a=col*scale/2,b=row*scale/2;
     box(x+a,y+b,(col+1)*scale/2-a,(row+1)*scale/2-b,c);
    }
  }
  x+=cells*4*scale;
 }
}
static void text_double(int x,int y,const char *s,u32 c){text_scaled(x,y,s,c,4);}
static void ui_label(int x,int y,const char *s,u32 c){text(x,y,KU(s),c);}
static void number(int x,int y,u32 n,u32 c){char rev[10],out[11];unsigned k=0,i=0;do{rev[k++]=(char)('0'+n%10);n/=10;}while(n);while(k)out[i++]=rev[--k];out[i]=0;text(x,y,out,c);}
static void button(int x,int y,int w,const char *s);
static u32 style_color(u32 value){return rgb(value>>16,(value>>8)&255,value&255);}
static void style_box(int x,int y,int w,int h,u32 value){box(x,y,w,h,style_color(value));}
static void style_label(int x,int y,const char *s,u32 value){text(x,y,s,style_color(value));}
static void style_outline(int x,int y,int w,int h,int thickness,u32 value){
 style_box(x,y,w,thickness,value);style_box(x,y+h-thickness,w,thickness,value);
 style_box(x,y,thickness,h,value);style_box(x+w-thickness,y,thickness,h,value);
}
static void styled_button(int x,int y,int w,int h,const char *s,unsigned role,unsigned state){
 style_box(x,y,w,h,desktop_button_fill(role,state));
 style_outline(x,y,w,h,1,DESKTOP_COLOR_BORDER);
 if(state&DESKTOP_CONTROL_FOCUSED)
  style_outline(x,y,w,h,DESKTOP_FOCUS_WIDTH,DESKTOP_COLOR_FOCUS);
 style_label(x+(w-8*(int)k32_len(s))/2,y+(h-16)/2,s,
  state&DESKTOP_CONTROL_DISABLED?DESKTOP_COLOR_MUTED:DESKTOP_COLOR_INK);
}
static const KGalleryPainter gallery_painter={.label=style_label,.button=styled_button,.rectangle=style_box};
static void draw_notice(void){
 static const char *const messages[]={
  [GN_SLOTS_FULL]="No free app slot. End a session.",
  [GN_START_FAILED]="App could not start. Try again.",
  [GN_APP_MISSING]="App missing. Check the boot disk.",
  [GN_WORKERS_STARTED]="CPU workers started.",
  [GN_WORKERS_STOPPED]="CPU workers stopped.",
  [GN_WORKER_FAILED]="Worker action failed. Check the slots.",
  [GN_SESSION_FAILED]="Session failed. Check the command.",
  [GN_APP_FAULTED]="App stopped unexpectedly. Reopen it.",
  [GN_LAYOUT_SAVE_FAILED]="Window layout could not be saved.",
  [GN_HISTORY_SAVE_FAILED]="Recent items could not be saved.",
  [GN_DOCUMENT_PIN_LIMIT]="Unpin a document before adding another.",
  [GN_SAVED]="Saved successfully.",
  [GN_SAVE_FAILED]="Save failed. Check the app.",
  [GN_COPIED]="Copy completed.",
  [GN_COPY_FAILED]="Copy failed. Check the app.",
  [GN_CANCELLED]="Operation cancelled.",
  [GN_NO_MEMORY]="Not enough memory to start the app."
 };
 if(!scene.notice)return;
 Rect r=scene_notice_rect(&scene);
 int success=scene.notice==GN_WORKERS_STARTED||scene.notice==GN_WORKERS_STOPPED||scene.notice==GN_SAVED||scene.notice==GN_COPIED||scene.notice==GN_CANCELLED;
 style_box(r.x,r.y,r.w,r.h,DESKTOP_COLOR_PAPER);
 style_outline(r.x,r.y,r.w,r.h,1,DESKTOP_COLOR_BORDER);
 style_box(r.x,r.y,DESKTOP_SPACE_SMALL,r.h,success?DESKTOP_COLOR_SUCCESS:DESKTOP_COLOR_DANGER);
 style_label(r.x+DESKTOP_SPACE_LARGE,r.y+(r.h-16)/2,KU(messages[scene.notice]),DESKTOP_COLOR_INK);
 style_label(r.x+r.w-DESKTOP_SPACE_LARGE,r.y+(r.h-16)/2,"x",DESKTOP_COLOR_INK);
}
static const u8 *video_glyph(void *unused,unsigned code){(void)unused;return code>=32&&code<=126?font+(code-32)*16:glyph(code);}
static void terminal_video(unsigned id,Rect area){
 KvCanvas *v=video_cache[id];KvMeta *m=&v->meta;
 unsigned w=m->flags&KV_GRAPH?m->width:640,h=m->flags&KV_GRAPH?m->height:400;
 if(!w||w>640||!h||h>400||!m->columns||!m->rows)return;
 if(video_composed_slot!=id||video_composed_revision!=video_revision[id]||video_composed_generation!=video_generation[id]||video_composed_phase!=terminal_phase){
  if(!video_pixels||video_pixel_bytes<w*h){
   if(video_pixels)k32_free(video_pixels);
   video_pixels=desktop_alloc(w*h);video_pixel_bytes=video_pixels?w*h:0;video_composed_slot=~0u;
  }
  if(!video_pixels)return;
  kt_video_compose(v,video_pixels,terminal_phase,video_glyph,0);video_composed_slot=id;video_composed_revision=video_revision[id];video_composed_generation=video_generation[id];video_composed_phase=terminal_phase;
 }
 u32 colors[25];for(unsigned i=0;i<16;i++)colors[i]=rgb(m->palette[i][0]*17,m->palette[i][1]*17,m->palette[i][2]*17);
 for(unsigned i=0;i<8;i++)colors[16+i]=rgb(i&2?255:0,i&4?255:0,i&1?255:0);
 colors[24]=rgb(0,0,0);
 static u16 source_x[800];
 int dw=area.w,dh=area.h;
 unsigned left=0,top=0,span_x=w,span_y=h;
 if(preferences.large&&!(m->flags&KV_GRAPH)&&(m->flags&KV_TEXT)){
  unsigned cols=(unsigned)scene.scroll_x[id],rows=(unsigned)scene.scroll_y[id];
  if(cols>=m->columns)cols=m->columns-1;
  if(rows>=m->rows)rows=m->rows-1;
  left=cols*w/m->columns;top=rows*h/m->rows;
  int maxw=(m->columns-cols)*16,maxh=(m->rows-rows)*32;
  if(dw>maxw)dw=maxw;
  if(dh>maxh)dh=maxh;
  span_x=((unsigned)dw*w+m->columns*16-1)/(m->columns*16);
  span_y=((unsigned)dh*h+m->rows*32-1)/(m->rows*32);
  if(span_x>w-left)span_x=w-left;
  if(span_y>h-top)span_y=h-top;
 }else if(dw*(int)h>dh*(int)w)dw=dh*w/h;else dh=dw*h/w;
 if(dw<=0||dh<=0)return;
 for(int i=0;i<dw;i++)source_x[i]=left+i*span_x/dw;
 for(int yy=clip.y;yy<clip.y+clip.h&&yy<area.y+dh;yy++){
  unsigned sy=top+(yy-area.y)*span_y/dh;u8 *p=pixel(clip.x,yy);
  for(int xx=clip.x;xx<clip.x+clip.w&&xx<area.x+dw;xx++){
   unsigned sx=source_x[xx-area.x];u32 c=colors[video_pixels[sy*w+sx]];
   if(info.bpp==1)*p++=(u8)c;else {*(u16 *)p=(u16)c;p+=2;}
  }
 }
}
static void terminal_button(unsigned id,unsigned focus,int x,int y,int w,const char *name){
 button(x,y,w,name);
 if(scene.active==(int)id+2&&scene.terminal_focus==focus)
  style_outline(x,y,w,28,DESKTOP_FOCUS_WIDTH,DESKTOP_COLOR_FOCUS);
}
static void terminal(unsigned id,int x,int y,int width,int height){
 GuiSessionView *v=&views[id];
 const char *names[]={"Run","Stop","Resume","End","Again"};
 for(int i=0;i<5;i++)terminal_button(id,i+1,x+8+i*64,y+36,60,names[i]);
 KvCanvas *video=id<4&&video_generation[id]==v->generation?video_cache[id]:0;
 int scale=preferences.large&&(!video||!(video->meta.flags&KV_GRAPH))?2:1;
 int cell=8*scale,line_height=16*scale,cols=(width-16)/cell,rows=(height-104)/line_height;
 box(x+8,y+70,cols*cell,rows*line_height,terminal_valid[id]&&!v->kind?rgb(0,0,0):color(0));
 Rect before=clip;Rect area={x+8,y+70,cols*cell,rows*line_height};
 int right=clip.x+clip.w,bottom=clip.y+clip.h;
 if(clip.x<area.x)clip.x=area.x;
 if(clip.y<area.y)clip.y=area.y;
 if(right>area.x+area.w)right=area.x+area.w;
 if(bottom>area.y+area.h)bottom=area.y+area.h;
 clip.w=right>clip.x?right-clip.x:0;clip.h=bottom>clip.y?bottom-clip.y:0;
 if(video&&clip.w&&clip.h)terminal_video(id,area);
 for(int row=(clip.y-area.y)/line_height;!video&&clip.w&&clip.h&&row<rows&&area.y+row*line_height<clip.y+clip.h;row++){
  int rr=row+scene.scroll_y[id];if(rr>=25)break;
  if(terminal_valid[id]&&terminals[id].generation==v->generation&&!v->kind){
   const u16 *codes=terminals[id].codes+rr*80;
   u16 row_glyphs[80];u8 row_halves[80];k98_row(codes,row_glyphs,row_halves);
   for(int col=0;col<cols&&col+scene.scroll_x[id]<80;col++){
    unsigned at=col+scene.scroll_x[id],half=row_halves[at],code=row_glyphs[at],attr=terminals[id].attributes[rr*80+at];
    if(code==' '&&!(attr&28))continue;
    const u8 *bitmap=kt_video_gaiji(0,codes[at-half]);
    if(!bitmap)bitmap=code>=32&&code<=126?font+(code-32)*16:glyph(code);
    u32 ink=rgb((k98_rgb(attr)>>16)&255,(k98_rgb(attr)>>8)&255,k98_rgb(attr)&255);
    int xx=x+8+col*cell,yy=y+70+row*line_height;
    for(unsigned scan=0;scan<16;scan++){
     unsigned bits=k98_ink(bitmap[half*16+scan],attr,scan,terminal_phase,0);
     if(scale==2){for(unsigned bit=0;bit<8;bit++)if(bits&(128>>bit))box(xx+2*bit,yy+2*scan,2,2,ink);continue;}
     int py=yy+scan;if(py<clip.y||py>=clip.y+clip.h)continue;
     for(unsigned bit=0;bit<8;bit++)if(bits&(128>>bit)){int px=xx+bit;if(px<clip.x||px>=clip.x+clip.w)continue;
      u8 *p=pixel(px,py);if(info.bpp==1)*p=(u8)ink;else *(u16 *)p=(u16)ink;}
    }
   }
   continue;
  }
  char line[81];int col=0;
  for(;col<cols&&col+scene.scroll_x[id]<80;col++)line[col]=v->screen[rr*80+col+scene.scroll_x[id]];
  line[col]=0;
  if(scale==2)text_double(x+8,y+70+row*line_height,line,color(7));
  else text(x+8,y+70+row*line_height,line,color(7));
 }
 if(!video&&v->owned&&(v->state==1||v->state==2)&&scene.active==(int)id+2){
  unsigned half=0,code=32;if(terminal_valid[id]&&v->row<25&&v->column<80)code=k98_glyph(terminals[id].codes+v->row*80,v->column,&half);
  box(x+8+((int)v->column-(int)half-scene.scroll_x[id])*cell,y+70+14*scale+((int)v->row-scene.scroll_y[id])*line_height,code>255?2*cell:cell,2*scale,color(6));
 }
 clip=before;
 int yy=y+height-30;const char *arrows[]={"Left","Right","Up","Down"};
 for(int i=0;i<4;i++)terminal_button(id,i+6,x+8+i*48,yy,44,arrows[i]);
 if(scene.command[id]||scene.shell[id]){
  button(x+206,yy,60,scene.command[id]?"Enter":"Cancel");
  button(x+270,yy,60,scene.command[id]?"Esc":"EOF");
 }else ui_label(x+208,yy+6,errors[id]?"Error:":!v->owned&&v->state?"Other owner":v->state==1?"Running":v->state==2?"Waiting":v->state==3?"Stopped":v->state==4?"Faulted":"Ended",color(10));
 if(errors[id]&&!scene.command[id]&&!scene.shell[id])number(x+264,yy+6,-errors[id],color(10));
 text(x+width-18,y+height-18,"/",color(10));
 if(editing[id]){
  box(x+8,y+70,width-16,72,color(3));ui_label(x+16,y+78,"Run (End current first):",color(0));
  int n=lengths[id],visible=(width-40)/8,start=n>visible?n-visible:0;
  text(x+16,y+102,paths[id]+start,color(0));box(x+16+(n-start)*8,y+116,8,2,color(4));
  ui_label(x+16,y+126,"Enter: start   Esc: cancel",color(10));
 }
}
/* The same colours go through the hardware DAC and the RGB565 renderer. */
static u32 tone(unsigned i){return info.bpp==1?232+i:style_color(kg_desktop_palette[i]);}
static u32 panel(void){return preferences.theme==KG_THEME_CLASSIC?tone(KG_MIST):style_color(kg_chrome_themes[preferences.theme].face);}
static u32 paper(void){return preferences.theme==KG_THEME_CLASSIC?tone(KG_FROST):style_color(kg_chrome_themes[preferences.theme].button);}
static u32 ink(void){return preferences.theme==KG_THEME_CLASSIC?tone(KG_INK):style_color(kg_chrome_themes[preferences.theme].ink);}
static u32 accent(void){return preferences.theme==KG_THEME_CONTRAST?color(0):tone(KG_BLUE);}
static u32 hairline(void){return preferences.theme==KG_THEME_CLASSIC?tone(KG_RULE):style_color(kg_chrome_themes[preferences.theme].edge);}

/* Two stepped corners. All primitives respect the current damage clip. */
static void pad(Rect r,u32 c){
 box(r.x+2,r.y,r.w-4,r.h,c);
 box(r.x,r.y+2,2,r.h-4,c);box(r.x+r.w-2,r.y+2,2,r.h-4,c);
 box(r.x+1,r.y+1,1,r.h-2,c);box(r.x+r.w-2,r.y+1,1,r.h-2,c);
}
static void keycap(Rect r,u32 face,u32 edge){
 pad(r,edge);
 pad((Rect){r.x+1,r.y+1,r.w-2,r.h-2},face);
}
static void client_button_label(int x,int y,const KgDraw *d,u32 fg){
 int n=k32_len(d->text),cols=(d->w-4)/16;
 if(preferences.large&&d->h>=34&&n<=cols){
  text_double(x+(d->w-16*n)/2,y+(d->h-32)/2,d->text,fg);return;
 }
 if(preferences.large&&d->h>=64&&cols>=2&&d->id>=KM_ITEM&&d->id<KM_ITEM+KM_MAX){
  unsigned split=kt_prefix(d->text,n,cols),rest=split;
  for(unsigned i=split;i>0;i--)if(d->text[i]==' '&&n-(int)i-1<=cols){split=i;rest=i+1;break;}
  char first[48],last[48];
  for(unsigned i=0;i<split;i++)first[i]=d->text[i];
  first[split]=0;
  unsigned size=kt_prefix(d->text+rest,n-rest,cols);
  for(unsigned i=0;i<size;i++)last[i]=d->text[rest+i];
  last[size]=0;
  text_double(x+(d->w-16*(int)split)/2,y,first,fg);
  text_double(x+(d->w-16*(int)size)/2,y+32,last,fg);return;
 }
 if(preferences.large&&d->h>=26&&n*12<=d->w-4){
  text_scaled(x+(d->w-12*n)/2,y+(d->h-24)/2,d->text,fg,3);return;
 }
 text(x+(d->w-8*n)/2,y+(d->h-16)/2,d->text,fg);
}
static Rect intersect(Rect a,Rect b){
 int x=a.x>b.x?a.x:b.x,y=a.y>b.y?a.y:b.y;
 int right=a.x+a.w<b.x+b.w?a.x+a.w:b.x+b.w;
 int bottom=a.y+a.h<b.y+b.h?a.y+a.h:b.y+b.h;
 return (Rect){x,y,right>x?right-x:0,bottom>y?bottom-y:0};
}
static void line(int x,int y,int x2,int y2,u32 c){
 int dx=x<x2?x2-x:x-x2,dy=y<y2?y-y2:y2-y;
 int sx=x<x2?1:-1,sy=y<y2?1:-1,error=dx+dy;
 for(;;){
  if(point_in(clip,x,y)){u8 *p=pixel(x,y);p[0]=c;if(info.bpp==2)p[1]=c>>8;}
  if(x==x2&&y==y2)break;
  int twice=error*2;
  if(twice>=dy){error+=dy;x+=sx;}
  if(twice<=dx){error+=dx;y+=sy;}
 }
}
static unsigned gradient_channel(unsigned a,unsigned b,unsigned offset,unsigned span){
 return (a*(span-offset)+b*offset)/span;
}
static void shade_rect(const KgDraw *d,int x,int y){
 int start=clip.y>y?clip.y-y:0,end=clip.y+clip.h-y;
 if(end>d->h)end=d->h;
 unsigned span=d->h>1?(unsigned)d->h-1:1;
 for(int row=start;row<end;row++){
  if(d->op==KG_GRADIENT){
   unsigned a=d->color,b=d->id;
   box(x,y+row,d->w,1,rgb(gradient_channel(a>>16,b>>16,row,span),
    gradient_channel((a>>8)&255,(b>>8)&255,row,span),gradient_channel(a&255,b&255,row,span)));
  }else{
   int radius=d->id,edge=row<d->h-1-row?row:d->h-1-row,inset=0;
   if(edge<radius){
    int dy=radius-edge-1;
    while(inset<radius&&(radius-inset-1)*(radius-inset-1)+dy*dy>radius*radius)inset++;
   }
   box(x+inset,y+row,d->w-2*inset,1,style_color(d->color));
  }
 }
}
static u32 client_color(u32 value){
 if(value==DESKTOP_COLOR_ON_ACCENT)return color(7);
 if((value==DESKTOP_COLOR_SELECTION||value==DESKTOP_COLOR_HIGHLIGHT)&&preferences.theme!=KG_THEME_CLASSIC)
  return preferences.theme==KG_THEME_CONTRAST?tone(KG_GOLD):tone(KG_BLUE);
 if(value==DESKTOP_COLOR_SURFACE)return panel();
 if(value==DESKTOP_COLOR_INK)return ink();
 if(value==DESKTOP_COLOR_ACCENT||value==0x327ac0)return accent();
 if(value==DESKTOP_COLOR_BORDER)return hairline();
 if(value==DESKTOP_COLOR_SECONDARY_BUTTON)return paper();
 if(preferences.theme!=KG_THEME_CLASSIC){
  const KgChromeTheme *t=&kg_chrome_themes[preferences.theme];
  switch(value){
   case 0x263e58:case 0x466581:value=t->ink;break;
   case DESKTOP_COLOR_MUTED:value=t->muted;break;
   case DESKTOP_COLOR_DISABLED:value=t->disabled;break;
   case DESKTOP_COLOR_PAPER:value=t->face;break;
   case DESKTOP_COLOR_PRIMARY_BUTTON:value=t->button;break;
  }
 }
 return style_color(value);
}
static void render_draw(unsigned id,Rect area,const KgRequest *r,const KgDraw *d){
  int xx=area.x+d->x,yy=area.y+d->y;
  u32 c=d->op<=KG_BUTTON||d->op==KG_TEXT_DOUBLE?client_color(d->color):style_color(d->color);
  if(d->op==KG_RECT)box(xx,yy,d->w,d->h,c);
  if(d->op==KG_TEXT)text(xx,yy,d->text,c);
  if(d->op==KG_TEXT_DOUBLE)text_double(xx,yy,d->text,c);
  if(d->op==KG_BITMAP||d->op==KG_BITMAP_SCALE){
   unsigned secondary=d->id==extra_images[id].handle;const KgImage *im=secondary?&extra_images[id]:&images[id];
   if(im->valid&&im->handle==d->id&&im->generation==r->generation&&im->token==r->token){
    unsigned sx=d->color&65535,sy=d->color>>16;
    const u8 *dimensions=(const u8 *)d->text;unsigned sw=d->op==KG_BITMAP?(unsigned)d->w:dimensions[0]|(unsigned)dimensions[1]<<8,sh=d->op==KG_BITMAP?(unsigned)d->h:dimensions[2]|(unsigned)dimensions[3]<<8;
    if(sx<im->width&&sy<im->height&&sw&&sh&&sw<=im->width-sx&&sh<=im->height-sy){
     const u16 *p=secondary?extra_pixels[id][im->front]:image_pixels[id][im->front];
     int l=xx>clip.x?xx:clip.x,t=yy>clip.y?yy:clip.y,right=xx+d->w<clip.x+clip.w?xx+d->w:clip.x+clip.w,bottom=yy+d->h<clip.y+clip.h?yy+d->h:clip.y+clip.h;
     if(d->op==KG_BITMAP_SCALE){unsigned cw=dimensions[8]|(unsigned)dimensions[9]<<8,ch=dimensions[10]|(unsigned)dimensions[11]<<8;if(cw&&ch){int cx=area.x+(dimensions[4]|(unsigned)dimensions[5]<<8),cy=area.y+(dimensions[6]|(unsigned)dimensions[7]<<8);if(l<cx)l=cx;if(t<cy)t=cy;if(right>cx+(int)cw)right=cx+cw;if(bottom>cy+(int)ch)bottom=cy+ch;}}
     if(l>=right||t>=bottom)return;
     for(int col=l;col<right;col++)scale_xmap[col-l]=sx+(unsigned)(col-xx)*sw/(unsigned)d->w;
     /* The viewport and damage intersection already bounds this entire row.
      * Store it directly and use the exact existing cube quantization. */
     for(int row=t;row<bottom;row++){
      unsigned source=(sy+(unsigned)(row-yy)*sh/(unsigned)d->h)*im->width;u8 *out=pixel(l,row);
      if(info.bpp==2)for(int col=l;col<right;col++){u16 c=p[source+scale_xmap[col-l]];*out++=c;*out++=c>>8;}
      else for(int col=l;col<right;col++){u16 c=p[source+scale_xmap[col-l]];*out++=16+bitmap_cube5[c>>11]*36+bitmap_cube6[(c>>5)&63]*6+bitmap_cube5[c&31];}
     }
    }
   }
  }
  if(d->op==KG_BUTTON){
   Rect r={xx,yy,d->w,d->h};
   if((d->color&~15u)==DESKTOP_OPTION_BASE){
    unsigned kind=d->color&(DESKTOP_OPTION_RADIO|DESKTOP_OPTION_TAB);
    int tab=kind==DESKTOP_OPTION_TAB,selected=d->color&DESKTOP_OPTION_ON;
    int focused=d->color&DESKTOP_OPTION_FOCUS,solid=focused||(tab&&selected);
    u32 fg=solid?color(7):ink(),bg=focused?accent():solid?
     (preferences.theme==KG_THEME_CONTRAST?color(0):tone(KG_TEAL)):paper();
    if(solid)pad(r,bg);else keycap(r,bg,hairline());
    if(focused)box(xx+2,yy+4,2,r.h-8,fg);
    KgDraw label=*d;
    if(tab){
     if(selected)box(xx+6,yy+r.h-4,r.w-12,2,fg);
    }else if(kind==DESKTOP_OPTION_SWITCH){
     int y=yy+(r.h-12)/2;
     box(xx+7,y,20,12,fg);box(xx+8,y+1,18,10,bg);
     box(xx+(selected?17:9),y+2,8,8,fg);
     xx+=24;label.w-=24;
    }else if(kind==DESKTOP_OPTION_RADIO){
     int y=yy+(r.h-12)/2;
     box(xx+10,y,8,12,fg);box(xx+8,y+2,12,8,fg);
     box(xx+10,y+2,8,8,bg);
     if(selected)box(xx+12,y+4,4,4,fg);
     xx+=20;label.w-=20;
    }else{
     int y=yy+(r.h-12)/2;
     box(xx+8,y,12,12,fg);box(xx+10,y+2,8,8,bg);
     if(selected){
      line(xx+10,y+5,xx+13,y+8,fg);
      line(xx+13,y+8,xx+17,y+3,fg);
     }
     xx+=20;label.w-=20;
    }
    client_button_label(xx,yy,&label,fg);
    return;
   }
   int focus=d->color==DESKTOP_COLOR_FOCUS_BUTTON||d->color==DESKTOP_COLOR_FOCUS_DANGER;
   int primary=d->color==DESKTOP_COLOR_PRIMARY_BUTTON;
   int danger=d->color==DESKTOP_COLOR_DANGER_BUTTON||d->color==DESKTOP_COLOR_FOCUS_DANGER;
   int contrast=preferences.theme==KG_THEME_CONTRAST;
   if(focus||primary||danger){
    pad(r,contrast?color(0):tone(danger?KG_CORAL:focus?KG_BLUE:KG_TEAL));
    if(focus)box(xx+2,yy+4,2,r.h-8,contrast?color(7):tone(KG_GOLD));
   }else keycap(r,contrast?color(7):c,hairline());
   client_button_label(xx,yy,d,focus||primary||danger?color(7):ink());
  }
 if(d->op==KG_GRADIENT||d->op==KG_ROUND_RECT)shade_rect(d,xx,yy);
 if(d->op==KG_LINE)line(xx,yy,area.x+d->w,area.y+d->h,c);
 if(d->op==KG_OUTLINE)style_outline(xx,yy,d->w,d->h,1,d->color);
}
static void raster_canvas(unsigned id,Rect area,const KgDrawFrame *f,int primary){
 Rect saved=clip,viewport=intersect(saved,area);
 if(!viewport.w||!viewport.h)return;
 clip=viewport;
 box(area.x,area.y,area.w,area.h,rgb(234,240,245));
 KgRequest *r=&clients[id];
 if(f->front){
  for(unsigned at=0;at<f->bytes;){
   KgDraw d;int n=kg_draw_decode(&d,f->front+at,f->bytes-at);if(n<0)break;
   at+=n;
   if(d.op==KG_CLIP)clip=intersect(viewport,(Rect){area.x+d.x,area.y+d.y,d.w,d.h});
   else if(d.op==KG_CLIP_RESET)clip=viewport;
   else render_draw(id,area,r,&d);
  }
 }else if(primary){
  for(unsigned i=0;r->token&&i<r->count;i++)render_draw(id,area,r,&r->draw[i]);
  if(!r->token)ui_label(area.x+16,area.y+16,views[id].state==4?"Application faulted":"Application ended",color(10));
 }
 clip=saved;
}
static void client_canvas(unsigned id,Rect area,const KgDrawFrame *f,unsigned window,CanvasCache *cache){
 Rect visible=intersect(clip,area);
 if(!visible.w||!visible.h)return;
 unsigned pitch=area.w*info.bpp,bytes=(pitch*area.h+4095)&~4095u;
 if(cache->pixels&&(cache->width!=(unsigned)area.w||cache->height!=(unsigned)area.h))drop_canvas(cache);
 if(!cache->pixels&&bytes<=CANVAS_CACHE_LIMIT&&scene.active==(int)id+2&&clients[id].token&&child_focus[id]==window&&(!window||f->front)){
  while(bytes>CANVAS_CACHE_LIMIT-canvas_used&&evict_canvas()){}
  u8 *pixels=desktop_alloc(bytes);
  if(pixels){*cache=(CanvasCache){pixels,bytes,area.w,area.h,0,1};canvas_used+=bytes;}
 }
 if(!cache->pixels){raster_canvas(id,area,f,!window);return;}
 if(!cache->last||(scene.active==(int)id+2&&child_focus[id]==window))cache->last=++canvas_clock;
 if(cache->dirty){
  Rect old_clip=clip,old_tile=tile;unsigned old_pitch=tile_pitch;
  paint_target=cache->pixels;clip=tile=area;tile_pitch=pitch;
  raster_canvas(id,area,f,!window);
  paint_target=framebuffer;clip=old_clip;tile=old_tile;tile_pitch=old_pitch;
  cache->dirty=0;gui_state.cache_builds++;
 }else gui_state.cache_hits++;
 const u8 *src=cache->pixels+(visible.y-area.y)*pitch+(visible.x-area.x)*info.bpp;
 for(int y=0;y<visible.h;y++,src+=pitch)
  kg_transport_copy(pixel(visible.x,visible.y+y),src,visible.w*info.bpp);
}
static unsigned frame_button(const KgDrawFrame *f,Rect area,int x,int y){
 unsigned control=0;Rect clip=area;
 for(unsigned at=0;at<f->bytes;){
  KgDraw d;int n=kg_draw_decode(&d,f->front+at,f->bytes-at);if(n<0)break;
  at+=n;
  if(d.op==KG_CLIP)clip=intersect(area,(Rect){d.x,d.y,d.w,d.h});
  else if(d.op==KG_CLIP_RESET)clip=area;
  else if(d.op==KG_BUTTON&&point_in(clip,x,y)&&point_in((Rect){d.x,d.y,d.w,d.h},x,y))control=d.id;
 }
 return control;
}
static void graphical(unsigned id,int x,int y,int width,int height){
 client_canvas(id,(Rect){x+8,y+KG_CLIENT_TOP,width-16,height-KG_CLIENT_TRIM},&primary_frames[id],0,&canvas_cache[id]);
 button(x+8,y+height-32,72,"Tasks");
 ui_label(x+88,y+height-22,views[id].state==3?"Stopped":views[id].state==4?"Faulted":views[id].state==0?"Ended":"PM32 GUI client",style_color(kg_chrome_themes[preferences.theme].ink));
 if(scene.task_menu==id+3){
  static const char *const actions[]={"Run","Stop","Resume","End","Again"};
  for(int item=0;item<5;item++)button(x+8+item*64,y+height-64,60,actions[item]);
 }
 if(scene.faulted[id])button(x+width-108,y+height-32,80,"Again");
 text(x+width-18,y+height-18,"/",color(10));
 if(editing[id]){
  box(x+8,y+70,width-16,72,color(3));ui_label(x+16,y+78,"Run (End current first):",color(0));
  int n=lengths[id],visible=(width-40)/8,start=n>visible?n-visible:0;
  text(x+16,y+102,paths[id]+start,color(0));ui_label(x+16,y+126,"Enter: start   Esc: cancel",color(10));
 }
}
typedef struct {unsigned valid,owner,window,token,ticks;int x,y;} ClickTarget;
static ClickTarget last_click;
static unsigned pointer_down;
static void send_mouse(unsigned owner,unsigned window,const GuiEvent *e,KgEvent *event){
 client_event_to(owner,window,event);
 if(!pointer_down||event->type!=KG_MOUSE||!(clients[owner].event.control&KG_INPUT_GESTURES))return;
 unsigned elapsed=(e->ticks-last_click.ticks)&0xffffff;
 int dx=(int)e->x-last_click.x,dy=(int)e->y-last_click.y;
 if(last_click.valid&&last_click.owner==owner&&last_click.window==window&&last_click.token==clients[owner].token&&
    elapsed<=153600&&dx>=-5&&dx<=5&&dy>=-5&&dy<=5){
  event->type=KG_DOUBLE_CLICK;client_event_to(owner,window,event);last_click.valid=0;
 }else last_click=(ClickTarget){1,owner,window,clients[owner].token,e->ticks,e->x,e->y};
}
static void client_mouse(const GuiEvent *e){
 if(e->type!=GUI_BUTTON&&e->type!=GUI_MOTION)return;
 if(capture){unsigned id=capture-1;GuiWindow *w=&scene.window[id+2];
  if(scene.active!=(int)id+2||!w->open||w->hidden||editing[id]||scene.drag||scene.resize||clients[id].token!=capture_token||views[id].generation!=capture_generation)capture=0;
 }
 if(scene.active<2||scene.drag||scene.resize)return;
 unsigned id=capture?capture-1:(unsigned)scene.active-2;
 if(!scene.graphical[id]||!clients[id].token||editing[id])return;
 GuiWindow *w=&scene.window[id+2];int x=(int)e->x-w->r.x-8,y=(int)e->y-w->r.y-KG_CLIENT_TOP;
 if(!w->open||w->hidden||(!capture&&(x<0||y<0||x>=w->r.w-16||y>=w->r.h-KG_CLIENT_TRIM)))return;
 unsigned flags=clients[id].event.control;
 if(e->type==GUI_MOTION&&(!(flags&KG_INPUT_MOTION)||!capture))return;
 if(e->type==GUI_BUTTON&&(e->buttons&1)&&(flags&KG_INPUT_MOTION)){
  capture=id+1;capture_generation=views[id].generation;capture_token=clients[id].token;
 }
 KgEvent event={.type=e->type==GUI_MOTION?KG_POINTER:KG_MOUSE,.x=x,.y=y,.key=e->buttons};
 KgRequest *r=&clients[id];
 if(primary_frames[id].front)event.control=frame_button(&primary_frames[id],(Rect){0,0,w->r.w-16,w->r.h-KG_CLIENT_TRIM},x,y);
 else for(unsigned i=0;i<r->count;i++){KgDraw *d=&r->draw[i];if(d->op==KG_BUTTON&&x>=d->x&&y>=d->y&&x-d->x<d->w&&y-d->y<d->h)event.control=d->id;}
 send_mouse(id,0,e,&event);
 if(!(e->buttons&1))capture=0;
}
/* Secondary windows share their owner's taskbar group. Dialogs and
 * popups stay above the group's ordinary windows. */
static unsigned child_level(const ChildWindow *w){return w->kind==KG_WINDOW_TOOLTIP?2:w->kind-1;}
static ChildWindow *top_child(unsigned owner,unsigned kind,int x,int y,int hit){
 ChildWindow *top=0;
 for(unsigned i=0;i<CHILD_LIMIT;i++){
  ChildWindow *w=&children[i];
  if(!w->id||w->owner!=owner||!w->bounds.w||w->kind==KG_WINDOW_TOOLTIP||
     (kind&&w->kind!=kind)||(hit&&!point_in(w->bounds,x,y)))continue;
  if(!top||child_level(w)>child_level(top)||(w->kind==top->kind&&w->z>top->z))top=w;
 }
 return top;
}
static void dismiss_child(ChildWindow *w){
 unsigned id=w->id,owner=w->owner;
 destroy_child(w);
 client_event_to(owner,id,&(KgEvent){.type=KG_WINDOW_DISMISSED});
}
static void child_mouse(ChildWindow *w,const GuiEvent *e){
 Rect a=child_content(w);
 int x=(int)e->x-a.x,y=(int)e->y-a.y;
 KgEvent event={.type=e->type==GUI_MOTION?KG_POINTER:KG_MOUSE,.x=x,.y=y,.key=e->buttons,
                .control=frame_button(&w->frame,(Rect){0,0,a.w,a.h},x,y)};
 send_mouse(w->owner,w->id,e,&event);
}
/* Wheel and context actions follow the topmost eligible window under the
 * pointer. A modal also blocks gestures aimed at its owner. */
static void gesture_at(const GuiEvent *e,unsigned type){
 if(scene.shell_page||e->y<32||e->y>=info.height-32)return;
 for(int z=scene.slots+1;z>=0;z--){
  int n=scene.order[z];GuiWindow *root=&scene.window[n];
  if(!root->open||root->hidden)continue;
  if(n<2){if(point_in(root->r,e->x,e->y))return;continue;}
  unsigned owner=n-2;
  ChildWindow *w=top_child(owner,0,e->x,e->y,1);
  if(!w&&!point_in(root->r,e->x,e->y))continue;
  ChildWindow *modal=top_child(owner,KG_WINDOW_POPUP,0,0,0);
  if(!modal)modal=top_child(owner,KG_WINDOW_DIALOG,0,0,0);
  if((modal&&modal!=w)||!(clients[owner].event.control&KG_INPUT_GESTURES))return;
  Rect area=w?child_content(w):(Rect){root->r.x+8,root->r.y+KG_CLIENT_TOP,root->r.w-16,root->r.h-KG_CLIENT_TRIM};
  if(!point_in(area,e->x,e->y))return;
  if(type==KG_CONTEXT){scene_focus(&scene,n);child_focus[owner]=w?w->id:0;}
  client_event_to(owner,w?w->id:0,&(KgEvent){.type=type,.x=e->x-area.x,.y=e->y-area.y,
   .key=type==KG_WHEEL?(u32)(int)(short)e->key:2});
  return;
 }
}
static void child_pointer_update(const GuiEvent *e){
 scene.mx=e->x;scene.my=e->y;scene.buttons=e->buttons;
 capture=0;
}
static int handle_child_event(const GuiEvent *e){
 int active=scene.active-2;
 if(scene.shell_page)return 0;
 sync_children();
 if(e->type==GUI_KEY){
  if(active<0||e->key==281||e->key==289||
     ((e->buttons&KG_MOD_ALT)&&(e->key==9||(e->key>=256&&e->key<=259))))return 0;
  ChildWindow *w=top_child(active,KG_WINDOW_POPUP,0,0,0);
  if(!w)w=top_child(active,KG_WINDOW_DIALOG,0,0,0);
  if(!w)w=find_child(child_focus[active],active);
  if(!w||!w->bounds.w)return 0;
  if((e->buttons&KG_MOD_ALT)&&e->key==283)dismiss_child(w);
  else client_event_to(active,w->id,&(KgEvent){.type=KG_KEY,.key=e->key,.control=e->buttons&7u});
  return 1;
 }
 if(e->type!=GUI_MOTION&&e->type!=GUI_BUTTON)return 0;
 int x=e->x,y=e->y,down=(e->buttons&1)&&!(scene.buttons&1);
 if(child_swallow){child_pointer_update(e);if(!(e->buttons&1))child_swallow=0;return 1;}
 if(child_capture){
  ChildWindow *w=find_child(child_capture,child_capture_owner);
  if(w&&w->bounds.w&&active==(int)w->owner){
   Rect root=scene.window[w->owner+2].r;
   if(child_pointer==CHILD_DRAG){w->relative.x=x-root.x-child_dx;w->relative.y=y-root.y-child_dy;}
   if(child_pointer==CHILD_RESIZE){
    int width=limit(x-w->bounds.x+child_dx,child_min_width(w->kind),(int)info.width-w->bounds.x-16);
    int height=limit(y-w->bounds.y+child_dy,child_min_height(w->kind),(int)info.height-w->bounds.y-40-CHILD_TITLE-CHILD_BORDER);
    if(width!=w->relative.w||height!=w->relative.h){
     w->relative.w=width;w->relative.h=height;
     client_event_to(w->owner,w->id,&(KgEvent){.type=KG_RESIZE,.width=width,.height=height});
    }
   }
   if(child_pointer==CHILD_INPUT&&(e->type==GUI_BUTTON||(clients[w->owner].event.control&KG_INPUT_MOTION)))child_mouse(w,e);
   child_pointer_update(e);
   if(!(e->buttons&1))child_capture=0;
   return 1;
  }
  child_capture=0;
 }
 if(!down||scene.drag||scene.resize)return 0;
 ChildWindow *popup=active>=0?top_child(active,KG_WINDOW_POPUP,0,0,0):0;
 if(popup&&!point_in(popup->bounds,x,y)){
  dismiss_child(popup);child_swallow=1;child_pointer_update(e);return 1;
 }
 if(y<32||y>=scene.height-32)return 0;
 for(int z=scene.slots+1;z>=0;z--){
  int n=scene.order[z];GuiWindow *root=&scene.window[n];
  if(!root->open||root->hidden)continue;
  if(n<2){if(point_in(root->r,x,y))return 0;continue;}
  unsigned owner=n-2;
  ChildWindow *w=top_child(owner,0,x,y,1);
  if(!w&&!point_in(root->r,x,y))continue;
  ChildWindow *modal=top_child(owner,KG_WINDOW_DIALOG,0,0,0);
  if(modal&&w!=modal&&(!w||w->kind!=KG_WINDOW_POPUP)){
   scene_focus(&scene,n);child_swallow=1;child_pointer_update(e);return 1;
  }
  if(!w){
   ChildWindow *focused=find_child(child_focus[owner],owner);
   if(focused)scene_damage(&scene,child_damage(focused->bounds));
   child_focus[owner]=0;return 0;
  }
  scene_focus(&scene,n);
  w->z=++child_z;child_focus[owner]=w->id;
  Rect r=w->bounds;
  scene_damage(&scene,child_damage(r));
  child_pointer_update(e);
  if(y<r.y+CHILD_TITLE&&x>=r.x+r.w-28){
   dismiss_child(w);child_swallow=1;return 1;
  }
  child_capture=w->id;child_capture_owner=owner;
  child_pointer=CHILD_INPUT;
  if(y<r.y+CHILD_TITLE&&w->kind!=KG_WINDOW_POPUP){
   child_pointer=CHILD_DRAG;child_dx=x-r.x;child_dy=y-r.y;
  }else if(w->kind!=KG_WINDOW_POPUP&&x>=r.x+r.w-12&&y>=r.y+r.h-12){
   child_pointer=CHILD_RESIZE;child_dx=w->relative.w-(x-r.x);child_dy=w->relative.h-(y-r.y);
  }else if(point_in(child_content(w),x,y))child_mouse(w,e);
  return 1;
 }
 return 0;
}
static void chrome_icon(int x,int y,unsigned id,unsigned size,u32 ink){
 unsigned step=size/8;
 for(unsigned row=0;row<8;row++)for(unsigned col=0;col<8;col++)
  if(kg_chrome_icons[id][row]&(0x80>>col))box(x+col*step,y+row*step,step,step,ink);
}
static void desktop_button(Rect r,const char *label,unsigned role){
 if(!in_clip(r))return;
 int secondary=role==DESKTOP_BUTTON_SECONDARY;
 u32 face=secondary?paper():role==DESKTOP_BUTTON_DANGER&&preferences.theme!=KG_THEME_CONTRAST?tone(KG_CORAL):accent();
 keycap(r,face,secondary?hairline():face);
 text(r.x+(r.w-8*(int)k32_len(label))/2,r.y+(r.h-16)/2,label,secondary?ink():color(7));
}
static void button(int x,int y,int w,const char *s){
 desktop_button((Rect){x,y,w,28},KU(s),DESKTOP_BUTTON_SECONDARY);
}
static void chrome_control(Rect r,unsigned icon){
 if(!in_clip(r))return;
 int close=icon==KG_ICON_CLOSE&&preferences.theme!=KG_THEME_CONTRAST;
 pad(r,close?tone(KG_CORAL):paper());
 chrome_icon(r.x+(r.w-16)/2,r.y+(r.h-16)/2,icon,16,close?color(7):ink());
}
static void app_icon(int x,int y,int action,unsigned fallback){
 static const unsigned char hues[]={KG_BLUE,KG_TEAL,KG_STEEL,KG_VIOLET,KG_BLUE,KG_TEAL,
  KG_VIOLET,KG_SLATE,KG_CORAL,KG_STEEL,KG_CORAL};
 _Static_assert(sizeof hues==ACT_MEMO-ACT_CALCULATOR+1,"app colours");
 _Static_assert(sizeof kg_chrome_icons/8==KG_ICON_CALC+sizeof hues,"app icons");
 unsigned i=(unsigned)(action-ACT_CALCULATOR);
 int app=i<sizeof hues;
 pad((Rect){x,y,24,24},preferences.theme==KG_THEME_CONTRAST?color(0):tone(app?hues[i]:KG_STEEL));
 chrome_icon(x+4,y+4,app?KG_ICON_CALC+i:fallback,16,color(7));
}
static void launcher(int x,int y){
 for(int i=0;i<LAUNCHER_BUTTONS;i++){
  Rect r=scene_launcher_button(i);r.x+=x;r.y+=y;
  if(!in_clip(r))continue;
  int action=scene_launcher_action(i);
  const char *label=i==LAUNCHER_SEARCH?"Find apps":i==LAUNCHER_MEMO?"Memo  F4":
   i==0?"Shortcuts":action==ACT_WORDS?"Dictionary":shell_app(action)->name;
  int focus=scene.active==0&&scene.launcher_focus==i+1;
  keycap(r,focus?accent():paper(),focus?accent():hairline());
  if(focus)box(r.x+2,r.y+4,3,r.h-8,preferences.theme==KG_THEME_CONTRAST?color(7):tone(KG_GOLD));
  app_icon(r.x+7,r.y+5,action,i==LAUNCHER_SEARCH?KG_ICON_SEARCH:KG_ICON_KEYS);
  ui_label(r.x+37,r.y+9,label,focus?color(7):ink());
  if(i==LAUNCHER_SEARCH)text(r.x+138,r.y+9,"Ctrl+K",focus?color(7):ink());
 }
 ui_label(x+14,y+LAUNCHER_HINT_Y,scene.action_result<0?"Slots full / error":
  scene.launcher_focus?"Arrows: select  Enter: open  Esc: back":"F2: Select app    F8: Language",ink());
}
static void child_window(ChildWindow *w){
 Rect r=w->bounds;if(!r.w||!in_clip(child_damage(r)))return;
 int active=scene.active==(int)w->owner+2&&child_focus[w->owner]==w->id;
 const KgChromeTheme *t=&kg_chrome_themes[preferences.theme];
 u32 border=style_color(t->edge),shadow=style_color(t->shadow);
 box(r.x+5,r.y+5,r.w,r.h,shadow);
 box(r.x,r.y,r.w,r.h,border);
 style_box(r.x+1,r.y+1,r.w-2,r.h-2,t->face);
 style_box(r.x+1,r.y+1,r.w-2,DESKTOP_TITLE_HEIGHT,active?t->active:t->inactive);
 Rect saved=clip;
 clip=intersect(clip,(Rect){r.x+8,r.y+4,r.w-40,22});
 text(r.x+8,r.y+7,w->title,style_color(active?t->active_ink:t->idle_ink));
 clip=saved;
 if(w->kind!=KG_WINDOW_TOOLTIP){
  chrome_control((Rect){r.x+r.w-26,r.y+4,22,22},KG_ICON_CLOSE);
 }
 client_canvas(w->owner,child_content(w),&w->frame,w->id,&canvas_cache[K386_SLOT_LIMIT+(w-children)]);
 if(w->kind==KG_WINDOW_NORMAL||w->kind==KG_WINDOW_DIALOG)text(r.x+r.w-11,r.y+r.h-14,"/",color(10));
}
enum { PAINT_LAYERS=K386_SLOT_LIMIT+2+CHILD_LIMIT, VISIBLE_PARTS=16 };
typedef struct {Rect opaque;int root;ChildWindow *child;} PaintLayer;
static PaintLayer paint_layers[PAINT_LAYERS];
static unsigned paint_layer_count;
static void append_children(unsigned owner){
 for(unsigned level=0;level<3;level++){
  u32 previous=0;
  for(;;){
   ChildWindow *next=0;
   for(unsigned i=0;i<CHILD_LIMIT;i++){
    ChildWindow *w=&children[i];
    if(w->id&&w->owner==owner&&w->bounds.w&&child_level(w)==level&&w->z>previous&&(!next||w->z<next->z))next=w;
   }
   if(!next)break;
   paint_layers[paint_layer_count++]=(PaintLayer){next->bounds,-1,next};previous=next->z;
  }
 }
}

static void window(int id){
 GuiWindow *w=&scene.window[id];if(!w->open||w->hidden)return;
 int x=w->r.x,y=w->r.y,width=w->r.w,height=w->r.h;
 if(x+width+6<=clip.x||x>=clip.x+clip.w||y+height+6<=clip.y||y>=clip.y+clip.h)return;
 const KgChromeTheme *t=&kg_chrome_themes[preferences.theme];
 u32 shadow=style_color(t->shadow),border=style_color(t->edge);
 box(x+width,y+5,5,height-5,shadow);box(x+5,y+height,width,5,shadow);
 box(x,y,width,1,border);box(x,y+height-1,width,1,border);
 box(x,y+1,1,height-2,border);box(x+width-1,y+1,1,height-2,border);
 box(x+1,y+1,width-2,height-2,id<2?panel():scene.graphical[id-2]?style_color(t->face):color(2));
 u32 title=scene.active==id?t->active:t->inactive;
 box(x+1,y+1,width-2,DESKTOP_TITLE_HEIGHT,preferences.theme==KG_THEME_CLASSIC?
  tone(scene.active==id?KG_BLUE:KG_RULE):style_color(title));
 char label[7]="DOS 1";
 if(id>=2){
  if(scene.graphical[id-2]){label[0]='A';label[1]='p';label[2]='p';}
  if(id-1>=10){label[4]='0'+(id-1)/10;label[5]='0'+(id-1)%10;}
  else label[4]='0'+id-1;
 }
 if(id>=2&&scene.menu[id-2]){box(x+8,y+3,56,26,color(3));ui_label(x+12,y+9,"Menu",color(0));}
 else {
  u32 fg=style_color(scene.active==id?t->active_ink:t->idle_ink);
  if(id<2)chrome_icon(x+10,y+7,id?KG_ICON_TILE:KG_ICON_BEAR,16,fg);
  ui_label(x+(id>=2?12:34),y+7,id>=2?label:id?"System":"Welcome",fg);
 }
 chrome_control(scene_title_control(w->r,0),KG_ICON_MINIMIZE);
 chrome_control(scene_title_control(w->r,1),KG_ICON_CLOSE);
 if(id>=2){
  Rect saved=clip;
  int title_right=x+width-126;
  if(clip.x+clip.w>title_right)clip.w=title_right>clip.x?title_right-clip.x:0;
  ui_label(x+72,y+9,scene.graphical[id-2]?(document_titles[id-2][0]?document_titles[id-2]:clients[id-2].title):views[id-2].program,style_color(scene.active==id?t->active_ink:t->idle_ink));
  clip=saved;
  chrome_control((Rect){x+width-120,y+2,32,26},KG_ICON_TILE);
  chrome_control((Rect){x+width-84,y+2,32,26},scene.placement[id-2]==1?KG_ICON_RESTORE:KG_ICON_MAXIMIZE);
  if(scene.graphical[id-2])graphical(id-2,x,y,width,height);else terminal(id-2,x,y,width,height);
 }else if(!id){
  if(!scene.help){launcher(x,y);return;}
  if(scene.help==LAUNCHER_GALLERY){kgallery_draw(x,y,&gallery_painter);return;}
  ui_label(x+18,y+46,"Keyboard shortcuts",ink());
  for(unsigned i=0;i<2;i++){
   Rect b=scene_launcher_button(i);
   b.x+=x;b.y+=y;
   desktop_button(b,KU(i?"Components":"Back"),DESKTOP_BUTTON_SECONDARY);
  }
  if(scene.help){
   ui_label(x+18,y+124,"F1: Shortcuts   F2: Apps",ink());
   ui_label(x+18,y+150,"Tab: Switch window",ink());
   ui_label(x+18,y+176,"F8: Language   F10: Exit",ink());
   ui_label(x+18,y+202,"G: Components",ink());
   ui_label(x+18,y+228,"Ctrl+Tab: DOS controls",ink());
  }
 }else{
  if(scene.dynamic){
   ui_label(x+16,y+35,"Application windows",ink());
   for(int i=0;i<scene.slots;i++){
    int yy=y+54+i*18;
    number(x+16,yy,i+1,ink());
    text(x+40,yy,views[i].program[0]?views[i].program:KU("Free"),ink());
    if(views[i].state==4)ui_label(x+170,yy,"Faulted",ink());
   }
   return;
  }
  ui_label(x+16,y+44,"32-bit protected mode",ink());
  box(x+16,y+66,212,1,hairline());
  ui_label(x+16,y+73,scene.slots==4?"Application slots: 4":"Application slots: 2",ink());
  for(int i=0;i<scene.slots;i++){
   int yy=y+98+i*24;
   pad((Rect){x+10,yy-3,224,22},paper());
   number(x+16,yy,i+1,ink());
   ui_label(x+32,yy,scene.states[i]==1?"Running":scene.states[i]==2?"Waiting":scene.states[i]==3?"Stopped":scene.states[i]==4?"Faulted":"Free",ink());
   if(views[i].owned&&views[i].program[0])text(x+108,yy,views[i].program,ink());
   else number(x+108,yy,scene.counters[i],ink());
  }
  ui_label(x+16,y+146+(scene.slots-2)*24,scene.action_result<0?"Slots busy / unavailable":"CPU workers: T=start S=stop",ink());
  int row=y+168+(scene.slots-2)*24;
  desktop_button((Rect){x+16,row,94,28},KU("Test CPU"),DESKTOP_BUTTON_PRIMARY);
  desktop_button((Rect){x+124,row,94,28},KU("Stop"),DESKTOP_BUTTON_DANGER);
  desktop_button((Rect){x+16,row+30,202,24},KU("Settings  F9"),DESKTOP_BUTTON_SECONDARY);
 }
}
static void draw_shell(void){
 if(!scene.shell_page)return;
 Rect r=shell_panel();if(!in_clip(r))return;
 keycap(r,panel(),ink());
 box(r.x,r.y,r.w,26,accent());
 Rect close=shell_close();
 chrome_icon(close.x+10,close.y+5,KG_ICON_CLOSE,16,color(7));
 const char *title=scene.shell_page==SHELL_KUMA?"Kuma":scene.shell_page==SHELL_SEARCH?"Find apps":scene.shell_page==SHELL_SWITCH?"Switch windows":scene.shell_page==SHELL_RECENT?"Recent items":scene.shell_page==SHELL_REBOOT?"Restart computer":"About KGUI32";
 ui_label(r.x+8,r.y+5,title,color(7));
 if(scene.shell_page==SHELL_ABOUT){
  ui_label(20,76,"KGUI32 32-bit protected desktop",ink());
  ui_label(20,102,info.bpp==2?"Cirrus 800x600 RGB565":"PEGC 640x400 indexed",ink());
  ui_label(20,130,"Alt+arrows: place window",ink());
  ui_label(20,154,"Alt+F4: close / Esc: back",ink());return;
 }
 unsigned count=shell_count(&scene);
 if(scene.shell_page==SHELL_KUMA){button(16,62,92,"Recent");button(112,62,120,"Restart");}
 if(scene.shell_page==SHELL_SEARCH){
  keycap((Rect){16,62,204,28},paper(),hairline());
  unsigned start=scene.shell_length>23?scene.shell_length-23:0;
  text(22,68,scene.shell_query+start,ink());
  box(22+8*(scene.shell_length-start),67,2,18,ink());
  if(!count)ui_label(20,103,"No matching apps",ink());
 }else if(scene.shell_page==SHELL_SWITCH)ui_label(20,66,"Alt+Tab / Enter",ink());
 else if(scene.shell_page==SHELL_RECENT)ui_label(20,count?66:102,count?"Del: forget selected":"Nothing opened yet",ink());
 else if(scene.shell_page==SHELL_REBOOT)ui_label(20,66,"Review unsaved changes first",ink());
 if(count>SHELL_ROWS)button(224,62,88,"Next page");
 for(unsigned i=0;i<SHELL_ROWS&&i+scene.shell_top<count;i++){
  unsigned at=i+scene.shell_top;Rect row=shell_row(i);
  int item=shell_item(&scene,at);
  const char *label=shell_label(&scene,at);
  if(scene.shell_page==SHELL_SWITCH){
   label=item==0?"Welcome":item==1?"System":scene.graphical[item-2]?clients[item-2].title:views[item-2].program;
   if(!*label)label="DOS Shell";
  }else if(scene.shell_page==SHELL_SEARCH||(scene.shell_page==SHELL_RECENT&&shell_document(&scene,item))){
   button(246,row.y+2,64,shell_pinned(&scene,item)?"Unpin":"Pin");row.w=222;
  }
  if(scene.shell_page==SHELL_RECENT){button(174,row.y+2,64,"Forget");row.w=150;}
  label=KU(label);
  int selected=at==scene.shell_selected;
  keycap(row,selected?accent():paper(),selected?accent():hairline());
  int app=scene.shell_page==SHELL_SEARCH&&!preferences.large;
  if(app)app_icon(row.x+6,row.y+4,item,KG_ICON_WINDOW);
  int left=app?36:10;
  char clipped[48];unsigned n=kt_prefix(label,k32_len(label),(row.w-left-4)/(preferences.large?16:8));
  for(unsigned j=0;j<n;j++)clipped[j]=label[j];
  clipped[n]=0;
  u32 fg=selected?color(7):ink();
  if(preferences.large)text_double(row.x+left,row.y,clipped,fg);
  else text(row.x+left,row.y+8,clipped,fg);
 }
}
static void two_digits(char *out,unsigned n){out[0]='0'+n/10%10;out[1]='0'+n%10;}
static void draw_desktop_status(void){
 unsigned hour=desktop_status.minutes/60%24,min=desktop_status.minutes%60;
 char clock[]={"00:00"};
 char suffix[2]={0};
 if(preferences.time){suffix[0]=hour>=12?'P':'A';hour=hour%12;if(!hour)hour=12;}
 two_digits(clock,hour);two_digits(clock+3,min);
 char slots[]="00/00";
 two_digits(slots,desktop_slots);two_digits(slots+3,scene.slots);
 if(scene.slots<10){slots[3]=slots[4];slots[4]=0;}
 text(96,0,clock,color(7));text(136,0,suffix,color(7));
 char ime[5]="IME-";
 if((desktop_ime&3)==KG_IME_ROMAJI){ime[0]='R';ime[1]='O';ime[2]='M';}
 if((desktop_ime&3)==KG_IME_KANA){ime[0]='J';ime[1]='I';ime[2]='S';}
 if(desktop_ime==KG_IME_OFF){ime[0]='O';ime[1]='F';ime[2]='F';}
 if(desktop_ime&KG_IME_COMPOSING)ime[3]='*';
 else if(desktop_ime&KG_IME_CANDIDATES)ime[3]='+';
 text(148,0,ime,color(9));text(185,0,slots+(desktop_slots<10),color(7));
 unsigned date=desktop_status.date,year=date>>16,month=date>>8&255,day=date&255;
 char label[16]="----/--/--";
 if(date){
  if(preferences.date==2){
   two_digits(label,day);label[2]='/';two_digits(label+3,month);label[5]='/';
   two_digits(label+6,year/100);two_digits(label+8,year);
  }else{
   two_digits(label,year/100);two_digits(label+2,year);
   label[4]=label[7]=preferences.date?'/':'-';two_digits(label+5,month);two_digits(label+8,day);
  }
 }
 text(96,16,label,color(7));
 if(desktop_status.free_kib!=~0u){
  two_digits(label,desktop_status.free_kib/1024);label[2]='M';label[3]=0;
  text(184,16,desktop_status.free_kib<10240?label+1:label,color(9));
 }else text(184,16,"--",color(9));
 text(216,16,"Vol",color(9));
 if(desktop_status.volume==100)text(244,16,"100%",color(7));
 else if(desktop_status.volume!=~0u){
  two_digits(label,desktop_status.volume);label[2]='%';label[3]=0;
  text(244,16,desktop_status.volume<10?label+1:label,color(7));
 }else text(244,16,"--",color(7));
 for(unsigned i=0;i<2;i++){
  int x=228+i*26,fill=drive_lamps&(1u<<i)?tone(KG_GOLD):tone(KG_STEEL);
  box(x+1,12,4,6,fill);box(x,13,6,4,fill);
  text(x+7,0,i?"HD":"FD",color(i==layout_available?7:9));
 }
}
static void update_status(const GuiEvent *event){
 unsigned slots=0;
 for(int i=0;i<scene.slots;i++)slots+=views[i].owned&&views[i].state>0&&views[i].state<4;
 unsigned ime=scene.active>=2&&clients[scene.active-2].token?(unsigned)clients[scene.active-2].event.x:0;
 if(slots!=desktop_slots||ime!=desktop_ime){desktop_slots=slots;desktop_ime=ime;scene_damage(&scene,status_rect);}
 if(event->type!=GUI_TIMER)return;
 int counters=k32_call(GUI_DISK_ACTIVITY,0,0);
 if(counters>=0){
  unsigned lights=drive_lamps;
  for(unsigned i=0;i<2;i++){
   unsigned count=(unsigned)counters>>(16*i)&0x7fff;
   if(count!=drive_counts[i]){drive_counts[i]=count;drive_last[i]=event->ticks;lights|=1u<<i;}
   else if(((event->ticks-drive_last[i])&0xffffff)>=153600)lights&=~(1u<<i);
  }
  if(lights!=drive_lamps){drive_lamps=lights;scene_damage(&scene,(Rect){224,0,52,18});}
 }
 if(((event->ticks-desktop_clock_poll)&0xffffff)<307200)return;
 desktop_clock_poll=event->ticks;
 GuiStatus next;
 if(!k32_call(GUI_STATUS,(u32)&next,sizeof next)&&
    (next.minutes!=desktop_status.minutes||next.date!=desktop_status.date||
     next.free_kib!=desktop_status.free_kib||next.volume!=desktop_status.volume)){
  desktop_status=next;scene_damage(&scene,status_rect);
 }
}
static void collect_layers(void){
 paint_layer_count=0;
 for(int i=0;i<scene.slots+2;i++){
  int id=scene.order[i];GuiWindow *w=&scene.window[id];
  if(!w->open||w->hidden)continue;
  paint_layers[paint_layer_count++]=(PaintLayer){w->r,id,0};
  if(id>=2)append_children(id-2);
 }
}
static void compose_windows(void){
 Rect saved=clip,parts[VISIBLE_PARTS],next[VISIBLE_PARTS];
 for(unsigned i=0;i<paint_layer_count;i++){
  PaintLayer *layer=&paint_layers[i];
  Rect area=intersect(saved,child_damage(layer->opaque));
  if(!area.w||!area.h)continue;
  unsigned count=1;parts[0]=area;
  for(unsigned j=i+1;j<paint_layer_count&&count;j++){
   unsigned used=0;
   for(unsigned k=0;k<count;k++){
    Rect fragments[4];
    unsigned n=scene_subtract(parts[k],paint_layers[j].opaque,fragments);
    if(n>VISIBLE_PARTS-used){used=VISIBLE_PARTS+1;break;}
    for(unsigned f=0;f<n;f++)next[used++]=fragments[f];
   }
   /* Overdraw is safe if the bounded clipping list fills up. */
   if(used>VISIBLE_PARTS)break;
   for(unsigned k=0;k<used;k++)parts[k]=next[k];
   count=used;
  }
  for(unsigned k=0;k<count;k++){
   clip=parts[k];
   if(layer->child)child_window(layer->child);else window(layer->root);
  }
 }
 clip=saved;
}
/* The sky, ridges and water are anchored to the whole screen. No extra
 * framebuffer is needed and a small repaint never walks the whole skyline. */
static void dusk(void){
 int h=info.height-32,water=h/10,shore=h-water;
 int scale=info.width==800?2:1,sun=info.width-112*scale,cy=shore-23*scale;
 int end=clip.y+clip.h;
 for(int y=clip.y;y<end;y++){
  int band=y<shore?y*10/shore:5-(y-shore)*4/water;
  if(y>=h)break;
  box(clip.x,y,clip.w,1,tone(KG_SKY+band));
 }
 if(clip.y<140){
  for(int i=0;i<32;i++){
   int x=(i*239+34)%info.width,y=38+(i*i*19+7)%97;
   box(x,y,2,1,tone(KG_MIST));
   if(!(i%5)){box(x-1,y,4,1,tone(KG_MIST));box(x,y-2,1,5,tone(KG_MIST));}
  }
 }
 if(clip.y>=h||end<shore-65*scale)return;
 static const unsigned char disk[]={16,16,16,16,15,15,15,14,14,13,12,11,10,9,7,5};
 for(int i=-15;i<=15;i++){
  int w=disk[i<0?-i:i]*scale;
  box(sun-w,cy+i*scale,w*2,scale,tone(KG_SKY+10));
  if(i==2||i==6)box(sun-w,cy+i*scale,w*2,scale,tone(KG_SKY+9));
 }
 /* Two-pixel steps on an eight-segment skyline, repeated every 256 pixels. */
 static const unsigned char ridge[][9]={{9,29,55,40,26,49,32,22,9},{19,12,6,6,5,21,16,23,19}};
 for(int layer=0;layer<2;layer++){
  const unsigned char *r=ridge[layer];
  u32 shade=tone(KG_SKY+(layer?0:3));
  for(int x=clip.x&~1;x<clip.x+clip.w;x+=2){
   int p=(x-sun+1024+layer*112)/scale,k=(p>>5)&7;
   int rise=(r[k]+(r[k+1]-r[k])*(p&31)/32)*scale;
   if(layer&&rise>14*scale)rise+=((x*41^(x>>3))%5)*scale;
   box(x,shore-rise,2,rise,shade);
  }
 }
 for(int i=0;i<water;i+=3){
  int x=sun+(i*13%17-8)*scale,w=(water-i)*3/4;
  box(x-w/2,shore+i,w,1,tone(KG_SKY+9));
  for(int j=0;j<4;j++){
   int p=(i*137+j*181)%info.width;
   box(p,shore+i,(p%17+4)*scale,1,tone(KG_SKY+4-i*4/water));
  }
 }
}
static void bar_button(int x,int width,const char *label,int icon,int selected,int bottom){
 int y=bottom?(int)info.height-32:0;
 Rect r={x,y+3,width,26};
 if(!in_clip(r))return;
 unsigned hc=preferences.theme==KG_THEME_CONTRAST;
 u32 fill=hc?color(selected?7:0):tone(selected?KG_BLUE:KG_STEEL);
 u32 fg=hc&&selected?color(0):color(7);
 if(hc)keycap(r,fill,color(7));else pad(r,fill);
 if(icon>=0){chrome_icon(x+9,y+8,icon,16,hc?fg:tone(icon==KG_ICON_BEAR?KG_GOLD:KG_CYAN));x+=22;width-=22;}
 label=KU(label);
 Rect saved=clip;clip=intersect(clip,(Rect){x,y,width,32});
 text(x+(width-(int)k32_len(label)*8)/2,y+8,label,fg);clip=saved;
}
static void compose(void){
 unsigned dark=preferences.theme!=KG_THEME_CLASSIC;
 if(preferences.wallpaper==KG_WALL_GRADIENT&&!dark)dusk();
 else box(clip.x,clip.y,clip.w,clip.h,dark?color(0):rgb(22,50,69));
 if(preferences.wallpaper==KG_WALL_GRID){
  unsigned line=dark?color(4):rgb(40,75,94);
  for(int y=(clip.y+31)&~31;y<clip.y+clip.h;y+=32)box(clip.x,y,clip.w,1,line);
  for(int x=(clip.x+31)&~31;x<clip.x+clip.w;x+=32)box(x,clip.y,1,clip.h,line);
 }
 if(clip.y<32){
  box(0,0,info.width,32,preferences.theme==KG_THEME_CONTRAST?color(0):tone(KG_NIGHT));
  Rect kuma=shell_button();bar_button(kuma.x,kuma.w,"Kuma",KG_ICON_BEAR,1,0);draw_desktop_status();
  int dos=scene.dynamic?2:scene.slots;
  for(int i=0;i<dos;i++){
   char label[]="DOS 1";label[4]+=i;
   if(dos==2)bar_button(info.width-312+i*92,84,i?"New DOS 2":"New DOS 1",-1,0,0);
   else bar_button(info.width-360+i*56,52,label,-1,0,0);
  }
  bar_button(info.width-128,120,"Exit to DOS",-1,0,0);
 }
 compose_windows();
 if(clip.y+clip.h>(int)info.height-32){
 box(0,info.height-32,info.width,32,preferences.theme==KG_THEME_CONTRAST?color(0):tone(KG_NIGHT));
 for(int i=0;i<2;i++){
  int active=scene.active==i&&scene.window[i].open&&!scene.window[i].hidden;
  bar_button(6+i*146,136,i?"System":"Welcome",i?KG_ICON_TILE:KG_ICON_BEAR,active,1);
  if(active)box(10+146*i,info.height-4,128,DESKTOP_ACTIVE_MARKER_HEIGHT,color(6));
 }
 int step=scene_task_step(&scene);
 for(int i=0;i<scene.slots;i++)if(scene.window[i+2].open){
  unsigned group=scene.task_group[i];
  if(group&&!(group&(1u<<i)))continue;
  char label[40]="DOS 1";label[4]+=i;
  const char *name=scene.graphical[i]?clients[i].title:label;
  int active=scene.active==i+2||(scene.active>=2&&(group&(1u<<(scene.active-2))));
  char grouped[40],short_name[]="00";
  if(scene.dynamic){two_digits(short_name,i+1);
   name=short_name[0]=='0'?short_name+1:short_name;
  }else if(group&(group-1)){
   unsigned count=0;for(int j=0;j<scene.slots;j++)count+=!!(group&(1u<<j));
   const ShellApp *app=0;
   for(int act=ACT_CALCULATOR;act<=ACT_MEMO;act++){
    const ShellApp *candidate=shell_app(act);
    if(!candidate)continue;
    unsigned n=0;while(views[i].program[n]&&views[i].program[n]==candidate->command[n])n++;
    if(!views[i].program[n]&&(!candidate->command[n]||candidate->command[n]==' ')){app=candidate;break;}
   }
   if(app)name=KU(app->name);
   unsigned cols=(step-18)/8,n=kt_prefix(name,k32_len(name),cols>4?cols-4:0);
   for(unsigned j=0;j<n;j++)grouped[j]=name[j];
   grouped[n++]=' ';grouped[n++]='x';grouped[n++]='0'+count;grouped[n]=0;
   name=grouped;
  }
  bar_button(300+i*step,step-10,name,-1,active,1);
  if(active)
   box(304+i*step,info.height-5,step-18,DESKTOP_ACTIVE_MARKER_HEIGHT,color(6));
 }
 }
 draw_notice();draw_shell();
}
static u32 pointer;
static int paint(void){
 sync_children();
 unsigned cached=0;
 for(int id=0;id<scene.slots&&id<4;id++){
  GuiWindow *w=&scene.window[id+2];
  if(!w->open||w->hidden)discard_video(id);
  else if(!video_generation[id]&&views[id].owned&&!views[id].kind)refresh_video(id,&views[id]);
  cached+=video_cache[id]!=0;
 }
 if(!cached){
  if(video_stage){k32_free(video_stage);video_stage=0;}
  if(video_pixels){k32_free(video_pixels);video_pixels=0;video_pixel_bytes=0;}
 }
 u32 position=(u32)scene.mx|(u32)scene.my<<16;
 int cursor_dirty=pointer!=position;
 for(unsigned i=0;i<scene.damage_count&&!cursor_dirty;i++){
  Rect overlap=intersect(scene.damage[i],(Rect){scene.mx,scene.my,16,16});
  cursor_dirty=overlap.w&&overlap.h;
 }
 if(!scene.damage_count&&!cursor_dirty)return 0;
 unsigned started=(unsigned)k32_call(GUI_TICKS,0,0),pixels=0;
 if(scene.damage_count)collect_layers();
 for(unsigned i=0;i<scene.damage_count;i++){
  Rect r=scene.damage[i];
  pixels+=r.w*r.h;
  for(int y=r.y;y<r.y+r.h;y+=PAINT_ROWS){
   int h=r.y+r.h-y;if(h>PAINT_ROWS)h=PAINT_ROWS;
   clip=tile=(Rect){r.x,y,r.w,h};tile_pitch=r.w*info.bpp;
   compose();
   GuiPresent p={(u32)framebuffer,tile.x,tile.y,tile.w,tile.h,tile_pitch};
   int e=k32_call(GUI_PRESENT,(u32)&p,sizeof p);if(e)return e;
  }
 }
 if(cursor_dirty){
  int e=k32_call(GUI_CURSOR,position,pointer);if(e)return e;
  pointer=position;gui_state.cursor_updates++;
 }
 gui_state.cache_bytes=canvas_used;
 if(!pixels){gui_state.presents++;gui_state.frames++;return 0;}
 gui_state.scene_paints++;
 unsigned ended=(unsigned)k32_call(GUI_TICKS,0,0);
 GuiPaintSample sample={(ended-started)&0xffffff,pixels,
                       input_pending?(ended-input_sample)&0xffffff:0,input_pending};
 k32_call(GUI_PERFORMANCE,(u32)&sample,sizeof sample);
 input_pending=0;scene.damage_count=0;gui_state.presents++;gui_state.frames++;return 0;
}
static int equal(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static int session_negative(void){
 static const u32 client_header[4]={1,sizeof(KgRequest),0,0};
 if(k32_call(GUI_CLIENT_VIEW,0x10000,sizeof(KgRequest))!=-14)return 12;
 if(k32_call(GUI_CLIENT_VIEW,(u32)client_header,sizeof(KgRequest))!=-14)return 13;
 client_io=(KgRequest){.version=1,.size=sizeof client_io,.slot=scene.slots};
 if(k32_call(GUI_CLIENT_VIEW,(u32)&client_io,sizeof client_io)!=-22)return 14;
 client_io.slot=0;client_io.generation=~0u;
 if(k32_call(GUI_CLIENT_EVENT,(u32)&client_io,sizeof client_io)!=-1)return 15;
 static const u32 readonly_header[4]={1,sizeof(GuiSessionView),0,0};
 GuiSessionCommand c={.version=1,.size=sizeof c,.operation=GS_END};
 GuiSessionView v={.version=1,.size=sizeof v};
 if(k32_call(GUI_SESSION,0x10000,sizeof c)!=-14)return 1;
 if(k32_call(GUI_SNAPSHOT,0x10000,sizeof v)!=-14)return 2;
 if(k32_call(GUI_SNAPSHOT,(u32)readonly_header,sizeof v)!=-14)return 11;
 if(k32_call(GUI_SNAPSHOT,0x800000,sizeof v)!=-22)return 3; /* RO ELF header is not a valid versioned request. */
 if(k32_call(GUI_SESSION,(u32)&c,sizeof c-1)!=-22)return 4;
 c.slot=scene.slots;if(k32_call(GUI_SESSION,(u32)&c,sizeof c)!=-22)return 5;c.slot=0;
 c.operation=7;if(k32_call(GUI_SESSION,(u32)&c,sizeof c)!=-22)return 6;
 for(unsigned id=0;id<(unsigned)scene.slots;id++){
  c.slot=id;c.operation=GS_END;c.generation=views[id].generation+1;
  if(k32_call(GUI_SESSION,(u32)&c,sizeof c)!=-116)return 7;
  c.generation=views[id].generation;c.key=1;
  /* A live DOS parent owns both workers in the KGPROOF scenario. */
  if(views[id].state&&!views[id].owned){
   for(unsigned op=GS_END;op<=GS_RESTART;op++){c.operation=op;if(k32_call(GUI_SESSION,(u32)&c,sizeof c)!=-1)return 8;}
   c.operation=GS_FOCUS;if(k32_call(GUI_SESSION,(u32)&c,sizeof c)!=-1)return 9;
   c.operation=GS_CREATE;c.generation=0;c.path[0]='X';c.path[1]=0;
   if(k32_call(GUI_SESSION,(u32)&c,sizeof c)!=-16)return 10;
  }
 }
 return 0;
}
static int negative(void){
 GuiPresent p={(u32)framebuffer,0,0,~0u,1,640};
 if(k32_call(GUI_INFO,0x10000,sizeof info)!=-14)return 1;
 if(k32_call(GUI_FONT,0x800000,sizeof font)!=-14)return 2;
 if(k32_call(GUI_PRESENT,(u32)&p,sizeof p)!=-22)return 3;
 p=(GuiPresent){0x10000,0,0,16,16,16*info.bpp};
 if(k32_call(GUI_PRESENT,(u32)&p,sizeof p)!=-14)return 4;
 if(k32_call(GUI_EVENT,0x10000,sizeof(GuiEvent))!=-14)return 5;
 GuiGlyph g={.version=1,.size=sizeof g,.code=0x93fa};
 if(k32_call(GUI_FONT,0x10000,sizeof g)!=-14)return 6;
 if(k32_call(GUI_FONT,(u32)&g,sizeof g)||g.columns!=2)return 7;
 g.columns=0;g.code=0x80;if(k32_call(GUI_FONT,(u32)&g,sizeof g)!=-22)return 8;
 g.code=0x817f;if(k32_call(GUI_FONT,(u32)&g,sizeof g)!=-22)return 9;
 g.code=0x10093fa;if(k32_call(GUI_FONT,(u32)&g,sizeof g)!=-22)return 10;
 g.code=0x93fa;g.version=2;if(k32_call(GUI_FONT,(u32)&g,sizeof g)!=-22)return 11;
 static const GuiGlyph ro={.version=1,.size=sizeof(GuiGlyph),.code=0x93fa};
 if(k32_call(GUI_FONT,(u32)&ro,sizeof ro)!=-14)return 12;
 if(k32_call(GUI_SNAPSHOT,0x10000,sizeof terminal_stage)!=-14)return 13;
 static const u32 text_ro[4]={2,sizeof(GuiTerminalView),0,0};
 if(k32_call(GUI_SNAPSHOT,(u32)text_ro,sizeof terminal_stage)!=-14)return 14;
 terminal_stage=(GuiTerminalView){.version=3,.size=sizeof terminal_stage};
 if(k32_call(GUI_SNAPSHOT,(u32)&terminal_stage,sizeof terminal_stage)!=-22)return 15;
 if(k32_call(GUI_SNAPSHOT,(u32)&terminal_stage,sizeof terminal_stage-1)!=-22)return 16;
 GuiSurfaceAck ack={.version=1,.size=sizeof ack};
 if(k32_call(GUI_SURFACE_ACK,0x10000,sizeof ack)!=-14)return 17;
 ack.slot=scene.slots;if(k32_call(GUI_SURFACE_ACK,(u32)&ack,sizeof ack)!=-22)return 18;
 ack.slot=0;if(k32_call(GUI_SURFACE_ACK,(u32)&ack,sizeof ack)!=-1)return 19;
 return 0;
}
static int startup_japanese(int argc,char **argv){
 if(argc>1)return equal(argv[1],"ja");
 char value[3];
 int handle=k32_open(DESKTOP_LANGUAGE_FILE);if(handle<0)return 0;
 int length=k32_read(handle,value,sizeof value);k32_close(handle);
 return desktop_japanese(value,length);
}
int main(int argc,char **argv){
 terminal_phase=1;paint_target=framebuffer;pointer=~0u;
 if((k32_query()&23)!=23)return 1;
 int e=k32_call(GUI_INFO,(u32)&info,sizeof info);if(e)return 2;
 if(info.magic!=0x3149474b||info.version!=1||info.width>800||info.height>600||(info.bpp!=1&&info.bpp!=2)||info.pitch!=info.width*info.bpp)return 3;
 for(unsigned i=0;i<32;i++)bitmap_cube5[i]=(i*255/31+25)/51;
 for(unsigned i=0;i<64;i++)bitmap_cube6[i]=(i*255/63+25)/51;
 if(k32_call(GUI_FONT,(u32)font,sizeof font))return 4;
 k32_call(GUI_IMAGE_CLIP,(u32)&shared,sizeof shared);
 gui_state.bitmap_magic=0x3153474b;gui_state.bitmap_meta=(u32)images;gui_state.bitmap_pixels=(u32)image_pixels;gui_state.bitmap_stride=sizeof image_pixels[0];gui_state.bitmap_frames=(u32)clients;
 gui_state.surfaces_version=3;gui_state.extra_meta=(u32)extra_images;gui_state.extra_pixels=(u32)extra_pixels;gui_state.extra_stride=sizeof extra_pixels[0];gui_state.surface_budget=k32_info()->heap_limit-k32_info()->heap_base;
 views=initial_views;clients=initial_clients;
 gui_state.layers_magic=0x3257474b;gui_state.layers=(u32)children;gui_state.layers_stride=sizeof(ChildWindow);
 gui_state.cache_magic=0x3143474b;gui_state.layers_capacity=CHILD_LIMIT;gui_state.primary_frames=(u32)primary_frames;
 scene_init(&scene,info.width,info.height);scene.dynamic=!!(info.features&GUI_VARIABLE_SLOTS);scene_slots(&scene,info.features&GUI_FOUR_SLOTS?4:2);gui_state.x0=scene.window[0].r.x;gui_state.y0=scene.window[0].r.y;gui_state.x1=scene.window[1].r.x;gui_state.y1=scene.window[1].r.y;
 preferences.language=startup_japanese(argc,argv);
 K32Revision prefs_file;kg_preferences_load(&preferences,&prefs_file);
 if(argc>1&&equal(argv[1],"ja"))preferences.language=1;
 apply_preferences();
 desktop_status.free_kib=desktop_status.volume=~0u;
 k32_call(GUI_STATUS,(u32)&desktop_status,sizeof desktop_status);
 layout_available=!kg_state_read(KG_LAYOUT_FILE,&layout,sizeof layout,&layout_revision);
 if(!layout_validate(&layout)&&layout_revision.exists)layout_available=0;
 load_pins();load_history();
 for(int id=0;id<2;id++)layout_restore(&layout,&scene,id,0);
 gui_state.x0=scene.window[0].r.x;gui_state.y0=scene.window[0].r.y;
 gui_state.x1=scene.window[1].r.x;gui_state.y1=scene.window[1].r.y;
 refresh();
 int once=argc>1&&equal(argv[1],"once"),proof=argc>1&&equal(argv[1],"proof");
 if(argc>1&&equal(argv[1],"sessionapi")){int bad=session_negative();gui_state.error=bad?200+bad:0;return bad?5:0;}
 if(proof)scene.action_result=k32_call(GUI_PROOF,1,0);
 if(argc>1&&equal(argv[1],"badapi")){int bad=negative();if(bad){gui_state.error=100+bad;return 5;}once=1;}
 if(paint()){gui_state.error=6;return 6;}
 if(argc>1&&equal(argv[1],"fault"))*(volatile u32 *)0x10000=1;
 if(argc>1&&equal(argv[1],"spin"))for(;;)gui_state.heartbeat++;
 if(argc==1||equal(argv[1],"ja")){
  static const int startup[]={ACT_NONE,ACT_FILES,ACT_EDITOR,ACT_CLOCK,ACT_CALENDAR,ACT_IMAGE};
  if(preferences.startup)launch_app(startup[preferences.startup],0);
 }
 for(;;){
  GuiEvent4 event4={0};int got=k32_call(GUI_EVENT,(u32)&event4,sizeof event4);GuiEvent event=event4.base;
  if(got<0){gui_state.error=7;return 7;}
  if(!got){if(process_mailboxes()&&paint()){gui_state.error=8;return 8;}k32_wait(K32_WAIT_TIME,16);continue;}
  scene_notice_tick(&scene,event.ticks);
  if(event.type==GUI_TIMER&&!scene.notice){
   int note=k32_call(GUI_NOTICE,0,0);
   if(note>=KG_NOTICE_SAVED&&note<=KG_NOTICE_CANCELLED)scene_notice_set(&scene,GN_SAVED+note-KG_NOTICE_SAVED);
  }
  if(event.type==GUI_KEY||(event.type==GUI_BUTTON&&(event.buttons&1))){
   input_sample=event.ticks;input_pending=1;
  }
  collect_history();
  gui_state.events++;gui_state.heartbeat++;key_modifiers=event.type==GUI_KEY?event.buttons:0;if(event.type==GUI_KEY)gui_state.last_key=event.key;
  if(event.type==GUI_KEY&&event.key==287){invalidate_canvases();ku_language^=1;k32_call(GUI_LANGUAGE,ku_language|(preferences.large<<1),0);scene_damage(&scene,(Rect){0,0,info.width,info.height});if(paint())return 7;continue;}
  if(event.type==GUI_TIMER){
   int revision=k32_call(GUI_PREFERENCES_REV,0,0);
   if(revision>=0&&(unsigned)revision!=preference_revision){
    preference_revision=(unsigned)revision;K32Revision changed;
    if(!kg_preferences_load(&preferences,&changed)&&changed.exists){
     apply_preferences();
     scene_damage(&scene,(Rect){0,0,info.width,info.height});
    }
   }
   if(layout_dirty&&!scene.drag&&!scene.resize&&((event.ticks-layout_changed)&0xffffff)>=230400)layout_save();
  }
  if(!terminal_tick)terminal_tick=event.ticks;
  if(((event.ticks-terminal_tick)&0xffffff)>=153600){terminal_tick=event.ticks;terminal_phase^=1;
   for(unsigned id=0;id<(unsigned)scene.slots;id++)if(terminal_valid[id]&&scene.window[id+2].open&&!scene.window[id+2].hidden){
    if(video_cache[id]){
     KvCanvas *v=video_cache[id];KvMeta *m=&v->meta;if(!(m->flags&KV_TEXT))continue;
     unsigned blink=0;for(unsigned i=0;i<4096;i++)if(v->attributes[i]&2){blink=1;break;}
     Rect r=scene.window[id+2].r;
     if(blink||preferences.large){scene_window_damage(&scene,id+2,r);continue;}
     if((m->flags&KV_CURSOR)&&(views[id].state==1||views[id].state==2)){
      int dw=(r.w-16)/8*8,dh=(r.h-104)/16*16,gw=m->flags&KV_GRAPH?m->width:640,gh=m->flags&KV_GRAPH?m->height:400;if(dw*gh>dh*gw)dw=dh*gw/gh;else dh=dw*gh/gw;
      unsigned cursor=(m->text_cursor-m->text_start)&4095,row=cursor/m->text_pitch,col=cursor%m->text_pitch;
      if(row<m->rows&&col<m->columns)scene_window_damage(&scene,id+2,(Rect){r.x+8+(int)(col*dw/m->columns),r.y+70+(int)(row*dh/m->rows),dw/(int)m->columns+2,dh/(int)m->rows+2});
     }
    }else {unsigned blink=0;for(unsigned i=0;i<2000;i++)if(terminals[id].attributes[i]&2){blink=1;break;}
     if(blink)scene_window_damage(&scene,id+2,scene.window[id+2].r);
    }
   }
  }
  int previous_focus=scene.active,previous_slots=scene.slots;Rect previous_rect[K386_SLOT_LIMIT];
  for(int id=0;id<previous_slots;id++)previous_rect[id]=scene.window[id+2].r;
  /* A child may OPEN/SUBSCRIBE between timer events. Route input against
   * its current generation/token, never the ended root's cached canvas. */
  if(event.type==GUI_KEY||event.type==GUI_BUTTON)refresh();
  Rect prior[K386_SLOT_LIMIT+2];unsigned placement[K386_SLOT_LIMIT];
  for(int id=0;id<scene.slots+2;id++)prior[id]=scene.window[id].r;
  for(int id=0;id<scene.slots;id++)placement[id]=scene.placement[id];
  int act;
  for(unsigned id=0;id<(unsigned)scene.slots;id++){
   scene.shell[id]=views[id].owned&&views[id].kind==1&&equal(views[id].program,"KSH32.EXE");
   scene.command[id]=editing[id];scene.faulted[id]=views[id].state==4;
  }
  pointer_down=event.type==GUI_BUTTON&&(event.buttons&1)&&!(scene.buttons&1);
  if(event.type==GUI_MOTION&&last_click.valid&&
     ((int)event.x-last_click.x>5||last_click.x-(int)event.x>5||
      (int)event.y-last_click.y>5||last_click.y-(int)event.y>5))last_click.valid=0;
  if(event.type==GUI_WHEEL||(event.type==GUI_BUTTON&&(event.buttons&2)&&!(scene.buttons&2))){
   gesture_at(&event,event.type==GUI_WHEEL?KG_WHEEL:KG_CONTEXT);
   scene.buttons=event.buttons;act=ACT_NOTICE_INPUT;last_click.valid=0;
  }else if(handle_child_event(&event))act=ACT_NOTICE_INPUT;
  else if(event.type==GUI_KEY&&!scene.shell_page&&!((event.buttons&KG_MOD_ALT)&&(event.key==9||event.key==283||(event.key>=256&&event.key<=259)))&&scene.active>=2&&event.key!=281&&event.key!=11&&event.key!=289&&
     ((editing[scene.active-2]&&event.key!=9)||(!editing[scene.active-2]&&clients[scene.active-2].token&&event.key!=289&&((event.key==9&&(clients[scene.active-2].event.control&KG_INPUT_TAB))||((clients[scene.active-2].event.control&KG_INPUT_KEYS)&&event.key!=9))))){
   scene.slot=scene.active-2;scene.key=event.key;act=ACT_KEY;
  }else act=scene_event4(&scene,&event4);
  if(layout_available)for(int id=0;id<scene.slots+2;id++)
   if(!same_rect(prior[id],scene.window[id].r)||(id>=2&&placement[id-2]!=(unsigned)scene.placement[id-2])){
    if(layout_remember(&layout,&scene,id,id<2?0:views[id-2].program)){layout_dirty=1;layout_changed=event.ticks;}
   }
  if(event.type==GUI_BUTTON&&!(event.buttons&1)&&!scene.drag&&!scene.resize)layout_save();
  if(act==ACT_EXIT||act==ACT_REBOOT){
   if(!exit_pending){exit_pending=act==ACT_REBOOT?2:1;closing_slot=0;}
   act=ACT_NONE;
  }
  if(act==ACT_END&&scene.slot<scene.slots&&clients[scene.slot].token&&(clients[scene.slot].event.control&KG_INPUT_CLOSE)&&
     ((event.type==GUI_KEY&&(event.buttons&KG_MOD_ALT)&&event.key==283)||
      (event.type==GUI_BUTTON&&point_in(scene_title_control(scene.window[scene.slot+2].r,1),event.x,event.y)))){
   unsigned id=scene.slot;scene.window[id+2].open=1;scene_focus(&scene,id+2);
   KgEvent q={.type=KG_QUIT,.key=1};if(!client_event(id,&q)){close_generation[id]=views[id].generation;close_token[id]=clients[id].token;close_cancel[id]=clients[id].event.key;}act=ACT_NONE;
  }
  action(act);if(event.type==GUI_TIMER)refresh();
  process_mailboxes();
  update_status(&event);
  if(exit_pending){
   if(closing_slot&&(!clients[closing_slot-1].token||clients[closing_slot-1].token!=close_token[closing_slot-1]))closing_slot=0;
   if(!closing_slot){
    int id=-1;
    for(int at=scene.slots+1;at>=0;at--){
     int w=scene.order[at]-2;
     if(w>=0&&clients[w].token&&(clients[w].event.control&KG_INPUT_CLOSE)){id=w;break;}
    }
    if(id<0){
     layout_save();save_history();
     if(exit_pending==2)k32_call(GUI_REBOOT,0,0);
     return 0;
    }
    scene.window[id+2].open=1;scene_focus(&scene,id+2);
    KgEvent q={.type=KG_QUIT,.key=2};
    if(!client_event(id,&q)){
     closing_slot=id+1;close_generation[id]=views[id].generation;
     close_token[id]=clients[id].token;close_cancel[id]=clients[id].event.key;
    }else exit_pending=0;
   }
  }
  for(unsigned id=0;id<(unsigned)scene.slots;id++)if(scene.graphical[id]&&clients[id].token){
   Rect r=scene.window[id+2].r;
   if(id<(unsigned)previous_slots&&(r.w!=previous_rect[id].w||r.h!=previous_rect[id].h)){capture=0;KgEvent change={.type=KG_RESIZE,.width=r.w-16,.height=r.h-KG_CLIENT_TRIM};client_event(id,&change);}
   if(previous_focus!=scene.active&&(previous_focus==(int)id+2||scene.active==(int)id+2)){KgEvent focus={.type=KG_FOCUS,.key=scene.active==(int)id+2};client_event(id,&focus);capture=0;}
  }
  if(act==ACT_NONE)client_mouse(&event);
  input_focus();
  gui_state.mx=scene.mx;gui_state.my=scene.my;gui_state.x0=scene.window[0].r.x;gui_state.y0=scene.window[0].r.y;gui_state.x1=scene.window[1].r.x;gui_state.y1=scene.window[1].r.y;gui_state.active=scene.active;gui_state.drag=scene.drag;
  terminal_report();
  e=paint();if(e){gui_state.error=8;return 8;}
  if((once&&gui_state.events>=20)||(proof&&gui_state.events>=16))return 0;
 }
}
