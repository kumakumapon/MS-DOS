#include "desktop/policy.h"
/* Original flat-pointer GUI: composition, cursor, hit testing and window state
 * execute only in CPL3 protected mode. No physical VRAM or I/O mapping. */
#include "scene.h"
#include "chrome.h"
#include "desktop-palette.h"
#include "draw-v2.h"
#include "shell-ui.h"
#include "layout.h"
#include "sdk/preferences.h"
#include "sdk/bitmap.h"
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
 u32 memory_magic,xms_free_kib,xms_largest_kib,dos_largest_kib,estimated_apps;
 u32 background_magic,snapshot_full,snapshot_reused,background_reused,background_damage_skipped;
 u32 pressure_magic,cache_limit,hidden_pages,cache_misses,fragment_kib,samples,auto_trimmed;
 u32 efficiency_magic,compact_views,compact_background,xms_slots;
 u32 queue_checks,paint_yields;
 u32 latency_peak,latency_queue,latency_work,latency_paint,latency_source;
 u32 launch_count,launch_max,search_merges;
 u32 close_sent,close_done,close_cancelled,close_feedback,close_release;
 u32 uptime_magic,last_trim_delay,scratch_pages,peak_gap;
 u32 response_magic,focused_reads,covered_bands,manual_trims;
} GuiState;
_Static_assert(__builtin_offsetof(GuiState,response_magic)==488,"response debugger ABI");
_Static_assert(__builtin_offsetof(GuiState,uptime_magic)==472,"uptime debugger ABI");
_Static_assert(__builtin_offsetof(GuiState,efficiency_magic)==396,"efficiency ABI");
_Static_assert(__builtin_offsetof(GuiState,pressure_magic)==368,"pressure debugger ABI");
_Static_assert(__builtin_offsetof(GuiState,memory_magic)==328,"memory debugger ABI");
_Static_assert(__builtin_offsetof(GuiState,background_magic)==348,"background debugger ABI");
volatile GuiState gui_state __attribute__((used,section(".data.gui_state")))={.magic=0x3147554b,.response_magic=0x3152474b,.version=1,.terminal_magic=0x3254474b,.background_magic=0x3142474b};
static GuiInfo info;static Scene scene;static u8 font[95*16];
static WindowLayout layout,exit_layout;
static unsigned resume_launch;
static K32Revision layout_revision;
static unsigned layout_available,layout_dirty,layout_changed;
static unsigned preference_revision;
static K32Revision pins_revision,history_revision;
static unsigned history_available,history_serial;
static unsigned pins_available;
static GuiStatus desktop_status;
static unsigned desktop_slots,desktop_ime,input_pending,input_sample,input_taken,input_source;
static KgPreferences preferences;
static Rect status_rect;
static void invalidate_canvases(void);
static void *desktop_alloc(unsigned);
#include "desktop/wallpaper.inc"
static unsigned wall_evicted;
static void apply_preferences(void){
 scene.task_top=preferences.taskbar&KG_BAR_TOP;
 scene.task_large=!!(preferences.taskbar&KG_BAR_LARGE);
 status_rect=(Rect){96,shell_status_y(&scene),180,32};
 load_wallpaper();
 invalidate_canvases();
 ku_language=preferences.language;
 k32_call(GUI_LANGUAGE,ku_language|(preferences.large<<1),0);
 k32_call(GUI_OPTIONS,preferences.keyboard,preferences.mouse|(preferences.date<<2)|(preferences.time<<4));
}
static u32 desktop_clock_poll,drive_last[2];
static unsigned drive_counts[2],drive_lamps;
static void layout_save(void){
 if(!layout_dirty)return;
 unsigned bytes=layout_size(&layout);
 int e=k32_io_save(KG_LAYOUT_FILE,&layout,bytes,&layout_revision);
 if(e>=0){
  unsigned hash=2166136261u;const unsigned char *p=(const unsigned char *)&layout;
  for(unsigned i=0;i<bytes;i++)hash=(hash^p[i])*16777619u;
  layout_revision=(K32Revision){1,bytes,hash};
 }else scene_notice_set(&scene,GN_LAYOUT_SAVE_FAILED);
 layout_dirty=0;
}
static int same_rect(Rect a,Rect b){
 return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;
}
static struct {u32 code;u8 bitmap[32];} glyph_cache[128];
static unsigned glyph_slot;
/* Five bands cover 600 rows. */
enum { PAINT_ROWS=120 };
static u8 framebuffer[800*PAINT_ROWS*2] __attribute__((aligned(2)));
static u8 *paint_target;
static u8 bitmap_cube5[32],bitmap_cube6[64];
static Rect clip,tile;
static unsigned tile_pitch;
static inline u8 *pixel(int x,int y){return paint_target+(y-tile.y)*tile_pitch+(x-tile.x)*info.bpp;}
static int in_clip(Rect r){return r.w>0&&r.h>0&&r.x<clip.x+clip.w&&r.y<clip.y+clip.h&&r.x+r.w>clip.x&&r.y+r.h>clip.y;}
static GuiTaskSnapshot session_stage;
typedef struct {
 TaskMeter meter;
 u32 memory;
 int error,editing,length;
 unsigned following,resume,terminal_valid;
 u32 child_focus,close_generation,close_token,close_cancel,close_start,close_tracked;
 GuiTerminalView *terminal_pair;
 Rect previous,prior;
 unsigned placement,space;
 unsigned snapshot;
 char path[128],title[32],session_path[KG_RECENT_PATH];
} TaskState;
/* Keep the debugger's contiguous per-field arrays, but back them with
 * one allocation that follows the current desktop window capacity. */
typedef u16 *PixelPair[2];
#define OWNER_TABLES(X) \
 X(TaskState,tasks) X(GuiSessionView,views) X(KgRequest,clients) \
 X(KgImage,images) X(KgImage,extra_images) X(PixelPair,image_pixels) X(PixelPair,extra_pixels) \
 X(KvCanvas *,video_cache) X(u32,video_generation) X(u32,video_revision) X(u32,video_valid) \
 X(KgDrawFrame,primary_frames) X(void *,frame_page)
#define OWNER_TABLE(type,name) static type inline_##name[4];static type *name;
OWNER_TABLES(OWNER_TABLE)
#undef OWNER_TABLE
static u32 task_refresh;
static GuiTerminalView terminals[4],terminal_stage;
static GuiTerminalView *terminal_at(unsigned id){return id<4?terminals+id:tasks[id&~1u].terminal_pair+(id&1);}
static KvCanvas *video_stage;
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
static unsigned terminal_phase;static u32 terminal_tick;
static KgRequest client_io;
static unsigned exit_pending,closing_slot,close_feedback_pending;
static KgDesktopSharedV3 shared;
static KgV2Channel initial_channels[KG_CHANNEL_GROUP];
static unsigned channel_groups;
_Static_assert(KG_CHANNEL_GROUPS*KG_CHANNEL_GROUP>=K386_SLOT_LIMIT,"mailbox directory covers every owner");

enum { CHILD_INITIAL=2, CHILD_PER_OWNER=4 };
typedef struct {
 u32 id,owner,generation,token,kind,z;
 Rect relative,bounds;
 KgDrawFrame frame;
 char title[32];
} ChildWindow;
static unsigned child_capacity;
static ChildWindow inline_children[CHILD_INITIAL],*children;

