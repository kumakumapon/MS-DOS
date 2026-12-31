#ifndef K386_ABI_H
#define K386_ABI_H
typedef unsigned char k8;
typedef unsigned short k16;
typedef unsigned int k32;
enum { K386_SESSIONS=2, K386_SCREEN=2000, K386_SEGMENT=0x8000, K386_KEY_CAPACITY=128, K386_HANDLES=16, K386_DEPTH=4, K386_TRANSFER=1024 };
enum { K386_INVALID_WRITE=0x140 };
enum { K386_ENDED, K386_RUNNING, K386_WAITING, K386_STOPPED, K386_FAULTED };
enum { K386_CREATE=1,K386_STEP,K386_KEY,K386_STOP,K386_RESUME,K386_END,
       K386_SCHEDULE,K386_PRIORITY,K386_BUDGET,K386_INTERRUPT,K386_DESCRIBE,K386_POLL };
/* 13 belongs to the mixed manager's restart. Fixed read-only TVRAM transport
 * uses existing 1024-byte scratch and never exposes an arbitrary guest address. */
#define K386_TEXT 14u
#define K386_VIDEO 16u
typedef struct {
 char signature[8];k16 version,size,slot,first,count,flags,column,row,state,reserved;
 k32 generation;
 k16 codes[240],attributes[240];
} K386TextChunk;
_Static_assert(sizeof(K386TextChunk)==992,"bounded private text chunk");
typedef struct {
    k32 edi,esi,ebp,ignored,ebx,edx,ecx,eax,vector,error,eip,cs,eflags,esp,ss,es,ds,fs,gs;
} K386Frame;
typedef struct {
    k16 state,exit_code,fault,flags;
    k32 ticks,cr3,physical,eip,eflags,cr2,counter;
    k16 column,row,keys,psp;
    char screen[K386_SCREEN];
} K386View;
typedef struct {
    char signature[8];k16 version,size,ready,error,command,session,key,reserved;
    char path[128];K386View view[K386_SESSIONS];
} K386Mailbox;
#ifdef K386_MONITOR
typedef struct {
    K386Frame frame;
    k32 physical,pd;
    k16 allocation,request,handles[K386_HANDLES],line_count;
    k8 keys[K386_KEY_CAPACITY];k16 head,count;
} K386Session;
extern K386Mailbox k386_mailbox;
extern K386Session sessions[2];
extern unsigned api_slot_bias;
extern k32 monitor_base,page_directory[2],guest_tables[2],selected,saved_cr0,saved_cr3;
extern k8 transfer[K386_TRANSFER];
void pm_run(void);
int __attribute__((regparm(0))) kernel_trap(K386Frame *frame);
void kernel_finish(void);
#endif
#endif
