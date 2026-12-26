#define K386_MONITOR
#include "runtime.h"
#include "resources.h"
#include "xmem.h"
#include "bank.h"
#include "extended.h"
#include "../window/hardware.h"
extern void api_dispatch(void);
extern int api_available(void),api_capacity(unsigned);
extern unsigned api_slot_bias;
K386Extended k386_extended __attribute__((aligned(4)))={.signature={'K','3','8','6','E','X','T','1'},.version=1,.size=sizeof(K386Extended),.capacity=2};
typedef struct {
 K386View view[2];K386Session session[2];K386Runtime runtime[2];k32 pd[2];
 K386Usage usage[2];k32 counts[2];K386Call calls[2][16];K386Frame frame[2];k8 memory[2][512];
 k16 pending[2];KXBlock blocks[2][KX_BLOCKS];
 k16 previous;
} Bank;
/* The first three descriptors also publish the legacy D38B addresses. */
#define BANK_SPANS(X) \
 X(view,k386_mailbox.view) X(usage,k386_resources.usage) X(frame,k386_diagnostics.frame) \
 X(session,sessions) X(runtime,runtime) X(pd,page_directory) \
 X(counts,k386_diagnostics.count) X(calls,k386_diagnostics.calls) \
 X(memory,k386_diagnostics.memory) X(pending,k386_xmem.pending) X(blocks,k386_xmem.blocks)
#define CHECK_SPAN(field,local) \
 _Static_assert(sizeof(local)==sizeof(((Bank *)0)->field)&&sizeof(local)>0&&sizeof(local)%4==0, \
                "bank exchange needs matching, whole dwords for " #field);
BANK_SPANS(CHECK_SPAN)
#define SPAN(field,local) {local,__builtin_offsetof(Bank,field),sizeof(local)},
static const KBankSpan spans[] __attribute__((aligned(4)))={BANK_SPANS(SPAN)};
#undef SPAN
#undef CHECK_SPAN
#undef BANK_SPANS
/* Each pair owns its link to the preceding pair, outside the exchanged spans.
 * The chain head is the only resident link. */
static unsigned directories,count=2,last;
static unsigned previous(unsigned segment){
 k16 value;
 __asm__ volatile("pushw %%es; movw %w1,%%es; movw %%es:%c2,%0; popw %%es"
     :"=r"(value):"r"(segment),"i"(__builtin_offsetof(Bank,previous)):"memory");
 return value;
}
static void link_pair(unsigned segment){
 __asm__ volatile("pushw %%es; movw %w0,%%es; movw %w1,%%es:%c2; popw %%es"
     ::"r"(segment),"r"(last),"i"(__builtin_offsetof(Bank,previous)):"memory");
 last=segment;
}
static void exchange(unsigned segment){kbank_exchange(segment,spans,sizeof spans/sizeof spans[0]);}
static void publish(unsigned cold){
 k32 *fields[]={k386_extended.view,k386_extended.usage,k386_extended.frame};
 for(unsigned i=0;i<3;i++){
  k32 *p=fields[i],size=spans[i].bytes/2;
  p[0]=monitor_base+(unsigned)spans[i].local;
  p[1]=p[0]+size;
  p[2]=cold?cold*16+spans[i].offset:0;
  p[3]=cold?p[2]+size:0;
 }
}
int k386_bank_capacity(unsigned n){
 if(n==count){if(n==2)publish(0);return 0;}
 if(n==count+2&&n<=K386_DOS_LIMIT){
  unsigned a=mem_alloc(sizeof(Bank));
  if(!a)return 8;
  /* The extension page directories are shared by every extra pair. */
  if(!directories)directories=mem_alloc(12288);
  if(!directories){mem_free(a);return 8;}
  mem_fill(a,0,sizeof(Bank),0);
  exchange(a);
  k32 pd=((k32)directories*16+4095)&~4095u;
  for(unsigned i=0;i<2;i++){page_directory[i]=pd+i*4096;k386_resources.usage[i].priority=K386_NORMAL;for(unsigned j=0;j<2000;j++)k386_mailbox.view[i].screen[j]=' ';}
  exchange(a);
  link_pair(a);count=n;
  if(n==4){k386_extended.capacity=4;publish(a);}
  return 0;
 }
 if(count<4||n!=count-2)return 87;
 exchange(last);int busy=0;
 for(unsigned i=0;i<2;i++){unsigned blocks;if(runtime[i].backing.handle||xmem_used(i,0,&blocks))busy=1;}
 exchange(last);if(busy)return 5;
 count=n;unsigned old=last;last=previous(old);mem_free(old);
 if(n==2){mem_free(directories);directories=0;k386_extended.capacity=2;publish(0);}
 return 0;
}
void api_dispatch_extended(void){
 if(k386_extended.busy||!api_available()){k386_mailbox.error=5;return;}
 k386_extended.busy=1;
 unsigned id=k386_mailbox.session;
 if(k386_mailbox.command==K386_CAPACITY){k386_mailbox.error=api_capacity(k386_mailbox.key);
  /* Return private pair addresses without changing the D38B v1 layout. */
  if(count>4&&!k386_mailbox.error){
   unsigned base=last*16;
   k32 *p=(k32 *)k386_mailbox.path;
   for(unsigned i=0;i<3;i++){
    p[2*i]=base+spans[i].offset;
    p[2*i+1]=p[2*i]+spans[i].bytes/2;
   }
  }
  goto done;}
 if(id>=count){k386_mailbox.error=87;goto done;}
 if(id<2){api_dispatch();goto done;}
 unsigned bank=last;
 for(unsigned end=count-2;end>id;end-=2)bank=previous(bank);
 k386_mailbox.reserved=1;exchange(bank);api_slot_bias=id&~1u;k386_mailbox.session=id&1;
 api_dispatch();
 if(k386_mailbox.command==K386_TEXT&&!k386_mailbox.error)((K386TextChunk *)transfer)->slot=id;
 exchange(bank);api_slot_bias=0;k386_mailbox.session=id;k386_mailbox.reserved=0;
 done:k386_extended.busy=0;
}
_Static_assert(sizeof(Bank)<16384,"bounded V86 bank control");