static u32 child_z;
static int layers_active;
static unsigned child_capture,child_capture_owner,child_pointer,child_swallow;
static int child_dx,child_dy;
enum { CHILD_INPUT=1,CHILD_DRAG,CHILD_RESIZE };

static unsigned scale_xmap[800];
static unsigned capture,capture_generation,capture_token;
#include "desktop/cache-policy.h"
static unsigned canvas_limit,cache_backoff;
#define OWNER_CAPACITY (scene.reserved_windows-2)
#define CANVAS_CACHE_COUNT (OWNER_CAPACITY+child_capacity)
typedef struct {u8 *pixels;unsigned bytes,width,height,last,dirty;} CanvasCache;
static CanvasCache inline_cache[4+CHILD_INITIAL],*canvas_cache;
typedef struct {Rect opaque;int root;ChildWindow *child;} PaintLayer;
static PaintLayer inline_layers[6+CHILD_INITIAL],*paint_layers;
static unsigned canvas_used,canvas_clock;
static void drop_canvas(CanvasCache *c){
 if(!c->pixels)return;
 k32_free(c->pixels);canvas_used-=c->bytes;*c=(CanvasCache){0};
}
static int evict_canvas(void){
 CanvasCache *old=0;
 for(unsigned i=0;i<CANVAS_CACHE_COUNT;i++){
  CanvasCache *c=&canvas_cache[i];
  if(c->pixels&&(!old||cache_older(canvas_clock,c->last,old->last)))old=c;
 }
 if(!old)return 0;
 drop_canvas(old);gui_state.cache_evictions++;return 1;
}
/* The primary frame and child command streams remain authoritative.
 * Only discard derived pixels, including those of off-workspace owners. */
static void trim_canvases(unsigned free_kib,unsigned largest_kib,int timer){
 canvas_limit=cache_budget(canvas_limit,free_kib,largest_kib);
 if(timer&&cache_backoff)cache_backoff--;
 for(unsigned i=0;canvas_used&&i<CANVAS_CACHE_COUNT;i++){
  CanvasCache *c=&canvas_cache[i];
  if(!c->pixels)continue;
  unsigned id=i<OWNER_CAPACITY?i:children[i-OWNER_CAPACITY].owner;
  if(id<(unsigned)scene.slots&&scene.window[id+2].open&&!scene.window[id+2].hidden)continue;
  gui_state.hidden_pages+=c->bytes/4096;
  drop_canvas(c);gui_state.cache_evictions++;
 }
 while(canvas_used>canvas_limit&&evict_canvas()){}
 gui_state.cache_bytes=canvas_used;gui_state.cache_limit=canvas_limit;
 gui_state.fragment_kib=largest_kib<free_kib?free_kib-largest_kib:0;
 gui_state.samples++;gui_state.pressure_magic=0x3143504b;
}
static void invalidate_canvases(void){for(unsigned i=0;i<CANVAS_CACHE_COUNT;i++)canvas_cache[i].dirty=1;}
static void invalidate_owner(unsigned owner){
 canvas_cache[owner].dirty=1;
 for(unsigned i=0;i<child_capacity;i++)if(children[i].id&&children[i].owner==owner)canvas_cache[OWNER_CAPACITY+i].dirty=1;
}
static int free_video_scratch(void){
 if(!video_stage&&!video_pixels)return 0;
 if(video_stage){k32_free(video_stage);video_stage=0;}
 if(video_pixels){k32_free(video_pixels);video_pixels=0;video_pixel_bytes=0;video_composed_slot=~0u;}
 return 1;
}
static void *desktop_alloc(unsigned bytes){
 void *p;
 while(!(p=k32_alloc(bytes))){
  if(evict_canvas()||free_video_scratch())continue;
  if(!discard_wallpaper())break;
  wall_evicted=1;
 }
 return p;
}
static int equal(const char *,const char *);
static void restore_app_layout(unsigned id,const char *program){
 if(!layout_available)return;
 unsigned index=tasks[id].resume-1;
 if(index<layout.count&&equal(layout.windows[index].app.program,program)){
  layout_apply_app(&layout.windows[index].app,&scene,id+2);
  return;
 }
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
/* Mailbox addresses stay stable while a client or the desktop is
 * preempted. Publish only complete groups; never move a pending packet. */
static void trim_channels(unsigned slots){
 while(channel_groups>1&&(channel_groups-1)*KG_CHANNEL_GROUP>=slots){
  unsigned i=--channel_groups;
  u32 group=shared.groups[i];shared.groups[i]=0;
  k32_free((void *)group);
 }
}
static int reserve_channels(unsigned slots){
 while(channel_groups*KG_CHANNEL_GROUP<slots){
  KgV2Channel *p=desktop_alloc(KG_CHANNEL_GROUP*sizeof *p);
  if(!p)return -8;
  for(unsigned i=0;i<KG_CHANNEL_GROUP;i++)p[i].header=(KgV2Mailbox){0};
  __asm__ volatile("":::"memory");
  shared.groups[channel_groups++]=(u32)p;
 }
 return 0;
}
/* Root and child caches are contiguous for eviction. Preserve both sets
 * across either kind of resize. Paint scratch is rebuilt on demand. */
static int resize_layers(unsigned owners,unsigned count){
 ChildWindow *rows=inline_children;
 CanvasCache *cache=inline_cache;
 PaintLayer *layers=inline_layers;
 if(owners>4||count>CHILD_INITIAL){
  rows=desktop_alloc(count*sizeof *rows+(owners+count)*sizeof *cache+(owners+count+2)*sizeof *layers);
  if(!rows)return -8;
  cache=(CanvasCache *)(rows+count);
  layers=(PaintLayer *)(cache+owners+count);
 }
 for(unsigned i=0;i<owners;i++)cache[i]=i<OWNER_CAPACITY?canvas_cache[i]:(CanvasCache){0};
 for(unsigned i=0;i<count;i++){
  rows[i]=i<child_capacity?children[i]:(ChildWindow){0};
  cache[owners+i]=i<child_capacity?canvas_cache[OWNER_CAPACITY+i]:(CanvasCache){0};
 }
 if(children!=inline_children)k32_free(children);
 children=rows;canvas_cache=cache;paint_layers=layers;child_capacity=count;
 gui_state.layers=(u32)rows;gui_state.layers_capacity=count;
 return 0;
}
/* Grow the UI's private table before claiming a slot. Existing window IDs,
 * Z order and retained frames survive reallocating the table. */
static int resize_windows(unsigned limit){
 GuiWindow *rows=scene.inline_window;
 int *order=scene.inline_order;
 SceneSlot *slots=scene.inline_task;
 u8 *next=0;
 if(limit>4){
#define OWNER_BYTES(type,name) +sizeof(type)
  unsigned bytes=(limit+2)*(sizeof *rows+sizeof *order)+limit*(sizeof *slots OWNER_TABLES(OWNER_BYTES));
#undef OWNER_BYTES
  rows=desktop_alloc(bytes);
  if(!rows)return -8;
  order=(int *)(rows+limit+2);
  slots=(SceneSlot *)(order+limit+2);
  next=(u8 *)(slots+limit);
 }
 if(reserve_channels(limit)||resize_layers(limit,child_capacity)){
  trim_channels(OWNER_CAPACITY);
  if(rows!=scene.inline_window)k32_free(rows);
  return -8;
 }
#define MOVE_OWNER(type,name) do { \
  type *dst=inline_##name; \
  if(next){dst=(type *)next;next+=limit*sizeof(type);} \
  kg_transport_copy(dst,name,scene.slots*sizeof(type)); \
  for(unsigned i=scene.slots;i<limit;i++)__builtin_memset(dst+i,0,sizeof(type)); \
  name=dst; \
 }while(0);
 OWNER_TABLES(MOVE_OWNER)
#undef MOVE_OWNER
 GuiWindow *old=scene.window;
 scene_window_store(&scene,rows,order,slots,limit+2);
 if(old!=scene.inline_window)k32_free(old);
 trim_channels(limit);
 return 0;
}
static int reserve_windows(unsigned count){
 if(count+2<=scene.reserved_windows)return 0;
 if(count>K386_SLOT_LIMIT)return -16;
 unsigned limit=(scene.reserved_windows-2)*2;
 if(limit<count)limit=count;
 if(limit>K386_SLOT_LIMIT)limit=K386_SLOT_LIMIT;
 /* A fragmented heap may still fit exactly the requested entries. */
 if(resize_windows(limit)&&(count==limit||resize_windows(count)))return -8;
 return 0;
}
static void sync_windows(void){
 if(!scene.dynamic)return;
 int count=k32_call(GUI_CAPACITY,0,0);
 if(count<=scene.slots)return;
 if(reserve_windows(count)){scene_notice_set(&scene,GN_NO_MEMORY);return;}
 for(unsigned i=scene.slots;i<(unsigned)count;i++)tasks[i]=(TaskState){0};
 scene_slots(&scene,count);
 scene_damage(&scene,(Rect){0,0,info.width,info.height});
}
static void terminal_report(void){
 gui_state.bitmap_meta=(u32)images;gui_state.bitmap_pixels=(u32)image_pixels;
 gui_state.extra_meta=(u32)extra_images;gui_state.extra_pixels=(u32)extra_pixels;gui_state.primary_frames=(u32)primary_frames;
 gui_state.video_magic=0x3256474b;gui_state.video_cache=(u32)video_cache;gui_state.video_stride=sizeof(KvCanvas);gui_state.video_generation=(u32)video_generation;gui_state.video_revision=(u32)video_revision;gui_state.video_valid=(u32)video_valid;
 gui_state.terminal0=(u32)&terminals[0];gui_state.terminal1=(u32)&terminals[1];gui_state.terminal_valid=tasks[0].terminal_valid|tasks[1].terminal_valid<<1|tasks[2].terminal_valid<<2|tasks[3].terminal_valid<<3;gui_state.capacity=scene.slots;gui_state.terminal2=(u32)&terminals[2];gui_state.terminal3=(u32)&terminals[3];gui_state.terminal_phase=terminal_phase;
 gui_state.bitmap_frames=(u32)clients;gui_state.window_magic=0x3157474b;gui_state.window_table=(u32)scene.window;gui_state.window_stride=sizeof(GuiWindow);gui_state.window_count=scene.slots+2;
 gui_state.window_result=scene.action_result;
 for(unsigned id=0;id<(unsigned)scene.slots&&id<4;id++){Rect r=scene.window[id+2].r;u32 *g=(u32 *)(id<2?gui_state.terminal_geometry[id]:gui_state.extra_geometry[id-2]);g[0]=r.x;g[1]=r.y;g[2]=r.w;g[3]=r.h;g[4]=scene.task[id].scroll_x;g[5]=scene.task[id].scroll_y;}
}
static int session_command(unsigned slot,unsigned operation,unsigned key){
 GuiSessionCommand c={.version=1,.size=sizeof c,.slot=slot,.generation=operation==GS_CREATE?0:views[slot].generation,.operation=operation,.key=key};
 for(unsigned i=0;i<128;i++){c.path[i]=tasks[slot].path[i];if(!c.path[i])break;}
 return k32_call(GUI_SESSION,(u32)&c,sizeof c);
}
static int equal(const char *,const char *);
static u32 tree_sample;
/* Preserve the generation and client checks for the input target. Timers,
 * pointer routing and task management always inspect the entire directory. */
