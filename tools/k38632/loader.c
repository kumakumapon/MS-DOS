/* Real-mode file and XMS broker. User code never calls DOS directly. */
#include "services.h"
#ifdef K32_GUI
K32Args *gui_startup_args;
#else
K32Args loader_args K32_STATE;
#endif
extern u8 results[1024];
extern u32 xms_entry;
extern int services_start(void);
u8 loader_map[1024] K32_STATE;
u32 loader_entry K32_STATE,loader_rwbase K32_STATE,loader_rwbytes K32_STATE,loader_request K32_STATE,loader_length K32_STATE,loader_stack_top K32_STATE;
extern u32 loader_hole,loader_hole_end;
u8 loader_buffer[4096];
K32Plan loader_plan K32_STATE;
#define plan loader_plan
static int file K32_STATE=-1;
static u32 size K32_STATE;
static void put(unsigned at,u32 n){*(u32 *)(results+at)=n;}
static u32 get(unsigned at){return *(u32 *)(results+at);}
static int read_at(void *unused,u32 at,void *buffer,u32 n){
 (void)unused;u32 a=0x4200,d=at&65535,c=at>>16;
 __asm__ volatile("int $0x21; jnc 1f; movl $-1,%%eax; 1:":"+a"(a),"+d"(d):"b"(file),"c"(c):"cc","memory");
 if(a==~0u||((d&65535)<<16|(a&65535))!=at)return 0;
 a=0x3f00;
 __asm__ volatile("int $0x21; jnc 1f; movl $-1,%%eax; 1:":"+a"(a):"b"(file),"c"(n),"d"((u32)buffer):"cc","memory");
 return a!=~0u&&(a&65535)==n;
}
void loader_close(void){
 if(file<0)return;
 u32 a=0x3e00;
 __asm__ volatile("int $0x21; jnc 1f; movl $-1,%%eax; 1:":"+a"(a):"b"(file):"cc","memory");
 if(a==~0u)put(16,21);else {file=-1;put(604,0);}
}
int loader_open(void){
 char name[64];unsigned length=0;
#ifdef K32_HOST
 extern char host_command[128];unsigned n=0;while(host_command[n]&&n<127)n++;
 if(k32_arguments((u8 *)host_command,n,&loader_args))return 1;
#else
 unsigned psp=*(u16 *)(results+44);u8 tail[128];
 for(unsigned i=0;i<128;i++){
  u32 at=0x80+i;u8 value;
  __asm__ volatile("pushw %%es; movw %w1,%%es; movb %%es:(%2),%0; popw %%es":"=q"(value):"r"(psp),"r"(at):"memory");tail[i]=value;
 }
 if(k32_arguments(tail+1,tail[0],&loader_args))return 1;
#endif
 if(loader_args.budget)put(492,loader_args.budget);
 while(loader_args.arg[0][length]){name[length]=loader_args.arg[0][length];length++;}
 name[length]=0;
 const char *label=name;
#if defined(K32_HOST) && !defined(K32_GUI)
 const char *package=k32_package_name(name);
 if(package)label=package;
#endif
 for(unsigned i=0;;i++){results[704+i]=(u8)label[i];if(!label[i])break;}
 int opened=k32_app_open(name);if(opened<0)return 1;
 file=opened;put(604,1);
 u32 a;
 a=0x4202;u32 d=0;
 __asm__ volatile("int $0x21; jnc 1f; movl $-1,%%eax; 1:":"+a"(a),"+d"(d):"b"(file),"c"(0):"cc","memory");
 if(a==~0u){loader_close();return 1;}size=(d&65535)<<16|(a&65535);
 int error=k32_plan(read_at,0,size,&plan);put(576,error);put(580,size);
 if(error){loader_close();return error;}
 if(plan.abi==256&&loader_args.argc!=1){loader_close();return 1;}
 /* XMS KiB for the allocation below: the window minus the hole, plus one
  * alignment page. The hole is empty without a budget (4100 KiB). */
 u32 lo=plan.heap_limit-K32_BASE,hi=(plan.stack_base<K32_LIMIT?plan.stack_base:K32_LIMIT)-K32_BASE;
 if(!plan.heap_budget)lo=hi=0; /* with a budget hi>=lo always: the stack never sits below the heap limit */
 loader_hole=lo;loader_hole_end=hi;put(568,4100-((hi-lo)>>10));
 loader_entry=plan.entry;loader_rwbase=plan.rwbase;loader_rwbytes=plan.rwbytes;loader_stack_top=plan.stack_top;
 put(476,plan.rwbase);put(488,plan.rwbytes);put(584,plan.entry);put(588,plan.count);put(592,plan.rwbase);put(596,plan.rwbytes);
 for(unsigned i=0;i<plan.count;i++){
  K32Segment *s=&plan.segment[i];unsigned firstpage=(s->address-K32_BASE)/4096,pages=(s->memsz+4095)/4096;
  for(unsigned j=0;j<pages;j++)loader_map[firstpage+j]=(s->flags&2)?7:5;
 }
 for(u32 at=plan.stack_base;at<plan.stack_top;at+=4096)loader_map[(at-K32_BASE)/4096]=7;
 if(plan.abi>=257)loader_map[1021]=5;
 return 0;
}
static int move(u32 at,unsigned bytes){
 u32 physical;if(!loader_span(at,bytes,&physical))return 0;
 u16 ds;__asm__ volatile("movw %%ds,%0":"=r"(ds));
 struct __attribute__((packed)){u32 n;u16 from;u32 offset;u16 to;u32 target;} m={bytes,0,(u32)ds<<16|((u32)loader_buffer&65535),*(u16 *)(results+40),get(28)-get(32)+physical};
 u32 a=0x0b00,b=0,d=0,si=(u32)&m;
 __asm__ volatile("pushw %%ds; pushw %%es; lcallw *%5; popw %%es; popw %%ds":"+a"(a),"+b"(b),"+d"(d),"+S"(si):"m"(m),"m"(xms_entry):"ecx","edi","cc","memory");
 return (a&65535)==1;
}
int loader_prepare(void){
 for(unsigned i=0;i<4096;i++)loader_buffer[i]=0;
 for(u32 at=0;at<0x400000;at+=4096){
  if(at>=loader_hole&&at<loader_hole_end)continue;
  if(!move(at,4096)){loader_close();return 1;}
 }
 for(unsigned i=0;i<plan.count;i++){
  K32Segment *s=&plan.segment[i];
  for(u32 at=0;at<s->filesz;){
   unsigned n=s->filesz-at>4096?4096:s->filesz-at;
   if(!read_at(0,plan.elf_offset+s->offset+at,loader_buffer,n)){loader_close();return 2;}
   if(n&1)loader_buffer[n]=0;
   if(!move(s->address-K32_BASE+at,(n+1)&~1u)){loader_close();return 3;}at+=n;
  }
 }
 loader_close();if(get(16))return 4;return services_start();
}
int loader_write(void){
#ifdef K32_HOST
 extern int host_write(const void *,unsigned);
 loader_request=0;return host_write(loader_buffer,loader_length);
#else
 u32 a=0x4000;
 __asm__ volatile("int $0x21; jnc 1f; movl $-1,%%eax; 1:":"+a"(a):"b"(1),"c"(loader_length),"d"((u32)loader_buffer):"cc","memory");
 loader_request=0;return a==~0u?-5:(int)(a&65535);
#endif
}
