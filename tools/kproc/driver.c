/* INT 2F queues only; DOS launch/stop runs on an explicit outside-host pump. */
#include "process.h"
#include "../k38632/manager.h"
#include "../k386/extended.h"
#include "../window/hardware.h"
extern unsigned short kp_sender_segment,kp_sender_offset,kp_api_kind;
extern unsigned kp_old_vector;extern void kp_api(void);
static unsigned self,host_segment,host_offset,indos_segment,indos_offset;
/* K32HOST has already suspended user execution before this callback.
 * XMS moves use even, fixed-size records and never call DOS. Handles
 * belong only to this broker, independently of any one PM32 slot. */
static unsigned xms_entry;
static unsigned xms(unsigned function,unsigned d){
 unsigned a=function;
 __asm__ volatile("pushw %%ds; pushw %%es; lcallw *%2; popw %%es; popw %%ds; cld":"+a"(a),"+d"(d):"m"(xms_entry):"ebx","ecx","esi","edi","cc","memory");
 return (a&65535)==1?(function==0x0900?d&65535:1):0;
}
unsigned kp_alloc(unsigned kib){return xms(0x900,kib);}
int kp_free(unsigned handle){return xms(0xa00,handle);}
int kp_transfer(unsigned handle,unsigned offset,void *data,unsigned bytes,int write){
 unsigned local=(self<<16)|(unsigned)data;
 struct __attribute__((packed)){unsigned n;unsigned short from;unsigned at;unsigned short to;unsigned dest;} move=
  {bytes,write?0:handle,write?local:offset,write?handle:0,write?offset:local};
 unsigned a=0xb00,si=(unsigned)&move;
 __asm__ volatile("pushw %%ds; pushw %%es; lcallw *%3; popw %%es; popw %%ds; cld":"+a"(a),"+S"(si):"m"(move),"m"(xms_entry):"ebx","ecx","edx","edi","cc","memory");
 return (a&65535)==1;
}
static KpState model;
volatile struct {
 char signature[8];unsigned short version,size,ready,busy;
 unsigned owner,manager,calls,rejected,stack_ok,state,started,launches;
} kp_record={.signature={'K','3','2','P','R','O','C','3'},.version=3,.size=sizeof kp_record};
static unsigned read16(unsigned address){return mem_get(address>>4,address&15)|(unsigned)mem_get(address>>4,(address&15)+1)<<8;}
static unsigned read32(unsigned address){return read16(address)|read16(address+2)<<16;}
static unsigned host_at(unsigned offset){return host_segment*16+host_offset+offset;}
/* Read the live directory on each serialized dispatch. The desktop may
 * have relocated it, grown the mixed bank, or returned its tail to DOS. */