static void refresh_scope(int owner){
 static unsigned consecutive;
 if(owner<0||owner>=scene.slots||scene.slots<8||scene.tree||exit_pending||
    !clients[owner].token||consecutive>=4){
  owner=-1;consecutive=0;sync_windows();
 }else{
  consecutive++;gui_state.focused_reads++;
 }
 int poll=scene.tree&&(!tree_sample||((scene.ticks-tree_sample)&0xffffff)>=307200);
 if(poll)tree_sample=scene.ticks;
 int reindex=poll;

 unsigned first=owner<0?0:(unsigned)owner,end=owner<0?(unsigned)scene.slots:first+1;
 for(unsigned id=first;id<end;id++){
  GuiSessionView *v=&session_stage.session;
  static unsigned legacy_snapshot;
  int brief=!legacy_snapshot&&clients[id].token&&scene.task[id].graphical&&views[id].kind;
  v->version=brief?4:3;v->size=sizeof session_stage;v->slot=id;v->generation=views[id].generation;
  int result=k32_call(GUI_SNAPSHOT,(u32)v,sizeof session_stage);
  if(brief&&result==-22){
   legacy_snapshot=1;v->version=3;
   result=k32_call(GUI_SNAPSHOT,(u32)v,sizeof session_stage);
  }
  if(result<0)continue;
  tasks[id].memory=result?(unsigned)result-1:session_stage.memory_kb;
  task_sample(&tasks[id].meter,v,scene.ticks,tasks[id].memory);
  SceneSlot *row=scene.task+id;
  if(row->task_generation!=(v->owned&&v->state?v->generation:0)){
   row->proc=(KpStatus){0};row->idle_samples=row->last_runs=0;reindex=1;
  }
  row->task_generation=v->owned&&v->state?v->generation:0;
  if(scene.tree&&(poll||v->generation!=views[id].generation||v->state!=views[id].state)){
   GuiProcessSnapshot ps={.process={.slot=id,.generation=v->generation}};
   if(!k32_call(GUI_SNAPSHOT,(u32)&ps,sizeof ps)){
    row->proc=ps.process;row->priority=ps.priority;row->reason=ps.reason;
   }
   row->idle_samples=v->state==1&&v->runs==row->last_runs?row->idle_samples+1:0;
   row->last_runs=v->runs;
  }
  if(v->owned&&v->state==4&&(views[id].state!=4||views[id].generation!=v->generation))scene_notice_set(&scene,GN_APP_FAULTED);
  GuiWindow *w=&scene.window[id+2];
  int cell=preferences.large?16:8,line=cell*2;
  if(v->owned&&w->generation!=v->generation){
   w->id=++scene.window_serial;w->owner=id+1;w->generation=v->generation;
   scene.task[id].scroll_x=scene.task[id].scroll_y=0;tasks[id].following=0;
  }
  if(v->generation!=views[id].generation||v->state!=views[id].state){
   if(scene.shell_page==SHELL_TASKS)scene_damage(&scene,shell_panel(&scene));
   scene_damage(&scene,shell_taskbar(&scene));
  }
  if(v->owned&&!v->kind&&v->generation!=views[id].generation)restore_app_layout(id,v->program);
  if(v->kind||!v->owned||(id>=4&&!tasks[id&~1u].terminal_pair)){tasks[id].terminal_valid=0;}
  else if(!tasks[id].terminal_valid||terminal_at(id)->generation!=v->generation||terminal_at(id)->revision!=v->text_revision||terminal_at(id)->state!=v->state){
   terminal_stage=(GuiTerminalView){.version=2,.size=sizeof terminal_stage,.slot=id,.generation=v->generation};
   if(!k32_call(GUI_SNAPSHOT,(u32)&terminal_stage,sizeof terminal_stage)){
    if(w->open&&!w->hidden)for(unsigned r=0;r<25;r++){int changed=!tasks[id].terminal_valid||terminal_at(id)->generation!=v->generation;
     for(unsigned c=0;c<80&&!changed;c++){unsigned at=r*80+c;if(terminal_stage.codes[at]!=terminal_at(id)->codes[at]||terminal_stage.attributes[at]!=terminal_at(id)->attributes[at])changed=1;}
     int row=(int)r-scene.task[id].scroll_y;
     if(changed&&row>=0&&row<(w->r.h-104)/line)scene_window_damage(&scene,id+2,(Rect){w->r.x+8,w->r.y+70+row*line,(w->r.w-16)/cell*cell,line});
    }
    (*terminal_at(id))=terminal_stage;tasks[id].terminal_valid=1;
   }
  }
  if(w->open&&!w->hidden){
   int changed=v->generation!=views[id].generation||v->state!=views[id].state||v->owned!=views[id].owned;
   for(int i=0;i<16;i++)if(v->program[i]!=views[id].program[i])changed=1;
   if(changed)scene_window_damage(&scene,id+2,w->r);
   int cols=(w->r.w-16)/cell,rows=(w->r.h-104)/line;
   /* A graphical window never paints the text grid. The session snapshot
    * is still kept current for ownership, task accounting and fallback. */
   if(!v->kind||!scene.task[id].graphical||!clients[id].token)for(int row=0;row<rows;row++){
    int r=row+scene.task[id].scroll_y;if(r>=25)break;
    int dirty=(v->row==(u32)r||views[id].row==(u32)r)&&(v->row!=views[id].row||v->column!=views[id].column);
    for(int col=0;col<cols&&col+scene.task[id].scroll_x<80;col++){
     int at=r*80+col+scene.task[id].scroll_x;if(v->screen[at]!=views[id].screen[at])dirty=1;
    }
    if(dirty)scene_window_damage(&scene,id+2,(Rect){w->r.x+8,w->r.y+70+row*line,cols*cell,line});
   }
  }
  if(id<K386_DOS_LIMIT)refresh_video(id,v);
  if(result){
   kg_transport_copy(&views[id],v,GUI_VIEW_PREFIX);
   gui_state.compact_views++;
   if(id+2!=(unsigned)scene.active)gui_state.compact_background++;
  }else views[id]=*v;
  refresh_graphical(id);if(tasks[id].following){follow_cursor(id);tasks[id].following--;}
 }
 if(scene.tree&&reindex){
  shell_tree_order(&scene);scene_damage(&scene,shell_panel(&scene));
 }
 for(int i=0;i<scene.slots;i++){
  unsigned group=0;
  if(scene.window[i+2].open&&scene.task[i].space_of==scene.space&&scene.task[i].graphical&&clients[i].token&&views[i].program[0]){
   group=i+1;
   for(int j=0;j<i;j++)if(scene.task[j].task_group&&equal(views[i].program,views[j].program)){
    group=scene.task[j].task_group;break;
   }
  }
  if(group!=scene.task[i].task_group){
   scene.task[i].task_group=group;scene_damage(&scene,shell_taskbar(&scene));
  }
 }
 terminal_report();
}
static void refresh(void){refresh_scope(-1);}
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
 /* V2 asks about the exact cached owner and revision using only the
  * request prefix. A positive reply carries IME + 1, which can change
  * independently of drawing. V1 loaders always return a complete view. */
 static unsigned legacy;
 client_io.version=legacy?1:2;client_io.size=sizeof client_io;client_io.slot=id;
 client_io.generation=clients[id].generation;client_io.revision=clients[id].revision;
 client_io.token=views[id].owned&&views[id].generation==clients[id].generation?clients[id].token:0;
 int result=k32_call(GUI_CLIENT_VIEW,(u32)&client_io,sizeof client_io);
 if(result==-22&&!legacy){
  legacy=1;client_io.version=1;
  result=k32_call(GUI_CLIENT_VIEW,(u32)&client_io,sizeof client_io);
 }
 if(result<0)return;
 if(result){
  gui_state.snapshot_reused++;
  if(id+2!=(unsigned)scene.active)gui_state.background_reused++;
  clients[id].event.x=result-1;
  return;
 }
 gui_state.snapshot_full++;
 /* The scheduler can run between the session and client snapshots. A
  * future owner must not consume the registration edge of this snapshot. */
 if(client_io.token&&(!views[id].owned||client_io.generation!=views[id].generation))return;
 if(kg_surface_operation(client_io.operation)&&client_io.token&&views[id].owned&&client_io.generation==views[id].generation){
  unsigned secondary=kg_surface_word(&client_io,16);if(secondary>1){tasks[id].error=-22;return;}
  KgImage *image=secondary?&extra_images[id]:&images[id];
  int e=receive_surface(id,secondary);
  if(!e){GuiSurfaceAck ack={1,sizeof ack,id,client_io.generation,client_io.token,client_io.revision};e=k32_call(GUI_SURFACE_ACK,(u32)&ack,sizeof ack);}
  if(e)tasks[id].error=e;
  else if(client_io.operation!=KG_SURFACE_UPLOAD||(image->valid&&image->uploaded==image->width*image->height*2)){
   invalidate_owner(id);scene_window_damage(&scene,id+2,scene.window[id+2].r);
   for(unsigned i=0;i<child_capacity;i++)if(children[i].id&&children[i].owner==id)scene_window_damage(&scene,id+2,children[i].bounds);
  }
  return;
 }
 if(!client_io.token||client_io.generation!=views[id].generation||!views[id].owned){
  discard_pixels(image_pixels[id]);discard_pixels(extra_pixels[id]);
  images[id]=extra_images[id]=(KgImage){0};
 }
 if(clients[id].token&&(clients[id].token!=client_io.token||clients[id].generation!=client_io.generation))
  drop_child_owner(id);
 if(tasks[id].close_token){
  if(tasks[id].close_generation!=views[id].generation||tasks[id].close_generation!=client_io.generation||tasks[id].close_cancel!=client_io.event.key||(client_io.token&&client_io.token!=tasks[id].close_token)){
   tasks[id].close_token=0;if(tasks[id].close_tracked)gui_state.close_cancelled++;
   scene_damage(&scene,scene_title_control(scene.window[id+2].r,1));
  }
  else if(!client_io.token){
   unsigned elapsed=(k32_call(GUI_TICKS,0,0)-tasks[id].close_start)&0xffffff;
   if(tasks[id].close_tracked){
    if(elapsed>gui_state.close_release)gui_state.close_release=elapsed;
    gui_state.close_done++;
   }
   scene_close(&scene,id+2);tasks[id].close_token=0;capture=0;
  }
 }
 unsigned yes=views[id].owned&&views[id].kind==1&&client_io.generation==views[id].generation&&client_io.revision;
 if(scene.task[id].graphical!=(int)yes)
  scene_damage(&scene,shell_taskbar(&scene));
 scene.task[id].graphical=yes;scene.task[id].menu=yes&&client_io.token&&(client_io.event.control&KG_INPUT_MENU);
 if(yes&&client_io.token&&(clients[id].token!=client_io.token||clients[id].generation!=client_io.generation)){
  tasks[id].title[0]=tasks[id].session_path[0]=tasks[id].snapshot=0;
  GuiWindow *w=&scene.window[id+2];scene_damage(&scene,(Rect){w->r.x,w->r.y,w->r.w+6,w->r.h+6});
  scene.task[id].restored=(Rect){0};scene.task[id].placement=0;
  w->r.w=client_io.width+16;w->r.h=client_io.height+KG_CLIENT_TRIM;
  w->r.x=id?scene.width-w->r.w-16:16;w->r.y=id?scene.height-w->r.h-40:40;
  if(w->r.y<40)w->r.y=40;
  restore_app_layout(id,views[id].program);
  scene_focus(&scene,id+2);
  if(tasks[id].resume){
   tasks[id].resume=0;
   scene_space(&scene,(layout.panes>>2)&3,0);
  }
  scene_damage(&scene,w->r);
 }
 if(exit_pending&&clients[id].event.key!=client_io.event.key)exit_pending=0;
 if(!client_io.operation&&clients[id].token==client_io.token&&clients[id].generation==client_io.generation&&client_io.token){
  clients[id].event=client_io.event;clients[id].revision=client_io.revision;return;
 }
 if(clients[id].revision!=client_io.revision||clients[id].generation!=client_io.generation||clients[id].token!=client_io.token){
  if(yes)scene_window_damage(&scene,id+2,scene.window[id+2].r);
  if(client_io.operation==KG_FRAME&&primary_frames[id].front){
   k32_free(primary_frames[id].front);primary_frames[id].front=0;primary_frames[id].bytes=0;
  }
  canvas_cache[id].dirty=1;
  clients[id]=client_io;
 }
}
#include "desktop/windows.inc"

