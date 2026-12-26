#include "host.h"
#include "../k386/extended.h"
#include "../k386/resources.h"
#include "../window/hardware.h"

u16 host_dynamic_tables;
static u16 cold,index_segment;
static void set_segment(unsigned id,unsigned seg){
 mem_put(index_segment,2*id,seg);mem_put(index_segment,2*id+1,seg>>8);
}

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

/* Index lifetime follows the directory. The much larger aligned working
 * area belongs only to PM32 owners that swap their page tables. */
static unsigned table_users;
int host_bank_active(void){return index_segment!=0;}
int host_bank_start(void){
 index_segment=mem_alloc(K386_SLOT_LIMIT*sizeof(u16));
 if(!index_segment)return 8;
 mem_fill(index_segment,0,K386_SLOT_LIMIT*sizeof(u16),0);
 return 0;
}
unsigned host_tables_acquire(void){
 if(!table_users){
  host_dynamic_tables=mem_alloc(16384);
  if(!host_dynamic_tables)return 0;
 }
 table_users++;
 return host_dynamic_tables;
}
void host_tables_release(void){
 if(table_users&&!--table_users){
  mem_free(host_dynamic_tables);
  host_dynamic_tables=0;
 }
}

int host_bank_grow(unsigned id){
 unsigned bytes=HOST_PAIR_OFFSET+((id&1)?0:6*sizeof(u32));
 unsigned seg=mem_alloc(bytes);
 if(!seg)return 8;
 mem_fill(seg,0,bytes,0);
 set_segment(id,seg);
 if(id<4)host_slots[id]=(K32HostSlot){0};
 return 0;
}

void host_bank_trim(unsigned first,unsigned count){
 for(unsigned id=first;id<count;id++){if(cold&&id<4)continue;mem_free(host_task_address(id)>>4);set_segment(id,0);}
}
void host_bank_close(unsigned count){
 host_bank_trim(2,count);
 mem_free(index_segment);index_segment=0;
}

u32 host_task_address(unsigned id){
 if(id<2)return (u32)host_box*16+__builtin_offsetof(K32HostMailbox,task)+id*sizeof(K32HostView);
 if(index_segment&&(!cold||id>=4))return (mem_get(index_segment,id*2)|(u32)mem_get(index_segment,id*2+1)<<8)*16;
 return cold?(u32)cold*16+(id-2)*sizeof(K32HostView):0;
}

void host_task_read(unsigned id,unsigned offset,void *out,unsigned n){
 u32 p=host_task_address(id)+offset;u16 ds;
 __asm__ volatile("movw %%ds,%0":"=r"(ds));
 mem_copy(ds,(unsigned long)out,p>>4,p&15,n);
}

void host_task_write(unsigned id,unsigned offset,const void *data,unsigned n){
 u32 p=host_task_address(id)+offset;u16 ds;
 __asm__ volatile("movw %%ds,%0":"=r"(ds));
 mem_copy(p>>4,p&15,ds,(unsigned long)data,n);
}