static unsigned mixed,capacity,entries;
static void map_slots(void){
 mixed=capacity=read16(host_at(__builtin_offsetof(K32Manager4,capacity)));entries=0;
 unsigned off=read16(host_at(__builtin_offsetof(K32Manager4,directory)));
 if(!off)return;
 unsigned dir=host_segment*16+off;
 capacity=read16(dir+__builtin_offsetof(K386Directory,capacity));
 entries=read32(dir+__builtin_offsetof(K386Directory,entries));
}
static unsigned view_at(unsigned slot){
 return read32(entries?entries+slot*sizeof(K386SlotRef):host_at(__builtin_offsetof(K32Manager4,view)+slot*4));
}
#define RECORD_OFFSET __builtin_offsetof(K32HostView,record)
static int inspect(void *unused,unsigned slot,KpIdentity *id){
 (void)unused;if(slot>=capacity)return 0;
 unsigned generation;
 if(slot<mixed){
  if(read16(host_at(__builtin_offsetof(K32Manager4,kind)+slot*2))!=K32_PM32)return 0;
  generation=read32(host_at(__builtin_offsetof(K32Manager4,generation)+slot*4));
 }else{
  unsigned usage=read32(entries+slot*sizeof(K386SlotRef)+__builtin_offsetof(K386SlotRef,usage));
  if(!usage||read16(usage+__builtin_offsetof(K386Usage,reserved)))return 0;
  generation=read32(usage);
 }
 unsigned view=view_at(slot),record=view+RECORD_OFFSET;
 if(!view)return 0;
 unsigned state=read16(view),fault=read16(view+4),cancelled=read32(record+12)==5;
 unsigned held=read16(record+40)||read32(record+820)||read16(record+142);
 *id=(KpIdentity){slot,generation,read32(record+28),read32(record+56),state==K386_RUNNING||state==K386_WAITING||state==K386_STOPPED?KP_RUNNING:held?KP_RECLAIMING:state==K386_FAULTED?KP_FAULTED:cancelled?KP_DONE:0,fault?128+(fault&255):cancelled?130:read16(view+2),fault};return 1;
}
static int command(unsigned operation,unsigned slot,const char *path){
 struct {char signature[8];unsigned short version,size,ready,error,command,session,key,busy;char path[128];} previous;
 mem_copy(self,(unsigned)&previous,host_segment,host_offset,sizeof previous);
 typeof(previous) *scratch=&previous;scratch->command=operation;scratch->session=slot;scratch->key=0;
 if(path)for(unsigned i=0;i<128;i++){scratch->path[i]=path[i];if(!path[i])break;}
 /* Only the common command prefix is written; producer pointers stay private. */
 unsigned char old[152];mem_copy(self,(unsigned)old,host_segment,host_offset,sizeof old);
 mem_copy(host_segment,host_offset,self,(unsigned)&previous,sizeof previous);
 unsigned a=entries?0xd39d:0xd392,b=1;__asm__ volatile("pushw %%es; int $0x2f; popw %%es":"+a"(a):"b"(b):"ecx","edx","esi","edi","cc","memory");
 int result=-(int)read16(host_at(__builtin_offsetof(K32Manager4,error)));
 mem_copy(host_segment,host_offset,self,(unsigned)old,sizeof old);return result;
}
static int cancel(void *unused,unsigned slot){(void)unused;return command(K386_END,slot,0);}
static int launch(void *unused,const char *path,unsigned streams,KpIdentity *id){
 (void)unused;
 for(unsigned slot=0;slot<capacity;slot++){
  unsigned state=read16(view_at(slot));
  /* A faulted root is still owned by its desktop recovery window.
   * The pump retires faulted children only after full resource closure. */
  if(state!=K386_ENDED)continue;
  int e=command(K386_CREATE,slot,path);if(e)return e;
  if(!inspect(0,slot,id)||id->state!=KP_RUNNING){command(K386_END,slot,0);return -8;}
  unsigned record=view_at(slot)+RECORD_OFFSET;if((streams&3)&&!(read32(record+772)&K32_FEATURE_PROCESS)){command(K386_END,slot,0);return -38;}
  kp_record.started=slot+1;kp_record.launches++;return 0;
 }
 if(entries&&(streams&KP_EXPAND)&&kp_api_kind==2){
  kp_record.started=65535;return KP_NEED_SLOT;
 }
 return kp_api_kind==3?-8:-11;
}
static int safe(void){
 unsigned short msw;__asm__ volatile("smsw %0":"=r"(msw));if((msw&1)||mem_get(indos_segment,indos_offset))return 0;
 for(unsigned i=0;i<16;i++)if(mem_get(self,0x4000+i)!=0xa5)kp_record.stack_ok=0;
 return kp_record.stack_ok;
}
void kp_dispatch(void){
 kp_record.calls++;
 /* Read-only real-mode view for task management. This is not a CPL3
  * syscall and accepts no operation, command or request from the consumer. */
 if(kp_api_kind==4){
  if(!safe()||kp_sender_offset>65536-sizeof(KpStatus))return;
  KpStatus status;
  mem_copy(self,(unsigned)&status,kp_sender_segment,kp_sender_offset,sizeof status);
  if(status.slot>=K386_SLOT_LIMIT)return;
  kp_status(&model,&status);
  mem_copy(kp_sender_segment,kp_sender_offset,self,(unsigned)&status,sizeof status);
  return;
 }
 map_slots();
 if(kp_api_kind>=2){
  kp_record.started=0;
  if(!safe()||read16(host_at(__builtin_offsetof(K32Manager4,busy))))return;
  KpHost host={0,launch,inspect,cancel};kp_record.busy=1;kp_pump(&model,&host);kp_record.busy=0;return;
 }
 if(kp_sender_segment!=host_segment||kp_sender_offset>65536-sizeof(K32IoPacket))return;
 K32IoPacket p;mem_copy(self,(unsigned)&p,host_segment,kp_sender_offset,sizeof p);p.result=-22;
 if(!safe()||p.version!=1||p.size!=sizeof p||p.operation!=1||p.request>65536-sizeof(K32Io)||p.buffer>65536-256)goto done;
 /* Only the host supplies the caller slot. Match both physical identity
  * and execution epoch, including positions beyond the legacy prefix. */
 KpIdentity caller={0};unsigned slot=p.handles;
 if(slot>=capacity||!inspect(0,slot,&caller)||caller.state!=KP_RUNNING||caller.physical!=p.owner||caller.epoch!=p.epoch){p.result=-116;goto done;}
 int owner=kp_attach(&model,&caller);if(owner<0){p.result=owner;goto done;}
 K32Io r;unsigned char data[256];mem_copy(self,(unsigned)&r,host_segment,p.request,sizeof r);
 if(r.bytes>sizeof data){p.result=-22;goto done;}
 if(r.operation==KP_SPAWN||r.operation==KP_SEND||r.operation==KP_WRITE)mem_copy(self,(unsigned)data,host_segment,p.buffer,r.bytes);
 kp_record.busy=1;p.result=kp_request(&model,(unsigned)owner,&r,data);kp_record.busy=0;
 if(p.result>0&&(r.operation==KP_READ||r.operation==KP_RECEIVE))mem_copy(host_segment,p.buffer,self,(unsigned)data,(unsigned)p.result);
 mem_copy(host_segment,p.request,self,(unsigned)&r,sizeof r);
 done:if(p.result<0&&p.result!=-11)kp_record.rejected++;mem_copy(host_segment,kp_sender_offset,self,(unsigned)&p,sizeof p);
}
int kp_install(void){
 unsigned a=0xd3a0,b=0,di;unsigned short es;
 __asm__ volatile("pushw %%es; int $0x2f; popw %%es":"+a"(a):"b"(b):"ecx","edx","esi","edi","cc","memory");if((a&65535)==0x3a0d)return 2;
 a=0xd392;__asm__ volatile("pushw %%es; int $0x2f; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=D"(di):"b"(b):"edx","esi","cc","memory");if((a&65535)!=0x392d)return 0;
 host_segment=es;host_offset=di&65535;if(read16(host_at(8))!=2||read16(host_at(10))!=sizeof(K32Manager4))return 0;
 __asm__ volatile("movw %%ds,%w0":"=r"(self));
 a=0x4300;__asm__ volatile("int $0x2f":"+a"(a)::"ebx","ecx","edx","esi","edi","cc","memory");if((a&255)!=128)return 0;
 a=0x4310;__asm__ volatile("pushw %%es; int $0x2f; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=b"(b)::"edx","esi","edi","cc","memory");xms_entry=(unsigned)es<<16|(b&65535);
 a=0x3400;__asm__ volatile("pushw %%es; int $0x21; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=b"(b)::"edx","esi","edi","cc","memory");indos_segment=es;indos_offset=b&65535;
 a=0x352f;__asm__ volatile("pushw %%es; int $0x21; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=b"(b)::"edx","esi","edi","cc","memory");kp_old_vector=(unsigned)es<<16|(b&65535);
 a=0x252f;__asm__ volatile("int $0x21":"+a"(a):"d"((unsigned)kp_api):"ebx","ecx","esi","edi","cc","memory");
 for(unsigned i=0;i<16;i++)mem_put(self,0x4000+i,0xa5);
 kp_record.owner=self;kp_record.manager=host_at(0);kp_record.state=self*16+(unsigned)&model;kp_record.ready=kp_record.stack_ok=1;return 1;
}
