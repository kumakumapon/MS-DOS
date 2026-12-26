/* Exercise the real segment index against DOS paragraph-aligned mock RAM. */
#include <assert.h>
#include <string.h>
#include "host.h"
#include "../k386/resources.h"
#include "../window/hardware.h"

static u8 ram[640*1024];
static unsigned sizes[0xA000],base,live,fail;
K32HostSlot host_slots[4];
u16 host_box;

/* First-fit DOS paragraphs. Holes become contiguous again after free. */
static unsigned paragraphs(unsigned bytes){return (bytes+15)/16;}
unsigned mem_alloc(u32 bytes){
 if(fail)return 0;
 unsigned need=paragraphs(bytes),start=base;
 for(unsigned seg=base;seg<0xA000;){
  if(sizes[seg]){seg+=paragraphs(sizes[seg]);start=seg;continue;}
  if(++seg-start==need){
   sizes[start]=bytes;
   live++;
   return start;
  }
 }
 return 0;
}
void mem_free(unsigned seg){
 assert(seg&&sizes[seg]);
 memset(ram+seg*16,0xdd,sizes[seg]);
 sizes[seg]=0;
 live--;
}
u8 mem_get(unsigned seg,u32 at){return ram[seg*16+at];}
void mem_put(unsigned seg,u32 at,u8 v){ram[seg*16+at]=v;}
void mem_fill(unsigned seg,u32 at,u32 len,u8 v){memset(ram+seg*16+at,v,len);}

static void endurance(void){
 /* Keep two expanded owners live while repeatedly changing the free tail. */
 base=0x9000;
 assert(!host_bank_start()&&!host_bank_grow(2)&&!host_bank_grow(3));
 unsigned left=host_task_address(2),right=host_task_address(3);
 ram[left]=0x5a;ram[right+HOST_SLOT_OFFSET]=0xa5;
 for(unsigned cycle=0;cycle<10000;cycle++){
  unsigned id=4+cycle%8;
  for(unsigned i=4;i<id;i++)assert(!host_bank_grow(i));
  /* Leave two holes with sufficient combined space but neither big enough
   * to hold a host view. Removing the middle paragraph permits a retry. */
  unsigned half=(paragraphs(HOST_PAIR_OFFSET+6*sizeof(u32))+1)/2;
  unsigned a=mem_alloc(half*16),middle=mem_alloc(16),b=mem_alloc(half*16);
  assert(a&&middle==a+half&&b==middle+1);
  unsigned tail=mem_alloc((0xA000-b-half)*16);assert(tail==b+half);
  mem_free(a);mem_free(b);
  unsigned before=live;
  assert(host_bank_grow(id)==8&&!host_task_address(id)&&live==before);
  assert(!host_tables_acquire()&&!host_dynamic_tables&&live==before);
  mem_free(middle);
  assert(!host_bank_grow(id)&&host_task_address(id)==a*16);
  assert(!ram[a*16]&&!ram[a*16+HOST_SLOT_OFFSET]);
  mem_free(tail);
  assert(host_tables_acquire()&&host_task_address(id)==a*16);
  host_tables_release();
  assert(!host_dynamic_tables&&host_task_address(id)==a*16);
  host_bank_trim(4,id+1);
  for(unsigned i=4;i<=id;i++)assert(!host_task_address(i));
  assert(live==3&&host_task_address(2)==left&&host_task_address(3)==right);
  assert(ram[left]==0x5a&&ram[right+HOST_SLOT_OFFSET]==0xa5);
 }
 host_bank_close(4);
 assert(!live&&!host_dynamic_tables&&!host_bank_active());
}

int main(void){
 for(unsigned alignment=0;alignment<256;alignment++){
  base=0x1000+alignment;
  fail=1;assert(host_bank_start()==8&&!live&&!host_bank_active());fail=0;
  assert(!host_bank_start()&&host_bank_active()&&!host_dynamic_tables);
  assert(live==1&&sizes[base]==K386_SLOT_LIMIT*sizeof(u16));
  fail=1;assert(!host_tables_acquire()&&!host_dynamic_tables&&live==1);fail=0;
  unsigned tables=host_tables_acquire();
  assert(tables&&tables==host_dynamic_tables&&live==2);
  unsigned aligned=(tables*16+4095)&~4095u;
  assert(aligned+12288<=tables*16+sizes[tables]);
  /* Installing and restoring any page tables must preserve all IDs. */
  unsigned views[48];
  for(unsigned i=2;i<48;i++){
   assert(!host_bank_grow(i));
   views[i]=host_task_address(i);
   assert(views[i]&&sizes[views[i]/16]>=HOST_PAIR_OFFSET+(i%2?0:24));
  }
  fail=1;
  assert(host_bank_grow(48)==8);
  assert(host_tables_acquire()==tables);
  fail=0;
  host_tables_release();
  assert(host_dynamic_tables==tables&&sizes[tables]);
  memset(ram+aligned,0xa5,12288);
  assert(!host_task_address(48));
  for(unsigned i=2;i<48;i++)assert(host_task_address(i)==views[i]);
  host_bank_trim(40,48);
  assert(!host_task_address(40)&&host_task_address(39)==views[39]);
  unsigned other=mem_alloc(16);assert(other);
  assert(!host_bank_grow(40)&&host_task_address(40)!=views[40]);
  for(unsigned i=0;i<12288;i++)assert(ram[aligned+i]==0xa5);
  host_tables_release();
  assert(!host_dynamic_tables&&host_bank_active()&&!sizes[tables]);
  /* A new acquisition can land elsewhere without moving the live views. */
  unsigned blocker=mem_alloc(16);assert(blocker==tables);
  assert(host_tables_acquire()&&host_dynamic_tables!=tables);
  host_tables_release();
  for(unsigned i=2;i<40;i++)assert(host_task_address(i)==views[i]);
  mem_free(blocker);mem_free(other);host_bank_close(41);
  assert(!live&&!host_dynamic_tables&&!host_bank_active());
 }
 /* Pre-existing four-owner banks outlive the dynamic directory. */
 base=0x1000;
 assert(!host_bank_capacity(4));
 unsigned before=host_task_address(2);
 assert(!host_bank_start()&&!host_bank_grow(4));
 host_bank_close(5);
 assert(live==1&&!host_bank_active()&&before==host_task_address(2));
 assert(!host_bank_capacity(2)&&!live);
 endurance();
 return 0;
}
