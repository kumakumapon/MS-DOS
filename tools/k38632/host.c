/* Real-mode PM32 resident service; each call returns after at most one quantum.
 * Task snapshots contain only private trusted state, never the execution stacks.
 */
#include "manager.h"
#include "../kgui32/sdk/protocol.h"
#include "../k386/extended.h"
#include "../window/hardware.h"
extern u8 results[1024],__task_start[],__task_end[];
extern u32 xms_entry,context[19],initialized,loader_request;
extern int loader_open(void),services_dispatch(void),services_wait(void),services_cancel(void),services_key(unsigned);
extern void services_close(void),loader_close(void),services_pause(void),services_resume(void);
extern int host_acquire(void);
extern void host_enter(void),host_drop_xms(void);
u16 host_box;
unsigned host_owner,host_key;
char host_command[128];
/* The register record lives in results. Do not reserve a second copy. */
static struct {K386View view;u32 generation;char command[128];} running_view;
_Static_assert(sizeof running_view==__builtin_offsetof(K32HostView,record),"view prefix");
extern u16 host_api_kind;
/* Keep the immutable initial task image outside the near resident segment. */
static unsigned seed;
K32HostSlot host_slots[4];
static K32HostSlot current_slot;
unsigned host_has_slot(unsigned id){
 if(id<4)return host_slots[id].state;
 if(id>=resource_slots)return 0;
 /* D393 also runs on the caller's stack (SS may differ from DS). */
 unsigned seg=host_task_address(id)>>4;
 return mem_get(seg,HOST_SLOT_OFFSET)|mem_get(seg,HOST_SLOT_OFFSET+1)<<8;
}
unsigned host_query(unsigned request){
 return request>>16==0x4b32?!!host_has_slot(request&65535):host_occupied();
}
unsigned host_active;
#define active host_active
static unsigned ds_segment,task_bytes,indos_segment,indos_offset;
#define BOX(field) __builtin_offsetof(K32HostMailbox,field)
static unsigned box_word(unsigned at){return mem_get(host_box,at)|(unsigned)mem_get(host_box,at+1)<<8;}
static void box_set(unsigned at,unsigned value){mem_put(host_box,at,value);mem_put(host_box,at+1,value>>8);}

/* Terminal parser belongs to the task, just like its syscall request. */
static unsigned terminal_state K32_STATE,terminal_parameter[2] K32_STATE,terminal_which K32_STATE;
#define csi terminal_state
#define parameter terminal_parameter
#define which terminal_which
static u32 get(unsigned n){return *(u32 *)(results+n);}
static void put(unsigned n,u32 x){*(u32 *)(results+n)=x;}
static void copy(void *to,const void *from,unsigned n){u8 *d=to;const u8 *s=from;for(unsigned i=0;i<n;i++)d[i]=s[i];}
static u32 ticks(void){u8 h,m,l,a,b;do{__asm__ volatile("inb $0x5f,%0":"=a"(h));__asm__ volatile("inb $0x5d,%0":"=a"(m));__asm__ volatile("inb $0x5c,%0":"=a"(l));__asm__ volatile("inb $0x5d,%0":"=a"(a));__asm__ volatile("inb $0x5f,%0":"=a"(b));}while(h!=b||m!=a);return (u32)h<<16|(u32)m<<8|l;}
void host_physical32(u32 at,u32 value){for(unsigned i=0;i<4;i++)mem_put(at>>4,(at&15)+i,value>>(i*8));}
/* Context storage and CR3 ownership are independent. The initial two
 * PM32 slots at 16 MiB keep their private mappings for legacy clients. */