#include "desktop/commands.inc"

/* Never execute a string read from KGUILAY.DAT. Resolve a live registry
 * entry, excluding shells, settings and command lines with arguments. */
static int session_action(const char *program){
 static const unsigned char actions[]={ACT_CALCULATOR,ACT_CLOCK,ACT_FILES,ACT_EDITOR,ACT_IMAGE,ACT_WORDS,ACT_CALENDAR};
 for(unsigned i=0;i<sizeof actions;i++){
  const ShellApp *app=shell_app(actions[i]);
  if(app&&equal(app->command,program))return actions[i];
 }
 return 0;
}
static void remember_session(void){
 exit_layout=layout;
 exit_layout.session=SESSION_MAGIC;exit_layout.count=0;
 for(unsigned i=0;i<LAYOUT_APPS;i++)exit_layout.windows[i]=(SessionWindow){0};
 for(int i=0;i<scene.slots;i++)tasks[i].snapshot=0;
 exit_layout.panes=(layout.panes&3)|(scene.space<<2);
 for(unsigned i=0;i<LAYOUT_APPS;i++)exit_layout.apps[i].mode&=~LAYOUT_REOPEN;
 /* Snapshot before close negotiation. The v2 prefix remembers the first
  * instance of each app. KLS1 retains independent windows in Z order. */
 for(int at=scene.slots+1;at>=0&&exit_layout.count<LAYOUT_APPS;at--){
  int id=scene.order[at]-2;
  if(id<0||!scene.window[id+2].open||!clients[id].token||!scene.task[id].graphical||
     !views[id].owned||views[id].state==4||!session_action(views[id].program))continue;
  const char *name=views[id].program;
  SessionWindow *window=&exit_layout.windows[exit_layout.count++];
  tasks[id].snapshot=exit_layout.count;
  layout_capture_app(&window->app,&scene,id+2,name);
  if(tasks[id].session_path[0])kg_transport_copy(window->path,tasks[id].session_path,KG_RECENT_PATH);
  unsigned i=layout_index(&exit_layout,name);
  if(i==LAYOUT_APPS){
   /* Fewer eligible programs than records, so a free victim always exists. */
   i=exit_layout.next;
   while(exit_layout.apps[i].mode&LAYOUT_REOPEN)i=(i+1)%LAYOUT_APPS;
   exit_layout.next=i;
  }else if(exit_layout.apps[i].mode&LAYOUT_REOPEN)continue;
  layout_remember(&exit_layout,&scene,id+2,name);
  exit_layout.apps[i].mode|=LAYOUT_REOPEN;
 }
}
static void resume_session(void){
 if(!layout_available)return;
 scene_space(&scene,(layout.panes>>2)&3,0);
 if(layout.count){
  /* Reopen the backmost first. No command, drive, or full path comes
   * from disk. open_using revalidates Work paths and allowed file types. */
  for(resume_launch=layout.count;resume_launch;resume_launch--){
   const SessionWindow *window=&layout.windows[resume_launch-1];
   int act=session_action(window->app.program);
   if(!act)continue;
   if(!window->path[0])launch_app(act,0);
   else if(act==ACT_EDITOR||act==ACT_IMAGE){
    ShellDocument doc={.bitmap=act==ACT_IMAGE};
    kg_transport_copy(doc.path,window->path,KG_RECENT_PATH);
    open_using(&doc,shell_app(act));
   }
  }
  return;
 }
 unsigned started=0;
 resume_launch=~0u;
 for(unsigned i=0;i<LAYOUT_APPS;i++){
  AppLayout *entry=&layout.apps[i];
  if(!(entry->mode&LAYOUT_REOPEN))continue;
  int act=session_action(entry->program);
  if(!act||(started&(1u<<act)))continue;
  started|=1u<<act;
  launch_app(act,0);
 }
 resume_launch=0;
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
#include "desktop/notices.inc"
static const u8 *video_glyph(void *unused,unsigned code){(void)unused;return code>=32&&code<=126?font+(code-32)*16:glyph(code);}
static void terminal_video(unsigned id,Rect area){
 KvCanvas *v=video_cache[id];KvMeta *m=&v->meta;
 unsigned w=m->flags&KV_GRAPH?m->width:640,h=m->flags&KV_GRAPH?m->height:400;
 if(!w||w>640||!h||h>400||!m->columns||!m->rows)return;
 if(video_composed_slot!=id||video_composed_revision!=video_revision[id]||video_composed_generation!=video_generation[id]||video_composed_phase!=terminal_phase){
  if(!video_pixels||video_pixel_bytes<w*h){
   if(video_pixels){k32_free(video_pixels);video_pixels=0;}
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
  unsigned cols=(unsigned)scene.task[id].scroll_x,rows=(unsigned)scene.task[id].scroll_y;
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
 for(int i=0;i<5;i++)terminal_button(id,i+1,x+8+i*task_step(width),y+36,task_step(width)-4,names[i]);
 KvCanvas *video=id<K386_DOS_LIMIT&&video_generation[id]==v->generation?video_cache[id]:0;
 int scale=preferences.large&&(!video||!(video->meta.flags&KV_GRAPH))?2:1;
 int cell=8*scale,line_height=16*scale,cols=(width-16)/cell,rows=(height-104)/line_height;
 box(x+8,y+70,cols*cell,rows*line_height,tasks[id].terminal_valid&&!v->kind?rgb(0,0,0):color(0));
 Rect before=clip;Rect area={x+8,y+70,cols*cell,rows*line_height};
 int right=clip.x+clip.w,bottom=clip.y+clip.h;
 if(clip.x<area.x)clip.x=area.x;
 if(clip.y<area.y)clip.y=area.y;
 if(right>area.x+area.w)right=area.x+area.w;
 if(bottom>area.y+area.h)bottom=area.y+area.h;
 clip.w=right>clip.x?right-clip.x:0;clip.h=bottom>clip.y?bottom-clip.y:0;
 if(video&&clip.w&&clip.h)terminal_video(id,area);
 for(int row=(clip.y-area.y)/line_height;!video&&clip.w&&clip.h&&row<rows&&area.y+row*line_height<clip.y+clip.h;row++){
  int rr=row+scene.task[id].scroll_y;if(rr>=25)break;
  if(tasks[id].terminal_valid&&terminal_at(id)->generation==v->generation&&!v->kind){
   const u16 *codes=terminal_at(id)->codes+rr*80;
   u16 row_glyphs[80];u8 row_halves[80];k98_row(codes,row_glyphs,row_halves);
   for(int col=0;col<cols&&col+scene.task[id].scroll_x<80;col++){
    unsigned at=col+scene.task[id].scroll_x,half=row_halves[at],code=row_glyphs[at],attr=terminal_at(id)->attributes[rr*80+at];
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
  for(;col<cols&&col+scene.task[id].scroll_x<80;col++)line[col]=v->screen[rr*80+col+scene.task[id].scroll_x];
  line[col]=0;
  if(scale==2)text_double(x+8,y+70+row*line_height,line,color(7));
  else text(x+8,y+70+row*line_height,line,color(7));
 }
 if(!video&&v->owned&&(v->state==1||v->state==2)&&scene.active==(int)id+2){
  unsigned half=0,code=32;if(tasks[id].terminal_valid&&v->row<25&&v->column<80)code=k98_glyph(terminal_at(id)->codes+v->row*80,v->column,&half);
  box(x+8+((int)v->column-(int)half-scene.task[id].scroll_x)*cell,y+70+14*scale+((int)v->row-scene.task[id].scroll_y)*line_height,code>255?2*cell:cell,2*scale,color(6));
 }
 clip=before;
 int yy=y+height-30;const char *arrows[]={"Left","Right","Up","Down"};
 for(int i=0;i<4;i++)terminal_button(id,i+6,x+8+i*(width<336?42:48),yy,width<336?40:44,arrows[i]);
 if(scene.task[id].command||scene.task[id].shell){
  button(x+command_start(width),yy,60,scene.task[id].command?"Enter":"Cancel");
  button(x+command_start(width)+64,yy,60,scene.task[id].command?"Esc":"EOF");
 }else ui_label(x+208,yy+6,tasks[id].error?"Error:":!v->owned&&v->state?"Other owner":v->state==1?"Running":v->state==2?"Waiting":v->state==3?"Stopped":v->state==4?"Faulted":"Ended",color(10));
 if(tasks[id].error&&!scene.task[id].command&&!scene.task[id].shell)number(x+264,yy+6,-tasks[id].error,color(10));
 text(x+width-18,y+height-18,"/",color(10));
 if(tasks[id].editing){
  box(x+8,y+70,width-16,72,color(3));ui_label(x+16,y+78,"Run (End current first):",color(0));
  int n=tasks[id].length,visible=(width-40)/8,start=n>visible?n-visible:0;
  text(x+16,y+102,tasks[id].path+start,color(0));box(x+16+(n-start)*8,y+116,8,2,color(4));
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
static void draw_bitmap(const u16 *p,unsigned stride,unsigned sx,unsigned sy,unsigned sw,unsigned sh,Rect target,Rect visible){
 int l=visible.x,t=visible.y,right=l+visible.w,bottom=t+visible.h;
 if(l>=right||t>=bottom)return;
 for(int col=l;col<right;col++)scale_xmap[col-l]=sx+(unsigned)(col-target.x)*sw/(unsigned)target.w;
 /* The viewport and damage intersection already bounds this entire row.
  * Store it directly and use the exact existing cube quantization. */
 for(int row=t;row<bottom;row++){
  unsigned source=(sy+(unsigned)(row-target.y)*sh/(unsigned)target.h)*stride;u8 *out=pixel(l,row);
  if(info.bpp==2)for(int col=l;col<right;col++){u16 c=p[source+scale_xmap[col-l]];*out++=c;*out++=c>>8;}
  else for(int col=l;col<right;col++){u16 c=p[source+scale_xmap[col-l]];*out++=16+bitmap_cube5[c>>11]*36+bitmap_cube6[(c>>5)&63]*6+bitmap_cube5[c&31];}
 }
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
     draw_bitmap(p,im->width,sx,sy,sw,sh,(Rect){xx,yy,d->w,d->h},(Rect){l,t,right-l,bottom-t});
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
static int sampling_window;
static void client_canvas(unsigned id,Rect area,const KgDrawFrame *f,unsigned window,CanvasCache *cache){
 Rect visible=intersect(clip,area);
 if(!visible.w||!visible.h)return;
 if(sampling_window){raster_canvas(id,area,f,!window);return;}
 unsigned pitch=area.w*info.bpp,bytes=(pitch*area.h+4095)&~4095u;
 if(cache->pixels&&(cache->width!=(unsigned)area.w||cache->height!=(unsigned)area.h))drop_canvas(cache);
 if(!cache->pixels&&!cache_backoff&&bytes<=canvas_limit&&scene.active==(int)id+2&&clients[id].token&&tasks[id].child_focus==window&&(!window||f->front)){
  while(bytes>canvas_limit-canvas_used&&evict_canvas()){}
  /* A failed optional allocation must never discard the wallpaper or
   * DOS scratch buffers, nor retry on every strip of the same paint. */
  u8 *pixels=k32_alloc(bytes);
  if(!pixels){cache_backoff=3;gui_state.cache_misses++;}
  if(pixels){*cache=(CanvasCache){pixels,bytes,area.w,area.h,0,1};canvas_used+=bytes;}
 }
 if(!cache->pixels){raster_canvas(id,area,f,!window);return;}
 if(!cache->last||(scene.active==(int)id+2&&tasks[id].child_focus==window))cache->last=++canvas_clock;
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
 Rect saved=clip;
 clip=intersect(saved,(Rect){x+8,y+KG_CLIENT_TOP,width-16,height-KG_CLIENT_TRIM});
 if(clip.w&&clip.h)client_canvas(id,app_canvas(&scene,id),&primary_frames[id],0,&canvas_cache[id]);
 clip=saved;
 button(x+8,y+height-32,72,"Tasks");
 if(scene.task[id].placement>=4&&!scene.task[id].faulted){
  const char *arrows[]={"<",">","^","v"};
  for(int i=0;i<4;i++){
   int xx=x+86+50*i;
   keycap((Rect){xx,y+height-32,46,28},paper(),hairline());
   text(xx+19,y+height-26,arrows[i],pan_available(&scene,id,i)?ink():hairline());
  }
 }else ui_label(x+88,y+height-22,views[id].state==3?"Stopped":views[id].state==4?"Faulted":views[id].state==0?"Ended":"PM32 GUI client",style_color(kg_chrome_themes[preferences.theme].ink));
 if(scene.task_menu==id+3){
  static const char *const actions[]={"Run","Stop","Resume","End","Again"};
  for(int item=0;item<5;item++)button(x+8+item*task_step(width),y+height-64,task_step(width)-4,actions[item]);
 }
 if(scene.task[id].faulted)button(x+width-108,y+height-32,80,"Again");
 text(x+width-18,y+height-18,"/",color(10));
 if(tasks[id].editing){
  box(x+8,y+70,width-16,72,color(3));ui_label(x+16,y+78,"Run (End current first):",color(0));
  int n=tasks[id].length,visible=(width-40)/8,start=n>visible?n-visible:0;
  text(x+16,y+102,tasks[id].path+start,color(0));ui_label(x+16,y+126,"Enter: start   Esc: cancel",color(10));
 }
}
#include "desktop/input.inc"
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
#include "desktop/builtins.inc"
#include "desktop/frames.inc"
#include "desktop/switcher.inc"
#include "desktop/shell.inc"
#include "desktop/compositor.inc"
#include "desktop/capture.inc"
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
 children=inline_children;child_capacity=CHILD_INITIAL;
 canvas_cache=inline_cache;paint_layers=inline_layers;
 terminal_phase=1;paint_target=framebuffer;pointer=~0u;
 if((k32_query()&23)!=23)return 1;
 int e=k32_call(GUI_INFO,(u32)&info,sizeof info);if(e)return 2;
 if(info.magic!=0x3149474b||info.version!=1||info.width>800||info.height>600||(info.bpp!=1&&info.bpp!=2)||info.pitch!=info.width*info.bpp)return 3;
 for(unsigned i=0;i<32;i++)bitmap_cube5[i]=(i*255/31+25)/51;
 for(unsigned i=0;i<64;i++)bitmap_cube6[i]=(i*255/63+25)/51;
 if(k32_call(GUI_FONT,(u32)font,sizeof font))return 4;
 shared.groups[0]=(u32)initial_channels;channel_groups=1;
 if(k32_call(GUI_IMAGE_CLIP,(u32)&shared,sizeof shared))return 5;
#define INIT_OWNER(type,name) name=inline_##name;
 OWNER_TABLES(INIT_OWNER)
#undef INIT_OWNER
 gui_state.bitmap_magic=0x3153474b;gui_state.bitmap_meta=(u32)images;gui_state.bitmap_pixels=(u32)image_pixels;gui_state.bitmap_stride=sizeof image_pixels[0];gui_state.bitmap_frames=(u32)clients;
 gui_state.surfaces_version=3;gui_state.extra_meta=(u32)extra_images;gui_state.extra_pixels=(u32)extra_pixels;gui_state.extra_stride=sizeof extra_pixels[0];gui_state.surface_budget=k32_info()->heap_limit-k32_info()->heap_base;
 gui_state.layers_magic=0x3257474b;gui_state.layers=(u32)children;gui_state.layers_stride=sizeof(ChildWindow);
 gui_state.efficiency_magic=0x3145474b;
 gui_state.cache_magic=0x3143474b;gui_state.layers_capacity=child_capacity;gui_state.primary_frames=(u32)primary_frames;
 scene_init(&scene,info.width,info.height);scene_slots(&scene,info.features&GUI_FOUR_SLOTS?4:2);if(info.features&GUI_VARIABLE_SLOTS)scene.dynamic=scene.slots;gui_state.x0=scene.window[0].r.x;gui_state.y0=scene.window[0].r.y;gui_state.x1=scene.window[1].r.x;gui_state.y1=scene.window[1].r.y;
 preferences.language=startup_japanese(argc,argv);
 K32Revision prefs_file;kg_preferences_load(&preferences,&prefs_file);
 if(argc>1&&equal(argv[1],"ja"))preferences.language=1;
 apply_preferences();
 desktop_status.free_kib=desktop_status.volume=~0u;
 canvas_limit=CACHE_NORMAL;sample_memory(0);
 int read_layout=kg_state_read(KG_LAYOUT_FILE,&layout,LAYOUT_PREFIX,&layout_revision);
 if(read_layout==-22){
  read_layout=kg_state_read(KG_LAYOUT_FILE,&layout,sizeof layout,&layout_revision);
  if(!layout_valid_session(&layout))read_layout=-22;
 }
 layout_available=!read_layout;
 if((!layout_validate(&layout)&&layout_revision.exists)||read_layout){
  layout_available=0;layout=(WindowLayout){0};
 }
 registry_load();discover_packages();scan_packages();load_pins();load_history();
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
  if(preferences.startup==KG_APP_SESSION)resume_session();
  else if(preferences.startup)launch_app(startup[preferences.startup],0);
 }
 unsigned batched=0;
 for(;;){
  GuiEvent4 event4={0};int got=k32_call(GUI_EVENT,(u32)&event4,sizeof event4);GuiEvent event=event4.base;
  if(got<0){gui_state.error=7;return 7;}
  if(!got){if(process_mailboxes()&&paint()){gui_state.error=8;return 8;}k32_wait(K32_WAIT_TIME,16);continue;}
  scene_notice_tick(&scene,event.ticks);
  if(scene.shell_page==SHELL_TASKS&&((event.ticks-task_refresh)&0xffffff)>=307200){
   task_refresh=event.ticks;scene_damage(&scene,shell_panel(&scene));
  }
  if(event.type==GUI_TIMER&&!scene.notice){
   int note=k32_call(GUI_NOTICE,0,0);
   if(note>=KG_NOTICE_SAVED&&note<=KG_NOTICE_CANCELLED)scene_notice_set(&scene,GN_SAVED+note-KG_NOTICE_SAVED);
  }
  /* Preserve the oldest timestamp until the merged frame is visible. */
  int editing_search=scene.shell_page==SHELL_SEARCH&&event.type==GUI_KEY&&
     !(event.buttons&(KG_MOD_ALT|KG_MOD_CTRL))&&
     (event.key==8||(event.key>=32&&event.key<=126));
  if(!input_pending)batched=0;
  if(!batched&&(event.type==GUI_KEY||(event.type==GUI_BUTTON&&(event.buttons&1)))){
   input_sample=event.ticks;input_pending=1;
   input_taken=k32_call(GUI_TICKS,0,0);
   input_source=event.type==GUI_BUTTON?1:event.key==13?2:scene.shell_page?3:4;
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
   for(unsigned id=0;id<(unsigned)scene.slots;id++)if(tasks[id].terminal_valid&&scene.window[id+2].open&&!scene.window[id+2].hidden){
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
    }else {unsigned blink=0;for(unsigned i=0;i<2000;i++)if(terminal_at(id)->attributes[i]&2){blink=1;break;}
     if(blink)scene_window_damage(&scene,id+2,scene.window[id+2].r);
    }
   }
  }
  int previous_focus=scene.active,previous_slots=scene.slots;
  for(int id=0;id<previous_slots;id++)tasks[id].previous=scene.window[id+2].r;
  /* A child may OPEN/SUBSCRIBE between timer events. Route input against
   * its current generation/token, never the ended root's cached canvas. */
  /* Plain search edits belong to the desktop, not to a child window. */
  if(event.type==GUI_BUTTON)refresh();
  if(event.type==GUI_KEY&&!editing_search){
   /* Launch rechecks the whole table in launch_app. Avoid doing that twice. */
   int search_enter=scene.shell_page==SHELL_SEARCH&&event.key==13;
   int targeted=!scene.shell_page&&scene.active>=2&&
    (event.key==11||((event.buttons&KG_MOD_ALT)&&event.key==283)||
     (!(event.buttons&(KG_MOD_ALT|KG_MOD_CTRL))&&event.key>=32&&event.key<=126&&
      (clients[scene.active-2].event.control&KG_INPUT_KEYS)));
   if(!search_enter)refresh_scope(targeted?scene.active-2:-1);
  }
  Rect prior[2]={scene.window[0].r,scene.window[1].r};
  for(int id=0;id<scene.slots;id++){
   tasks[id].prior=scene.window[id+2].r;tasks[id].placement=scene.task[id].placement;tasks[id].space=scene.task[id].space_of;
  }
  int act;
  for(unsigned id=0;id<(unsigned)scene.slots;id++){
   scene.task[id].guarded_close=clients[id].token&&(clients[id].event.control&KG_INPUT_CLOSE);
   scene.task[id].shell=views[id].owned&&views[id].kind==1&&equal(views[id].program,"KSH32.EXE");
   scene.task[id].command=tasks[id].editing;scene.task[id].faulted=views[id].state==4;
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
     ((tasks[scene.active-2].editing&&event.key!=9)||(!tasks[scene.active-2].editing&&clients[scene.active-2].token&&event.key!=289&&((event.key==9&&(clients[scene.active-2].event.control&KG_INPUT_TAB))||((clients[scene.active-2].event.control&KG_INPUT_KEYS)&&event.key!=9))))){
   scene.slot=scene.active-2;scene.key=event.key;act=ACT_KEY;
  }else act=scene_event4(&scene,&event4);
  if(layout_available)for(int id=0;id<scene.slots+2;id++)
   if(!same_rect(id<2?prior[id]:tasks[id-2].prior,scene.window[id].r)||(id>=2&&(tasks[id-2].placement!=(unsigned)scene.task[id-2].placement||tasks[id-2].space!=(unsigned)scene.task[id-2].space_of))){
    if(layout_remember(&layout,&scene,id,id<2?0:views[id-2].program)){layout_dirty=1;layout_changed=event.ticks;}
   }
  if(event.type==GUI_BUTTON&&!(event.buttons&1)&&!scene.drag&&!scene.resize)layout_save();
  if(act==ACT_CAPTURE_SCREEN||act==ACT_CAPTURE_WINDOW){
   Rect area=act==ACT_CAPTURE_WINDOW?scene.window[scene.active].r:(Rect){0,0,scene.width,scene.height};
   scene_notice_set(&scene,GN_NONE);
   scene_notice_set(&scene,save_capture(area)<0?GN_CAPTURE_FAILED:GN_CAPTURE);
   act=ACT_NOTICE_INPUT;
  }
  if(act==ACT_EXIT||act==ACT_REBOOT){
   if(!exit_pending){
    if(layout_available&&preferences.startup==KG_APP_SESSION)remember_session();
    exit_pending=act==ACT_REBOOT?2:1;closing_slot=0;
   }
   act=ACT_NONE;
  }
  int task_end=act==ACT_TASK_END;
  if(task_end){
   unsigned id=scene.slot;
   refresh();
   act=ACT_NONE;
   if(scene.task[id].task_generation==scene.task_expected){
    if(clients[id].token&&(clients[id].event.control&KG_INPUT_CLOSE))act=ACT_END;
    else if(session_command(id,GS_END,0))scene_notice_set(&scene,GN_SESSION_FAILED);
    else {scene_close(&scene,id+2);refresh();}
   }
  }
  if(act==ACT_END&&scene.slot<scene.slots&&clients[scene.slot].token&&(clients[scene.slot].event.control&KG_INPUT_CLOSE)&&
     (task_end||(event.type==GUI_KEY&&(event.buttons&KG_MOD_ALT)&&event.key==283)||
      (event.type==GUI_BUTTON&&point_in(scene_title_control(scene.window[scene.slot+2].r,1),event.x,event.y)))){
   unsigned id=scene.slot;
   if(task_end)scene_focus(&scene,id+2);
   /* The owner may show an unsaved-document dialog or cancel. Keep its
    * focus, Z order and pinned state until the matching token disappears. */
   if(!tasks[id].close_token){
    KgEvent q={.type=KG_QUIT,.key=1};
    if(!client_event(id,&q)){
     tasks[id].close_generation=views[id].generation;tasks[id].close_token=clients[id].token;
     tasks[id].close_cancel=clients[id].event.key;tasks[id].close_start=event.ticks;tasks[id].close_tracked=1;
     gui_state.close_sent++;close_feedback_pending=1;
     scene_damage(&scene,scene_title_control(scene.window[id+2].r,1));
    }else scene_notice_set(&scene,GN_SESSION_FAILED);
   }
   act=ACT_NONE;
  }
  action(act);if(event.type==GUI_TIMER){
   refresh();
   if(!exit_pending&&scene.dynamic&&scene.slots>(info.features&GUI_FOUR_SLOTS?4:2)){
    int i=0;
    while(i<scene.slots&&!views[i].state&&!scene.window[i+2].open)i++;
    if(i==scene.slots)reclaim();
   }
  }
  process_mailboxes();
  update_status(&event);
  if(exit_pending){
   if(closing_slot&&(!clients[closing_slot-1].token||clients[closing_slot-1].token!=tasks[closing_slot-1].close_token))closing_slot=0;
   if(!closing_slot){
    int id=-1;
    for(int at=scene.slots+1;at>=0;at--){
     int w=scene.order[at]-2;
     if(w>=0&&clients[w].token&&(clients[w].event.control&KG_INPUT_CLOSE)){id=w;break;}
    }
    if(id<0){
     if(layout_available&&preferences.startup==KG_APP_SESSION){layout=exit_layout;layout_dirty=1;}
     layout_save();save_history();
     if(exit_pending==2)k32_call(GUI_REBOOT,0,0);
     return 0;
    }
    scene.window[id+2].open=1;scene_focus(&scene,id+2);
    KgEvent q={.type=KG_QUIT,.key=2};
    if(!client_event(id,&q)){
     closing_slot=id+1;tasks[id].close_tracked=0;tasks[id].close_generation=views[id].generation;
     tasks[id].close_token=clients[id].token;tasks[id].close_cancel=clients[id].event.key;
    }else exit_pending=0;
   }
  }
  for(unsigned id=0;id<(unsigned)scene.slots;id++)if(scene.task[id].graphical&&clients[id].token){
   Rect r=scene.window[id+2].r;
   if(id<(unsigned)previous_slots&&(r.w!=tasks[id].previous.w||r.h!=tasks[id].previous.h)){capture=0;Rect area=app_canvas(&scene,id);KgEvent change={.type=KG_RESIZE,.width=area.w,.height=area.h};client_event(id,&change);}
   if(previous_focus!=scene.active&&(previous_focus==(int)id+2||scene.active==(int)id+2)){KgEvent focus={.type=KG_FOCUS,.key=scene.active==(int)id+2};client_event(id,&focus);capture=0;}
  }
  if(act==ACT_NONE)client_mouse(&event);
  input_focus();
  gui_state.mx=scene.mx;gui_state.my=scene.my;gui_state.x0=scene.window[0].r.x;gui_state.y0=scene.window[0].r.y;gui_state.x1=scene.window[1].r.x;gui_state.y1=scene.window[1].r.y;gui_state.active=scene.active;gui_state.drag=scene.drag;
  terminal_report();
  /* Consume input in order, but avoid repainting obsolete search results.
   * A short burst is bounded even when the keyboard never goes idle. */
  if((editing_search||(event.type==GUI_KEY&&event.key==11))&&scene.shell_page==SHELL_SEARCH&&batched<7&&k32_call(GUI_EVENT,0,0)>0){
   batched++;gui_state.search_merges++;continue;
  }
  batched=0;
  e=paint();if(e){gui_state.error=8;return 8;}
  if((once&&gui_state.events>=20)||(proof&&gui_state.events>=16))return 0;
 }
}
