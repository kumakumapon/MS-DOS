/* Exercise the real segment index against DOS paragraph-aligned mock RAM. */
#include <assert.h>
#include <string.h>
#include "host.h"
#include "../k386/resources.h"
#include "../window/hardware.h"

static u8 ram[640*1024];
static unsigned sizes[0xA000],next,live,fail;
K32HostSlot host_slots[4];
u16 host_box;

unsigned mem_alloc(u32 bytes){
 if(fail)return 0;
 unsigned seg=next;
 next+=(bytes+15)/16;
 assert(next<0xA000&&!sizes[seg]);
 sizes[seg]=bytes;
 live++;
 return seg;
}
void mem_free(unsigned seg){
 assert(seg&&sizes[seg]);
 sizes[seg]=0;
 live--;
}
u8 mem_get(unsigned seg,u32 at){return ram[seg*16+at];}
void mem_put(unsigned seg,u32 at,u8 v){ram[seg*16+at]=v;}
void mem_fill(unsigned seg,u32 at,u32 len,u8 v){memset(ram+seg*16+at,v,len);}

int main(void){
 for(unsigned alignment=0;alignment<256;alignment++){
  next=0x1000+alignment;
  assert(!host_bank_start());
  unsigned aligned=(host_dynamic_tables*16+4095)&~4095u;
  /* Installing and restoring any page tables must preserve all IDs. */
  unsigned views[48];
  for(unsigned i=2;i<48;i++){
   assert(!host_bank_grow(i));
   views[i]=host_task_address(i);
   assert(views[i]&&sizes[views[i]/16]>=HOST_PAIR_OFFSET+(i%2?0:24));
  }
  fail=1;assert(host_bank_grow(48)==8);fail=0;
  memset(ram+aligned,0xa5,12288);
  assert(!host_task_address(48));
  for(unsigned i=2;i<48;i++)assert(host_task_address(i)==views[i]);
  host_bank_trim(40,48);
  assert(!host_task_address(40)&&host_task_address(39)==views[39]);
  assert(!host_bank_grow(40)&&host_task_address(40)!=views[40]);
  for(unsigned i=0;i<12288;i++)assert(ram[aligned+i]==0xa5);
  host_bank_close(41);
  assert(!live&&!host_dynamic_tables);
 }
 /* Pre-existing four-owner banks outlive the dynamic directory. */
 next=0x1000;
 assert(!host_bank_capacity(4));
 unsigned before=host_task_address(2);
 assert(!host_bank_start()&&!host_bank_grow(4));
 host_bank_close(5);
 assert(live==1&&before==host_task_address(2));
 assert(!host_bank_capacity(2)&&!live);
 return 0;
}