static int shared_tables(void){return host_dynamic_tables&&current_slot.tables==host_dynamic_tables;}
static u32 table_address(unsigned segment){return ((u32)segment*16+4095)&~4095u;}
static unsigned xms_state(unsigned function,unsigned d){
 unsigned a=function;
 __asm__ volatile("pushw %%ds; pushw %%es; lcallw *%2; popw %%es; popw %%ds; cld":"+a"(a),"+d"(d):"m"(xms_entry):"ebx","ecx","esi","edi","cc","memory");
 return (a&65535)==1?(function==0x0900?d&65535:1):0;
}
static int load(unsigned id){
 active=id;
 if(!current_slot.snapshot_xms){mem_copy(ds_segment,(unsigned)__task_start,current_slot.state,0,task_bytes);return 1;}
 return host_xms_move(current_slot.state,0,0,(u32)ds_segment<<16|(unsigned)__task_start,task_bytes)&&
        (!shared_tables()||host_xms_move(current_slot.state,task_bytes,0,table_address(host_dynamic_tables)<<12,12288));
}
static int save(void){
 if(!current_slot.snapshot_xms)mem_copy(current_slot.state,0,ds_segment,(unsigned)__task_start,task_bytes);
 else if(!host_xms_move(0,(u32)ds_segment<<16|(unsigned)__task_start,current_slot.state,0,task_bytes)||
         (shared_tables()&&!host_xms_move(0,table_address(host_dynamic_tables)<<12,current_slot.state,task_bytes,12288))){
  current_slot.wait.delay=0;
  return 0;
 }
 current_slot.wait=get(12)==7?services_wake():(K32Wait){0};
 return 1;
}
static int release_slot(void){
 if(current_slot.snapshot_xms){if(!xms_state(0x0a00,current_slot.state))return 5;}
 else mem_free(current_slot.state);
 if(shared_tables())host_tables_release();else mem_free(current_slot.tables);
 current_slot.snapshot_xms=current_slot.state=current_slot.tables=0;
 return 0;
}
unsigned host_occupied(void){
 unsigned owners=0;
 /* D393 is the legacy 32-bit ownership query. */
 for(unsigned i=0;i<32;i++)if(host_has_slot(i))owners|=1u<<i;
 return owners;
}
static unsigned state(void){u32 s=get(12);if(get(16))return K386_FAULTED;if(s==3||s==5||s==6)return K386_ENDED;if(s==4)return K386_FAULTED;return s==7?K386_WAITING:K386_RUNNING;}
static void publish(unsigned id){
 typeof(running_view) *t=&running_view;K386View *v=&t->view;
 unsigned previous=v->state;
 if(v->state!=K386_STOPPED)v->state=state();
 v->exit_code=get(628);if(get(12)==5)v->exit_code=255;
 v->fault=get(16)?0x8000|get(16):get(12)==4?get(68):0;
 v->ticks=get(60);v->cr3=get(24);v->physical=get(28);v->eip=get(376);v->eflags=get(384);v->cr2=get(72);v->counter=get(468);v->keys=get(872);v->psp=host_owner;
 host_task_write(id,sizeof running_view,results,1024);if(previous!=v->state)v->flags++;
 host_task_write(id,0,t,sizeof *t);
}
static int graphics_available(void){
 unsigned a=0xd394,b=0;__asm__ volatile("int $0x2f":"+a"(a),"+b"(b)::"ecx","edx","esi","edi","cc","memory");return (a&65535)==0x394d;
}
int host_graphics(void *request,unsigned operation){
 KgPacket p={1,sizeof p,active,manager_generation(active),(unsigned)request,sizeof(KgRequest),operation,-38};
 unsigned a=0xd394,b=1,di=(unsigned)&p;
 __asm__ volatile("pushw %%es; pushw %%ds; popw %%es; int $0x2f; popw %%es":"+a"(a),"+b"(b),"+D"(di)::"ecx","edx","esi","cc","memory");
 return (a&65535)==0x394d?p.result:-38;
}
static int finish(unsigned id){
 extern K32Plan loader_plan;if(loader_plan.features&32)host_graphics(0,0);
 services_close();loader_close();
 if(get(820))return 5;
 if(initialized){mem_fill(get(24)>>4,0,12288,0);put(464,1);put(948,1);}
 host_drop_xms();
 publish(id);
 if(*(u16 *)(results+40)||*(u16 *)(results+42)||*(u16 *)(results+142)){save();return 5;}
 return release_slot();
}
static void linefeed(K386View *v){
 if(++v->row<25)return;
 for(unsigned i=0;i<1920;i++)v->screen[i]=v->screen[i+80];
 for(unsigned i=1920;i<2000;i++)v->screen[i]=' ';
 v->row=24;
}
int host_write(const void *buffer,unsigned n){
 const u8 *s=buffer;K386View *v=&running_view.view;

 for(unsigned i=0;i<n;i++){
  unsigned c=s[i];
  if(csi==1){csi=c=='['?2:0;parameter[0]=parameter[1]=which=0;continue;}
  if(csi==2){
   if(c>='0'&&c<='9'){if(parameter[which]<1000)parameter[which]=parameter[which]*10+c-'0';continue;}
   if(c==';'){which=1;continue;}
   if(c=='H'||c=='f'){v->row=parameter[0]?parameter[0]-1:0;v->column=parameter[1]?parameter[1]-1:0;if(v->row>24)v->row=24;if(v->column>79)v->column=79;}
   if(c=='J'){unsigned begin=parameter[0]==2?0:v->row*80+v->column;for(unsigned j=begin;j<2000;j++)v->screen[j]=' ';}
   csi=0;continue;
  }
  if(c==27){csi=1;continue;}
  if(c=='\r'){v->column=0;continue;}if(c=='\n'){linefeed(v);continue;}if(c==8){if(v->column)v->column--;continue;}
  if(c=='\t'){unsigned count=8-(v->column&7);for(unsigned j=0;j<count;j++){v->screen[v->row*80+v->column]=' ';if(++v->column==80){v->column=0;linefeed(v);}}continue;}
  if(c<32||c==127)continue;
  v->screen[v->row*80+v->column]=(char)c;if(++v->column==80){v->column=0;linefeed(v);}
 }
 v->flags++;return (int)n;
}
static int create(unsigned id){
 if(current_slot.state||(manager_v86_active(id)&&!manager_staging(id)))return 5;
 unsigned dynamic=host_bank_active();
 unsigned shared=dynamic&&(id>=2||k32_extended.capacity==4);
 unsigned tables=shared?host_tables_acquire():mem_alloc(16384);
 if(!tables)return 8;
 unsigned bytes=task_bytes+(shared?12288:0);
 unsigned snapshot=dynamic?xms_state(0x0900,(bytes+1023)>>10):0;
 unsigned in_xms=snapshot!=0;
 /* Private mappings can still use the original DOS snapshot path when
  * XMS handles are exhausted. Shared mappings must save all three pages. */
 if(!snapshot&&!shared)snapshot=mem_alloc(task_bytes);
 if(!snapshot){
  if(shared)host_tables_release();else mem_free(tables);
  return 8;
 }
 current_slot.state=snapshot;current_slot.tables=tables;current_slot.snapshot_xms=in_xms;
 mem_copy(ds_segment,(unsigned)__task_start,seed,0,task_bytes);active=id;
 u32 pd=table_address(tables);
 put(20,(u32)ds_segment*16);put(24,pd);put(44,host_owner);put(56,ticks()|1);put(492,~0u);put(504,(unsigned)results);
 host_command[127]=0;
 int e=loader_open();if(e){put(16,20);put(12,6);}
 else {extern K32Plan loader_plan;put(768,loader_plan.abi);if((loader_plan.features&32)&&!graphics_available())e=50;else if(host_acquire())e=get(16)==8?8:11;}
 if(e){
  services_close();loader_close();host_drop_xms();mem_copy(host_box,BOX(failure),ds_segment,(unsigned)results,1024);
  if(*(u16 *)(results+40)||get(820)){save();running_view.view.state=K386_FAULTED;publish(id);return 5;}
  return release_slot()?5:e;
 }
 typeof(running_view) *v=&running_view;for(unsigned i=0;i<sizeof *v;i++)((u8 *)v)[i]=0;
 for(unsigned i=0;i<2000;i++)v->view.screen[i]=' ';
 v->generation=++current_slot.generation;copy(v->command,host_command,128);
 if(!save()){put(16,9);finish(id);return 5;}publish(id);return 0;
}
static int operate(unsigned id,unsigned cmd){
 host_task_read(id,0,&running_view,sizeof running_view);
 K386View *v=&running_view.view;
 if(cmd==K32_HOST_CREATE)return create(id);
 if(!current_slot.state){if(cmd==K32_HOST_END){v->state=K386_ENDED;v->flags++;host_task_write(id,0,v,sizeof *v);return 0;}return 5;}
 if(!load(id))return 5;
 if(cmd==K32_HOST_END){put(12,5);put(68,67);v->state=K386_ENDED;return finish(id);}
 if(cmd==K32_HOST_STOP){if(v->state==K386_WAITING)services_pause();v->state=K386_STOPPED;v->flags++;host_task_write(id,0,v,sizeof *v);return save()?0:5;}
 if(cmd==K32_HOST_RESUME){if(v->state==K386_STOPPED){if(get(12)==7)services_resume();v->state=state();}publish(id);save();return 0;}
 if(cmd==K32_HOST_KEY){int e=services_key(host_key);if(v->state!=K386_STOPPED&&get(12)==7)services_wait();if(v->state!=K386_STOPPED&&services_cancel())return finish(id);publish(id);return save()?e:5;}
 if(cmd!=K32_HOST_STEP&&cmd!=K32_HOST_POLL)return 87;
 if(v->state==K386_STOPPED)return 0;
 if(services_cancel())return finish(id);
 if(get(12)==7)services_wait();
 else if(cmd==K32_HOST_STEP){
  host_enter();put(636,get(636)+1);
  if(!get(16)&&get(12)==2&&loader_request)context[11]=services_dispatch();
 }
 if(get(16)||get(12)==3||get(12)==4||get(12)==5)return finish(id);
 publish(id);return save()?0:5;
}
/* K32HOST serializes dispatch. Load just the active execution record. */
int host_operate(unsigned id,unsigned cmd){
 if(id>=resource_slots||!host_task_address(id))return 87;
 if(id<4)current_slot=host_slots[id];
 else host_task_read(id,HOST_SLOT_OFFSET,&current_slot,sizeof current_slot);
 /* KEY, STOP and RESUME always take the full path and refresh the hint. */
 if(cmd==K32_HOST_POLL&&host_api_kind==3&&current_slot.state&&current_slot.wait.delay&&
    host_wait_pending(current_slot.wait,ticks()))return 0;
 int result=operate(id,cmd);
 if(id<4)host_slots[id]=current_slot;
 else host_task_write(id,HOST_SLOT_OFFSET,&current_slot,sizeof current_slot);
 return result;
}
int host_install(void){
 u16 msw;u8 mask;__asm__ volatile("smsw %0; inb $2,%1":"=r"(msw),"=a"(mask));if((msw&1)||!(mask&1))return 1;
 u32 a=0x4300;__asm__ volatile("int $0x2f":"+a"(a)::"ebx","ecx","edx","esi","edi","cc","memory");if((a&255)!=128)return 1;
 u16 seg;u32 bx;a=0x4310;__asm__ volatile("pushw %%es; int $0x2f; movw %%es,%1; popw %%es":"+a"(a),"=c"(seg),"=b"(bx)::"edx","esi","edi","cc","memory");xms_entry=(u32)seg<<16|(bx&65535);
 u16 own_ds;__asm__ volatile("movw %%ds,%0":"=r"(own_ds));ds_segment=own_ds;
 a=0x6200;__asm__ volatile("int $0x21":"+a"(a),"=b"(bx)::"cc","memory");host_owner=bx&65535;
 a=0x6700;__asm__ volatile("int $0x21; jnc 1f; movl $-1,%%eax; 1:":"+a"(a):"b"(40):"cc","memory");if(a==~0u)return 1;
 a=0x3400;__asm__ volatile("pushw %%es; int $0x21; movw %%es,%1; popw %%es":"+a"(a),"=c"(seg),"=b"(bx)::"cc","memory");indos_segment=seg;indos_offset=bx&65535;
 task_bytes=(unsigned)(__task_end-__task_start);if(task_bytes>7168)return 1;
 seed=mem_alloc(task_bytes);host_box=mem_alloc(sizeof(K32HostMailbox));if(!seed||!host_box)return 1;
 mem_fill(host_box,0,sizeof(K32HostMailbox),0);
 mem_copy(host_box,0,ds_segment,(unsigned)"K32HOST1",8);
 box_set(BOX(version),1);box_set(BOX(size),sizeof(K32HostMailbox));box_set(BOX(owner),host_owner);
 u32 cookie=ticks()|1;mem_copy(host_box,BOX(cookie),ds_segment,(unsigned)&cookie,4);
 mem_copy(seed,0,ds_segment,(unsigned)__task_start,task_bytes);box_set(BOX(ready),1);manager_init(ds_segment);return 0;
}

