#ifndef K32_HOST_H
#define K32_HOST_H
#include "elf.h"
#include "../k386/abi.h"
/* A real-mode, bounded-slice service. The legacy K386 mailbox is unchanged. */
enum {K32_HOST_CREATE=1,K32_HOST_STEP,K32_HOST_KEY,K32_HOST_STOP,K32_HOST_RESUME,K32_HOST_END,K32_HOST_POLL};
typedef struct {K386View view;u32 generation;char command[128];u8 record[1024];} K32HostView;
typedef struct {
 char signature[8];u16 version,size,ready,error,command,session,key,busy,owner,reserved;
 u32 cookie;char path[128];K32HostView task[2];u8 failure[1024];
} K32HostMailbox;
_Static_assert(sizeof(K32HostMailbox)==7584,"K32HOST1 diagnostics ABI");
/* Host input is delivered synchronously by KEY. While no input is queued,
 * a 24-bit ARTIC deadline is enough to skip restoring the whole snapshot. */
typedef struct {u32 start,delay;} K32Wait;
static inline K32Wait host_wait_window(u32 start,u32 delay,unsigned mask,unsigned keys,unsigned escape){
 return (K32Wait){start,escape||((mask&1)&&keys)?0:(mask&2)?delay:~0u};
}
static inline int host_wait_pending(K32Wait w,u32 now){return ((now-w.start)&0xffffff)<w.delay;}
K32Wait services_wake(void);
typedef struct {u16 state,tables;u32 generation;u16 snapshot_xms;K32Wait wait;} K32HostSlot;
extern u16 host_box,host_dynamic_tables;
extern unsigned host_owner,host_key;
extern K32HostSlot host_slots[4];
unsigned host_has_slot(unsigned);
/* Dynamic views have a private trailer. Keep the public view intact. */
#define HOST_SLOT_OFFSET (sizeof(K32HostView)+K386_RESOURCE_BYTES)
#define HOST_PAIR_OFFSET (HOST_SLOT_OFFSET+sizeof(K32HostSlot))
extern char host_command[128];
int host_operate(unsigned,unsigned);
int host_bank_capacity(unsigned);
int host_bank_grow(unsigned);
int host_bank_start(void);
int host_bank_active(void);
unsigned host_tables_acquire(void);
void host_tables_release(void);
void host_bank_trim(unsigned,unsigned);
void host_bank_close(unsigned);
u32 host_task_address(unsigned);
void host_task_read(unsigned,unsigned,void *,unsigned);
void host_task_write(unsigned,unsigned,const void *,unsigned);
int host_xms_move(u16,u32,u16,u32,unsigned);
#endif
