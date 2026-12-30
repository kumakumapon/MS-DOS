#ifndef KGUI32_PROTOCOL_H
#define KGUI32_PROTOCOL_H
#include "../k38632/elf.h"
#include "../k386/extended.h"
#include "../kproc/status.h"
enum {GUI_INFO=64,GUI_EVENT,GUI_PRESENT,GUI_FONT,GUI_PROOF,GUI_SESSION,GUI_SNAPSHOT,GUI_CLIENT_VIEW,GUI_CLIENT_EVENT,GUI_SURFACE_ACK,GUI_LANGUAGE,GUI_VIDEO_READ,GUI_PREFERENCES_REV,GUI_IMAGE_CLIP,GUI_REBOOT,GUI_DESKTOP_CLOCK,GUI_DISK_ACTIVITY,GUI_OPTIONS,GUI_STATUS,GUI_NOTICE,GUI_TICKS,GUI_PERFORMANCE,GUI_CAPACITY,GUI_CURSOR};
enum {GS_CREATE=1,GS_END,GS_PAUSE,GS_RESUME,GS_KEY,GS_RESTART,GS_FOCUS=8,GS_RECOVER,GS_PRIORITY};
typedef struct {u32 version,size,slot,generation,operation,key;char path[128];} GuiSessionCommand;
typedef struct {
 u32 version,size,slot,generation,state,kind,exit_code,fault,counter,column,row,keys,cpu_ticks,runs,owned,text_revision;
 char program[16],screen[2000];
} GuiSessionView;
/* Snapshot v4 requests the v3 capacity. For a matching GUI generation,
 * a positive reply returns memory KiB + 1 and only this prefix. */
#define GUI_VIEW_PREFIX __builtin_offsetof(GuiSessionView,screen)
/* Snapshot version 3 preserves the version 1 layout as its prefix. */
typedef struct {GuiSessionView session;u32 memory_kb;} GuiTaskSnapshot;
/* Read only while the process tree is visible. Older snapshots are unchanged. */
typedef struct {KpStatus process;u32 priority,reason;} GuiProcessSnapshot;
_Static_assert(sizeof(GuiSessionCommand)==152,"session command ABI");
_Static_assert(sizeof(GuiSessionView)==2080,"session view ABI");
/* GUI_SNAPSHOT v2 is a fixed read-only 80x25 PC-98 text/attribute snapshot.
 * The dedicated desktop owns the destination. Transport chunks remain <=1024. */
typedef struct {
 u32 version,size,slot,generation,revision,state,column,row;
 u16 codes[2000],attributes[2000];
} GuiTerminalView;
_Static_assert(sizeof(GuiTerminalView)==8032,"terminal snapshot ABI v2");
enum {GUI_MOTION=1,GUI_BUTTON=2,GUI_KEY=3,GUI_TIMER=4,GUI_WHEEL=5};
typedef struct {u32 magic,version,size,width,height,bpp,pitch,features,colors[16];} GuiInfo;
typedef struct {u32 sequence,type,x,y,buttons,key,ticks,states[2],counters[2],lost;} GuiEvent;
typedef struct {GuiEvent base;u32 extra_states[2],extra_counters[2];} GuiEvent4;
_Static_assert(sizeof(GuiEvent4)==64,"extended event ABI");
enum {GUI_FOUR_SLOTS=16,GUI_VIDEO_MODES=32,GUI_VARIABLE_SLOTS=64};
typedef struct {u32 version,size,slot,generation,region,offset,data,bytes,revision,reserved[7];} GuiVideoRead;
_Static_assert(sizeof(GuiVideoRead)==64,"private video read ABI");
typedef struct {u32 version,size,slot,generation,token,revision;} GuiSurfaceAck;
typedef struct {u32 pixels,x,y,width,height,pitch;} GuiPresent;
/* GUI_FONT accepts this bounded in/out request in addition to the original
 * 1520-byte ASCII table. Only the dedicated desktop can request CG-ROM data. */
typedef struct {u32 version,size,code,columns;u8 bitmap[32];} GuiGlyph;
_Static_assert(sizeof(GuiGlyph)==48,"CG-ROM glyph ABI");
#define GUI_HOST_TAG 0x314c4f56u /* Tail bytes: volume, absolute pointer, gesture tag, wheel counter. */
#define GUI_GESTURE_TAG 0x80u
/* GUI_STATUS keeps its original four words as a writable prefix. */
typedef struct {u32 date,minutes,free_kib,volume,largest_kib;} GuiStatus;
enum { GUI_STATUS_V1_BYTES=16 };
_Static_assert(__builtin_offsetof(GuiStatus,largest_kib)==GUI_STATUS_V1_BYTES&&sizeof(GuiStatus)==20,"status ABI");
typedef struct {u32 elapsed,pixels,input,has_input;} GuiPaintSample;
typedef struct {
 char signature[8];u32 version,size,owner,cookie,hz,ready;
 u32 startup,frames,paint_last,paint_max,pixels_last,pixels_total,input_count,input_last,input_max;
} GuiPerformance;
_Static_assert(sizeof(GuiPerformance)==68,"performance debugger ABI");
/* Debugger producer, not an application interface. busy/ready guard the native
 * record. CPU samples are produced by actual protected execution. */
typedef struct {
 char signature[8];u16 version,size,busy,ready;
 u32 owner,cookie,state,error,width,height,bpp,presents,events,rejected,unknown,
     graphics,runtime,appmask,quanta,rect[4],input_lost,owned_workers,
     worker_generation[2],worker_counter[2],worker_state[2],largest_before,largest_after,
     scratch,tables,framebuffer,last_key,completed,reserved[26];
} GuiDriverRecord;
_Static_assert(sizeof(GuiInfo)==96,"GUI info ABI");
_Static_assert(sizeof(GuiEvent)==48,"GUI event ABI");
_Static_assert(sizeof(GuiDriverRecord)==256&&__builtin_offsetof(GuiDriverRecord,reserved[24])==248,"GUI debugger ABI");
#endif