void host_dispatch(void){
 unsigned request=host_api_kind;
 u16 msw;u8 mask;__asm__ volatile("smsw %0; inb $2,%1":"=r"(msw),"=a"(mask));
 if(k32_manager.busy||k32_extended.busy||(msw&1)||!(mask&1)||mem_get(indos_segment,indos_offset)){if(request>=2)k32_extended.error=5;else if(request)k32_manager.error=5;else box_set(BOX(error),5);return;}
 unsigned session=0;
 if(!request){session=box_word(BOX(session));if(session>=2){box_set(BOX(error),87);return;}}
 box_set(BOX(busy),1);unsigned caller,a=0x6200;__asm__ volatile("int $0x21":"+a"(a),"=b"(caller)::"cc","memory");
 a=0x5000;__asm__ volatile("int $0x21":"+a"(a):"b"(host_owner):"cc","memory");
 if(request){
  if(request==1){
   if(k32_manager.session>=2||k32_manager.command==15){k32_manager.error=87;goto restore;}
   copy((u8 *)&k32_extended+14,(u8 *)&k32_manager+14,138);
  }
  k32_manager.busy=k32_extended.busy=1;manager_dispatch(request==3);
  manager_publish();
  if(request==1){k32_manager.error=k32_extended.error;k32_manager.session=k32_extended.session;}
  k32_manager.busy=k32_extended.busy=0;
 }else{
  mem_copy(ds_segment,(unsigned)host_command,host_box,BOX(path),sizeof host_command);
  host_key=box_word(BOX(key));
  box_set(BOX(error),host_operate(session,box_word(BOX(command))));
 }
 restore:a=0x5000;__asm__ volatile("int $0x21":"+a"(a):"b"(caller):"cc","memory");box_set(BOX(busy),0);
}
