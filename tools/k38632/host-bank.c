#include "host.h"
#include "../k386/extended.h"
#include "../window/hardware.h"

u16 host_dynamic_tables;
static u16 cold,expanded[K386_SLOT_LIMIT-2];

int host_bank_capacity(unsigned n){
 if(n==4){
  if(!cold){
   cold=mem_alloc(2*sizeof(K32HostView));
   if(!cold)return 8;
   mem_fill(cold,0,2*sizeof(K32HostView),0);
  }
  return 0;
 }
 if(n!=2||host_slots[2].state||host_slots[3].state)return 5;
 mem_free(cold);cold=0;return 0;
}

int host_bank_start(void){
 host_dynamic_tables=mem_alloc(16384);
 return host_dynamic_tables?0:8;
}

int host_bank_grow(unsigned id){
 unsigned seg=mem_alloc(sizeof(K32HostView));
 if(!seg)return 8;
 mem_fill(seg,0,sizeof(K32HostView),0);
 expanded[id-2]=seg;
 host_slots[id]=(K32HostSlot){0};
 return 0;
}

void host_bank_trim(unsigned first,unsigned count){
 for(unsigned id=first;id<count;id++){mem_free(expanded[id-2]);expanded[id-2]=0;}
}
void host_bank_close(unsigned count){
 host_bank_trim(2,count);
 mem_free(host_dynamic_tables);host_dynamic_tables=0;
}

u32 host_task_address(unsigned id){
 if(id<2)return (u32)host_box*16+__builtin_offsetof(K32HostMailbox,task)+id*sizeof(K32HostView);
 if(host_dynamic_tables&&(!cold||id>=4))return (u32)expanded[id-2]*16;
 return cold?(u32)cold*16+(id-2)*sizeof(K32HostView):0;
}

void host_task_read(unsigned id,unsigned offset,void *out,unsigned n){
 u32 p=host_task_address(id)+offset;u16 ds;
 __asm__ volatile("movw %%ds,%0":"=r"(ds));
 mem_copy(ds,(unsigned)out,p>>4,p&15,n);
}

void host_task_write(unsigned id,unsigned offset,const void *data,unsigned n){
 u32 p=host_task_address(id)+offset;u16 ds;
 __asm__ volatile("movw %%ds,%0":"=r"(ds));
 mem_copy(p>>4,p&15,ds,(unsigned)data,n);
}
