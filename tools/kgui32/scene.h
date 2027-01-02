#ifndef KGUI32_SCENE_H
#define KGUI32_SCENE_H
#include "gui.h"
#include "sdk/protocol.h"
typedef struct {int x,y,w,h;} Rect;
enum { TASK_SAMPLES=20, OTHER_SPACE=2 };
typedef struct {
 u32 generation,stamp,cpu,percent;
 int started,valid;
 unsigned next,count;
 u8 load[TASK_SAMPLES];
 u32 memory[TASK_SAMPLES];
} TaskMeter;
void task_sample(TaskMeter *,const GuiSessionView *,u32,u32);
typedef struct {Rect r;int open,hidden;u32 id,owner,generation;} GuiWindow;
enum { SHELL_APP_LIMIT=20, SHELL_MRU=12, NOTICE_LIMIT=12, SHELL_DOC_LIMIT=10, SHELL_PIN_LIMIT=4 };
enum { SCENE_DAMAGE_LIMIT=12 };
typedef struct { unsigned volume,bitmap,pinned;char path[KG_RECENT_PATH]; } ShellDocument;
typedef struct {
 unsigned version,recent_apps,document_count;
 unsigned app_recent[SHELL_MRU];
 ShellDocument documents[SHELL_DOC_LIMIT];
} ShellHistory;
enum {
 GN_NONE, GN_SLOTS_FULL, GN_START_FAILED, GN_APP_MISSING, GN_WORKERS_STARTED, GN_WORKERS_STOPPED,
 GN_WORKER_FAILED, GN_SESSION_FAILED, GN_APP_FAULTED, GN_LAYOUT_SAVE_FAILED, GN_HISTORY_SAVE_FAILED, GN_DOCUMENT_PIN_LIMIT,
 GN_SAVED, GN_SAVE_FAILED, GN_COPIED, GN_COPY_FAILED, GN_CANCELLED, GN_NO_MEMORY, GN_CAPTURE, GN_CAPTURE_FAILED
};
typedef struct {
 Rect restored;
 unsigned space_of,pan_x,pan_y,task_generation,faulted;
 int scroll_x,scroll_y,graphical,menu,shell,command,placement;
 unsigned guarded_close;
 unsigned tree_slot,tree_depth,tree_seen,priority,reason,last_runs,idle_samples;
 KpStatus proc;
 unsigned task_group; /* one-based leader index, zero for ungrouped tasks */
} SceneSlot;
typedef struct {
 int width,height,mx,my,buttons,active,drag,dx,dy;
 unsigned space,timeline,tree;
 int last_focus[4],above,title_id,title_x,title_y;
 u32 title_time;
 Rect drag_origin,preview;
 int dragging;
 SceneSlot *task,inline_task[4];
 GuiWindow *window,inline_window[6];
 int *order,inline_order[6];
 unsigned reserved_windows,window_serial,dynamic;
 Rect damage[SCENE_DAMAGE_LIMIT];unsigned damage_count,suppressed;
 u32 counters[4],states[4];int action_result;
 int launcher_focus; /* One-based so zero leaves arrows available for window movement. */
 int slot,key,resize,help,slots;
 unsigned task_target,task_expected,task_fault;
 unsigned package[2],package_index,package_operation;
 int package_result;
 u32 ticks,notice_started;
 unsigned notice,notice_click;
 unsigned shell_page,shell_selected,shell_top,shell_length,shell_swallow,shell_alt;
 char shell_query[28];
 unsigned app_pins,document_index,history_dirty,terminal_focus;
 unsigned task_menu;
 ShellHistory history;
 unsigned char notices[NOTICE_LIMIT],notice_count;
 unsigned preferred[3]; /* One-based catalog slot, zero asks the user. */
 ShellDocument pending_document;
 int pending_action;
 unsigned task_top,task_large;
} Scene;
enum {ACT_NONE,ACT_EXIT,ACT_START,ACT_STOP,ACT_NEW,ACT_RUN,ACT_KEY,ACT_END,ACT_PAUSE,ACT_RESUME,ACT_RESTART,ACT_SCROLL,ACT_CALCULATOR,ACT_CLOCK,ACT_SHELL,ACT_FILES,ACT_EDITOR,ACT_IMAGE,ACT_WORDS,ACT_SHELL32,ACT_CALENDAR,ACT_SETTINGS,ACT_MEMO,ACT_EXTRA,ACT_OPEN_WITH=1024,ACT_NOTICE_INPUT,ACT_REBOOT,ACT_OPEN_RECENT,ACT_PIN_CHANGED,ACT_HISTORY_CHANGED,ACT_TASK_END,ACT_CAPTURE_SCREEN,ACT_CAPTURE_WINDOW,ACT_MORE_DOS,ACT_RECLAIM,ACT_TASK_RECOVER,ACT_PACKAGES,ACT_PACKAGE_CHANGE,ACT_TASK_TREE,ACT_TASK_PRIORITY,ACT_TRANSFER};
void place_window(Scene *,int,int);
void scene_space(Scene *,unsigned,int);
Rect app_canvas(const Scene *,unsigned);
int pan_available(const Scene *,unsigned,int);
static inline int task_step(int width){return width<336?(width-16)/5:64;}
static inline int command_start(int width){return width<336?width-132:206;}
enum { LAUNCHER_SEARCH=10, LAUNCHER_MEMO, LAUNCHER_BUTTONS, LAUNCHER_HINT_Y=258 };
enum { LAUNCHER_APPS, LAUNCHER_GUIDE, LAUNCHER_GALLERY };
unsigned launcher_count(void);
Rect scene_launcher_button(unsigned index);
Rect scene_title_control(Rect window,int close);
int scene_launcher_action(unsigned index);
Rect scene_notice_rect(const Scene *);
void scene_notice_set(Scene *,unsigned kind);
void scene_notice_tick(Scene *,u32 ticks);
void scene_init(Scene *,int,int);
void scene_slots(Scene *,unsigned);
void scene_trim(Scene *,unsigned);
void scene_window_store(Scene *,GuiWindow *,int *,SceneSlot *,unsigned);
/* dynamic tracks mixed slots (zero for fixed mode). The top bar has four shortcuts. */
static inline int dos_slots(const Scene *s){return s->dynamic>4?4:s->dynamic?(int)s->dynamic:s->slots;}
int task_position(const Scene *,int);
int scene_task_step(const Scene *);
int scene_event4(Scene *,const GuiEvent4 *);
void scene_damage(Scene *,Rect);
void scene_resume_damage(Scene *,unsigned,int);
static inline int scene_covers(Rect front,Rect band){
 return front.x<=band.x&&front.y<=band.y&&front.x+front.w>=band.x+band.w&&front.y+front.h>=band.y+band.h;
}
unsigned scene_subtract(Rect,Rect,Rect [4]);
void scene_window_damage(Scene *,int,Rect);
void scene_focus(Scene *,int);
void scene_close(Scene *,int);
void scene_restore_window(Scene *,int,Rect,unsigned);
int scene_event(Scene *,const GuiEvent *);
#endif
