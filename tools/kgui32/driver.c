/* Dedicated desktop context. Shared CPU engine, independent DOS allocation,
 * stacks, page tables and XMS owner; neither application slot is a GUI slot. */
#include "gui.h"
#include "sdk/protocol.h"
#include "../k386/extended.h"
#include "../k38632/services.h"
#include "../window/hardware.h"
#include "../window/k386_client.h"
extern u8 results[1024];extern u32 context[19],loader_request,xms_entry,initialized;
extern K32Plan loader_plan;
extern int loader_open(void),services_dispatch(void),services_wait(void),host_acquire(void);
extern void loader_close(void),services_close(void),host_enter(void),host_drop_xms(void);
extern int gui_copy(u32,void *,unsigned,int),gui_copy_far(u32,unsigned,unsigned),gfx_font_copy(unsigned);
extern int gfx_glyph_copy(unsigned,u8 [32]);
extern void gfx_driver_release(void),gfx_cursor_overlay(u32,u32);
extern char host_command[128];
/* Parsed before loader I/O starts; no second conventional command buffer. */

volatile GuiDriverRecord gui_record={.signature={'K','G','3','2','D','R','V','1'},.version=1,.size=sizeof(GuiDriverRecord)};
static GuiInfo info;
volatile GuiPerformance gui_performance={
 .signature={'K','G','P','E','R','F','0','1'},.version=1,.size=sizeof(GuiPerformance),.hz=307200
};
static u32 startup_tick;
static unsigned us_keyboard;
static void xms_space(GuiStatus *status){
 unsigned a=0x0800,b=0,c=0,d=0;
 __asm__ volatile("pushw %%ds; pushw %%es; lcallw *%4; popw %%es; popw %%ds; cld"
                  :"+a"(a),"+b"(b),"+c"(c),"+d"(d):"m"(xms_entry):"esi","edi","cc","memory");
 /* Function 08h returns largest block in AX and total free in DX. */
 status->free_kib=(b&255)?~0u:d&65535;
 status->largest_kib=(b&255)||(a&65535)>(d&65535)?~0u:a&65535;
}
static int performance_sample(u32 pointer,unsigned bytes){
 GuiPaintSample sample;
 if(bytes!=sizeof sample)return -22;
 int e=gui_copy(pointer,&sample,sizeof sample,0);if(e)return e;
 if(sample.has_input>1||sample.elapsed>0xffffff||sample.input>0xffffff||
    !sample.pixels||sample.pixels>info.width*info.height)return -22;
 if(!gui_performance.frames)gui_performance.startup=(input_ticks()-startup_tick)&0xffffff;
 gui_performance.paint_last=sample.elapsed;
 if(sample.elapsed>gui_performance.paint_max)gui_performance.paint_max=sample.elapsed;
 gui_performance.pixels_last=sample.pixels;gui_performance.pixels_total+=sample.pixels;
 if(sample.has_input){
  gui_performance.input_last=sample.input;
  if(sample.input>gui_performance.input_max)gui_performance.input_max=sample.input;
  gui_performance.input_count++;
 }
 gui_performance.frames++;return 0;
}
/* Only input travels through the queue. Full public event records, including
 * worker snapshots, are assembled at delivery. */
typedef struct {u16 x,y,key;u8 type,buttons;u32 ticks;} QueuedInput;
enum {GUI_SCRATCH_BYTES=16*1024,GUI_QUEUE_BYTES=32*sizeof(QueuedInput)};
_Static_assert(GUI_SCRATCH_BYTES>=800*2,"one maximum RGB565 row fits");
static unsigned head,count,segment,scratch,tables,started,quit;
static u32 last_schedule,last_timer;
static unsigned expanded_here,alt_f4_down;
#include "ownership.h"
unsigned manager,session_focus;
extern int gui_video_read(u32,unsigned);
extern int gui_session(u32,unsigned),gui_snapshot(u32,unsigned),kg_clients_start(void),kg_clients_capacity(unsigned,unsigned),kg_clients_snapshot(u32,unsigned),kg_clients_event(u32,unsigned);
extern int kg_clients_surface_ack(u32,unsigned);
extern void kg_clients_close(void),kg_clients_tick(void),kg_process_tick(void);
static Mouse previous;
static u32 get(unsigned at){return *(u32 *)(results+at);}
static void put(unsigned at,u32 n){*(u32 *)(results+at)=n;}
static unsigned largest(void){unsigned a=0x4800,b=65535;__asm__ volatile("int $0x21":"+a"(a),"+b"(b)::"cc","memory");return b&65535;}
int gui_output_range(u32 at,unsigned n){extern u8 loader_map[1024];return k32_user_access(loader_map,at,n,1);}
void host_physical32(u32 at,u32 value){for(unsigned i=0;i<4;i++)mem_put(at>>4,(at&15)+i,value>>(i*8));}
int host_write(const void *p,unsigned n){(void)p;return (int)n;}
static void workers(void){
 gui_record.owned_workers=gui_record.appmask=0;
 for(unsigned id=0;id<k386_capacity();id++){
  K386Usage u;unsigned generation=0;
  if(manager&&k386_usage(id,&u)){if(kg_owned(id)&&kg_generation(id)!=u.generation)kg_claim(id,0,0);generation=u.generation;}
  unsigned counter=manager?k386_counter(id):0,state=manager?k386_word(id,0):0;
  if(id<2){gui_record.worker_generation[id]=generation;gui_record.worker_counter[id]=counter;gui_record.worker_state[id]=state;}
  else if(id<4){gui_record.reserved[id]=generation;gui_record.reserved[2+id]=counter;gui_record.reserved[4+id]=state;}
  if(id<32){gui_record.owned_workers|=(unsigned)!!kg_owned(id)<<id;gui_record.appmask|=(unsigned)(state!=0)<<id;}
 }
 gui_record.reserved[1]=k386_capacity();
 if(session_focus&&session_focus<=k386_capacity()&&!kg_owned(session_focus-1))session_focus=0;
}
/* Ordinary sessions set owned to 1. Only diagnostic launches use 2. */
enum { PROOF_OWNER=2 };
static void stop_workers(unsigned minimum){
 for(unsigned id=0;id<k386_capacity();id++)if(kg_owned(id)>=minimum){
  K386Usage u;if(k386_usage(id,&u)&&u.generation==kg_generation(id))k386_command(K386_END,id,0,0);
  kg_claim(id,0,0);
 }workers();
}
static int start_workers(void){
 kg_process_tick();
 if(!manager)return -38;
 for(unsigned id=0;id<k386_capacity();id++){unsigned s=k386_word(id,0);if(s)return -16;}
 for(unsigned id=0;id<k386_capacity();id++){
  if(k386_command(K386_CREATE,id,0,id?"COUNT32.EXE 2":"COUNT32.EXE 1")){stop_workers(1);return -12;}
  K386Usage u;if(!k386_usage(id,&u)){stop_workers(1);return -5;}
  kg_claim(id,PROOF_OWNER,u.generation);
 }workers();return 0;
}
static void enqueue(GuiEvent event){
 QueuedInput e={event.x,event.y,event.key,event.type,event.buttons,event.ticks};
 unsigned tail=GUI_SCRATCH_BYTES+((head+count-1)%32)*sizeof e;
 if(count&&e.type==GUI_MOTION&&mem_get(scratch,tail+__builtin_offsetof(QueuedInput,type))==GUI_MOTION){
  mem_copy(scratch,tail,segment,(unsigned)&e,sizeof e);return;
 }
 if(count==32){head=(head+1)%32;count--;gui_record.input_lost++;}
 mem_copy(scratch,GUI_SCRATCH_BYTES+((head+count++)%32)*sizeof e,segment,(unsigned)&e,sizeof e);
}
static unsigned physical_key(unsigned k,unsigned mods){
 if(!us_keyboard||k<32||k>126||(mods&(KG_MOD_CTRL|KG_MOD_ALT)))return k;
 static const struct {u8 scan;char jis[2],us[2];} symbols[]={
  {0x02,{'2','"'},{'2','@'}}, {0x06,{'6','&'},{'6','^'}},
  {0x07,{'7','\''},{'7','&'}}, {0x08,{'8','('},{'8','*'}},
  {0x09,{'9',')'},{'9','('}}, {0x0a,{'0','0'},{'0',')'}},
  {0x0b,{'-','='},{'-','_'}}, {0x0c,{'^','`'},{'=','+'}},
  {0x0d,{'\\','|'},{'`','~'}}, {0x1a,{'@','~'},{'[','{'}},
  {0x1b,{'[','{'},{']','}'}}, {0x26,{';','+'},{';',':'}},
  {0x27,{':','*'},{'\'','"'}}, {0x28,{']','}'},{'\\','|'}}
 };
 unsigned scan=key_scan(),shift=!!(mods&KG_MOD_SHIFT);
 for(unsigned i=0;i<sizeof symbols/sizeof *symbols;i++)
  if(scan==symbols[i].scan&&k==(unsigned)symbols[i].jis[shift])return (unsigned)symbols[i].us[shift];
 return k;
}
static void pump(void){
 for(unsigned n=0;n<16;n++){
  Mouse m=mouse_read();
  if(m.x!=previous.x||m.y!=previous.y||m.buttons!=previous.buttons)
   enqueue((GuiEvent){.type=m.buttons!=previous.buttons?GUI_BUTTON:GUI_MOTION,.x=m.x,.y=m.y,.buttons=m.buttons,.ticks=m.ticks});
  /* Byte 152 reports sampled buttons only while ready. Shutdown replaces
   * the word with the original stack guard result. */
  gui_record.reserved[0]=0x80|(m.buttons&3);
  previous=m;if(!mouse_queued())break;
 }
 volatile u8 *gesture=(volatile u8 *)&gui_record.reserved[25]+2;
 u8 wheel=gesture[1]&127;
 int delta=((wheel-gesture[0]+64)&127)-64;
 if(delta){
  gesture[0]=GUI_GESTURE_TAG|wheel;
  enqueue((GuiEvent){.type=GUI_WHEEL,.key=(u16)(short)delta,.x=previous.x,.y=previous.y,.buttons=previous.buttons,.ticks=input_ticks()});
 }
 /* PC-98 BIOS suppresses the buffered F4 character under GRPH. Read
  * the keyboard's F-key group and emit the close chord on the down edge. */
 unsigned mods=input_modifiers(),pressed=0;
 if(mods&KG_MOD_ALT){
  unsigned a=0x040c;
  __asm__ volatile("int $0x18":"+a"(a)::"ebx","ecx","edx","cc","memory");
  pressed=!!(a&0x2000); /* Make code 65h = group 0Ch, bit 5. */
 }
 if(pressed&&!alt_f4_down){
  gui_record.last_key=KEY_F1+3;
  enqueue((GuiEvent){.type=GUI_KEY,.key=KEY_F1+3,.x=previous.x,.y=previous.y,.buttons=mods,.ticks=input_ticks()});
 }
 alt_f4_down=pressed;
 for(unsigned n=0;n<16&&key_ready();n++){
  unsigned k=key_read(),m=key_modifiers();k=physical_key(k,m);gui_record.last_key=k;
  if(pressed&&k==KEY_F1+3&&(m&KG_MOD_ALT))continue;
  extern int kg_clients_close_guard(void);
  if(k==7||(k==KEY_F1+9&&!kg_clients_close_guard())||(k==27&&!session_focus))quit=1;
  else enqueue((GuiEvent){.type=GUI_KEY,.key=k,.x=previous.x,.y=previous.y,.buttons=m,.ticks=input_ticks()});
 }
}
static __attribute__((noinline)) int event(u32 pointer,unsigned bytes){
 if(bytes!=sizeof(GuiEvent)&&bytes!=sizeof(GuiEvent4))return -22;
 GuiEvent4 extended={.base={.type=GUI_TIMER,.x=previous.x,.y=previous.y,.buttons=previous.buttons,.ticks=input_ticks()}};
 GuiEvent *e=&extended.base;
 if(count){
  QueuedInput q;mem_copy(segment,(unsigned)&q,scratch,GUI_SCRATCH_BYTES+head*sizeof q,sizeof q);
  *e=(GuiEvent){.type=q.type,.x=q.x,.y=q.y,.buttons=q.buttons,.key=q.key,.ticks=q.ticks};
 }else{if(((e->ticks-last_timer)&0xffffff)<30720)return 0;e->key=input_modifiers();}
 e->sequence=gui_record.events+1;workers();
 for(unsigned id=0;id<2;id++){e->states[id]=gui_record.worker_state[id];e->counters[id]=gui_record.worker_counter[id];extended.extra_states[id]=gui_record.reserved[6+id];extended.extra_counters[id]=gui_record.reserved[4+id];}
 e->lost=gui_record.input_lost;
 int error=gui_copy(pointer,&extended,bytes,1);if(error)return error;
 if(count){head=(head+1)%32;count--;}else last_timer=e->ticks;
 gui_record.events++;return 1;
}
static __attribute__((noinline)) int present(u32 pointer,unsigned bytes){
 GuiPresent r;if(bytes!=sizeof r)return -22;
 int error=gui_copy(pointer,&r,sizeof r,0);if(error)return error;
 if(!r.width||!r.height||r.x>=info.width||r.y>=info.height||r.width>info.width-r.x||r.height>info.height-r.y||r.pitch!=r.width*info.bpp)return -22;
 u32 length=r.pitch*r.height;
 extern u8 loader_map[1024];if(!k32_user_access(loader_map,r.pixels,length,0))return -14;
 gui_record.framebuffer=r.pixels;gui_record.rect[0]=r.x;gui_record.rect[1]=r.y;gui_record.rect[2]=r.width;gui_record.rect[3]=r.height;
 gfx_target(1);unsigned rows=GUI_SCRATCH_BYTES/r.pitch;
 for(unsigned y=0;y<r.height;){
  unsigned n=r.height-y;if(n>rows)n=rows;
  /* Read full packed rows in even-sized bands. Odd indexed rows use a
   * one-row near copy so no out-of-range padding is requested from user RAM. */
  if((n*r.pitch)&1){
   u8 line[800];error=gui_copy(r.pixels+y*r.pitch,line,r.pitch,0);if(error)return error;
   gfx_write_span(r.x,r.y+y,segment,(unsigned)line,r.width);y++;
  }else{
   error=gui_copy_far(r.pixels+y*r.pitch,scratch,n*r.pitch);if(error)return error;
   for(unsigned i=0;i<n;i++)gfx_write_span(r.x,r.y+y+i,scratch,i*r.pitch,r.width);
   y+=n;
  }input_poll();
 }
 gfx_present(r.x,r.y,r.width,r.height);gui_record.presents++;return 0;
}
static unsigned reboot_requested;
static int dispatch(void){
 unsigned nr=loader_request;u32 b=context[8],c=context[10];
 if(nr<64)return services_dispatch();
 loader_request=0;int error;
 switch(nr){
 case GUI_INFO:error=c!=sizeof info?-22:gui_copy(b,&info,sizeof info,1);break;
 case GUI_EVENT:error=b||c?event(b,c):(int)count;break;
 case GUI_PRESENT:error=present(b,c);break;
 case GUI_FONT:
  error=-22;if(c==95*16&&gfx_font_copy(scratch)){
   u8 font[95*16];mem_copy(segment,(unsigned)font,scratch,0,sizeof font);error=gui_copy(b,font,sizeof font,1);
  }else if(c==sizeof(GuiGlyph)){
   GuiGlyph r;error=gui_copy(b,&r,sizeof r,0);if(error)break;
   if(r.version!=1||r.size!=sizeof r||r.columns){error=-22;break;}
   extern u8 loader_map[1024];if(!k32_user_access(loader_map,b,sizeof r,1)){error=-14;break;}
   r.columns=gfx_glyph_copy(r.code,r.bitmap);error=r.columns?gui_copy(b,&r,sizeof r,1):-22;
  }break;
 case GUI_PROOF:error=b==1?start_workers():b==2?(stop_workers(PROOF_OWNER),0):-22;break;
 case GUI_SESSION:error=gui_session(b,c);break;
 case GUI_SNAPSHOT:error=gui_snapshot(b,c);break;
 case GUI_CLIENT_VIEW:error=kg_clients_snapshot(b,c);break;
 case GUI_CLIENT_EVENT:error=kg_clients_event(b,c);break;
 case GUI_SURFACE_ACK:error=kg_clients_surface_ack(b,c);break;
 case GUI_VIDEO_READ:error=gui_video_read(b,c);break;
 case GUI_OPTIONS:{
  extern unsigned kg_ui_format;
  error=b>1||c&~31u||(c&3)==3||((c>>2)&3)==3?-22:0;
  if(!error){us_keyboard=b;mouse_speed_set(c&3);kg_ui_format=c>>2;}
  break;
 }
 case GUI_STATUS:{
  extern unsigned kg_clients_time(void),kg_clients_date(void);
  if(c!=GUI_STATUS_V1_BYTES&&c!=sizeof(GuiStatus)){error=-22;break;}
  unsigned volume=gui_record.reserved[25]&255;
  GuiStatus status={.date=kg_clients_date(),.minutes=kg_clients_time()/60,.volume=volume>=1&&volume<=101?volume-1:~0u};
  xms_space(&status);
  error=gui_copy(b,&status,c,1);break;
 }
 case GUI_NOTICE:{extern int kg_take_notice(void);error=b||c?-22:kg_take_notice();break;}
 case GUI_TICKS:error=b||c?-22:(int)input_ticks();break;
 case GUI_PERFORMANCE:error=performance_sample(b,c);break;
 case GUI_CURSOR:
  error=(b&65535)>=info.width||(b>>16)>=info.height?-22:0;
  if(!error)gfx_cursor_overlay(b,c);
  break;
 case GUI_CAPACITY:
  if(b==7&&!c){
   /* DOS 48h with an impossible size returns the largest free block. */
   error=largest()/64;
  }else error=kg_clients_capacity(b,c);
  break;
 case GUI_DISK_ACTIVITY:{
  unsigned ax=0xd39f,activity=0;
  if(b||c){error=-22;break;}
  __asm__ volatile("pushw %%es; int $0x2f; popw %%es":"+a"(ax),"+d"(activity):"b"(2):"ecx","esi","edi","cc","memory");
  error=(ax&65535)==0x39fd?(int)(activity&0x7fff7fffu):0;break;
 }
 case GUI_DESKTOP_CLOCK:{extern unsigned kg_clients_time(void);error=b||c?-22:(int)kg_clients_time();break;}
 case GUI_REBOOT:error=b||c?-22:0;if(!error)reboot_requested=1;break;
 case GUI_IMAGE_CLIP:{extern int kg_image_clip_register(u32,unsigned);error=kg_image_clip_register(b,c);break;}
 case GUI_PREFERENCES_REV:{extern unsigned kg_preferences_revision;error=b||c?-22:(int)kg_preferences_revision;break;}
 case GUI_LANGUAGE:{extern unsigned kg_language;error=b>3||c?-22:0;if(!error)kg_language=b;break;}
 default:gui_record.unknown++;return -38;
 }if(error<0)gui_record.rejected++;return error;
}
/* Retire the argument array after the CPL3 information page is built. */
static __attribute__((noinline)) int prepare_desktop(unsigned *profile){
 K32Args args;
 gui_startup_args=&args;
 if(loader_open()||!(loader_plan.features&16))return 4;
 const char *option=loader_args.arg[loader_args.argc-1];
 *profile=K386_CAPACITY_AUTO;
 if(loader_args.argc>1&&option[0]=='/'&&option[1]&&!option[2]){
  if(option[1]=='2')*profile=2;
  if(option[1]=='4')*profile=K386_CAPACITY_COMPACT4;
  if((option[1]&~32)=='N')*profile=K386_CAPACITY_DYNAMIC;
 }
 tables=mem_alloc(16384);scratch=mem_alloc(GUI_SCRATCH_BYTES+GUI_QUEUE_BYTES+GUI_INPUT_STORAGE);gui_record.tables=tables;gui_record.scratch=scratch;
 if(!tables||!scratch)return 8;
 input_far_storage(scratch+(GUI_SCRATCH_BYTES+GUI_QUEUE_BYTES)/16,segment);
 put(24,((u32)tables*16+4095)&~4095u);
 return host_acquire()?(int)get(16):0;
}
/* GUI events already refresh the worker table. Avoid scanning all slots
 * twice per quantum for a change mask only the legacy desktop consumes. */
static void schedule_peers(void){
 if(!k386_resources_available()){
  static unsigned next;
  unsigned id=next++%k386_capacity(),s=k386_word(id,0);
  if(s==K386_RUNNING||s==K386_WAITING)k386_command(K386_STEP,id,0,0);
  return;
 }
 unsigned slices=count?1:k386_capacity()>=8?4:8,focus=session_focus-1;
 if(k386_dynamic()&&focus<k386_capacity()){
  unsigned key=K386_SCHEDULE_FOCUS|(focus<<4)|slices;
  if(k386_command(K386_SCHEDULE,0,key,0)!=87)return;
 }
 k386_command(K386_SCHEDULE,0,slices,0);
}
int gui_main(void){
 for(unsigned i=0;i<16;i++)*(volatile u8 *)(0xd500+i)=0xa5;
 p_init();__asm__ volatile("movw %%ds,%w0":"=r"(segment));
 startup_tick=input_ticks();
 gui_record.owner=segment;gui_record.cookie=startup_tick|1;
 gui_record.reserved[24]=GUI_HOST_TAG;gui_record.reserved[25]=GUI_GESTURE_TAG<<16;
 mouse_absolute_flag((volatile u8 *)&gui_record.reserved[25]+1);
 gui_performance.owner=segment;gui_performance.cookie=gui_record.cookie;gui_record.runtime=(u32)segment*16+(unsigned)results;
 gui_record.largest_before=largest();gui_record.state=1;
 u16 msw;u8 mask;__asm__ volatile("smsw %0; inb $2,%1":"=r"(msw),"=a"(mask));
 if((msw&1)||!(mask&1)){gui_record.error=1;goto done;}
 unsigned a=0x4300;__asm__ volatile("int $0x2f":"+a"(a)::"ebx","ecx","edx","esi","edi","cc","memory");if((a&255)!=128){gui_record.error=2;goto done;}
 unsigned bx;u16 es;a=0x4310;__asm__ volatile("pushw %%es; int $0x2f; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=b"(bx)::"edx","esi","edi","cc","memory");xms_entry=(u32)es<<16|(bx&65535);
 a=0x6200;__asm__ volatile("int $0x21":"+a"(a),"=b"(bx)::"cc","memory");put(44,bx);put(20,(u32)segment*16);put(56,gui_record.cookie);put(492,~0u);put(504,(unsigned)results);
 unsigned n=mem_get(bx,0x80);if(n>126){gui_record.error=3;goto done;}
 for(unsigned i=0;i<n;i++)host_command[i]=mem_get(bx,0x81+i);
 host_command[n]=0;
 if(!n){const char *s="KGUI32.EXE";for(unsigned i=0;;i++){host_command[i]=s[i];if(!s[i])break;}}
 unsigned profile;
 int load=prepare_desktop(&profile);gui_startup_args=0;
 if(load){gui_record.error=load;goto cleanup;}
 manager=k386_probe();
 if(k386_capacity()==2&&(manager||profile!=K386_CAPACITY_AUTO)){
  int error=k386_capacity_request(profile);
  if(!error)expanded_here=1;
  else if(profile!=K386_CAPACITY_AUTO){gui_record.error=error;goto cleanup;}
 }
 gfx_highcolor(1);gfx_start();started=1;
 if(gfx_colors()<256){gui_record.error=11;goto cleanup;}
 info=(GuiInfo){.magic=0x3149474b,.version=1,.size=sizeof info,.width=gfx_width(),.height=gfx_height(),.bpp=gfx_colors()>256?2:1,.features=1|GUI_VIDEO_MODES|(k386_dynamic()?GUI_VARIABLE_SLOTS:0)|(k386_capacity()==4?GUI_FOUR_SLOTS:0)};info.pitch=info.width*info.bpp;
 for(unsigned i=0;i<16;i++)info.colors[i]=gfx_rgb(i);
 gui_record.width=info.width;gui_record.height=info.height;gui_record.bpp=info.bpp;gui_record.graphics=1;gui_record.ready=1;gui_performance.ready=1;
 if(kg_clients_start()){gui_record.error=12;goto cleanup;}
 previous=mouse_read();enqueue((GuiEvent){.type=GUI_MOTION,.x=previous.x,.y=previous.y,.buttons=previous.buttons,.ticks=previous.ticks});
 while(!gui_record.error&&!quit){
  gui_record.busy=1;pump();kg_clients_tick();
  /* Charge the scheduling interval after the bounded peer batch finishes.
   * Peer execution must not immediately trigger another batch and starve
   * the GUI while it is composing a window between IRQ preemptions. */
  u32 now=input_ticks();if(manager&&((now-last_schedule)&0xffffff)>=3072){schedule_peers();last_schedule=input_ticks();}
  if(get(12)==7)services_wait();
  else {host_enter();put(636,get(636)+1);gui_record.quanta++;if(!get(16)&&get(12)==2&&loader_request)context[11]=dispatch();}
  gui_record.busy=0;
  if(get(16)||get(12)==3||get(12)==4||get(12)==5)break;
 }
 if(quit){put(12,5);put(68,65);}
cleanup:
 gui_performance.ready=0;gui_record.reserved[25]=0;
 gui_record.busy=1;stop_workers(1);kg_clients_close();if(expanded_here){if(k386_capacity_request(2))gui_record.error=14;expanded_here=0;}services_close();loader_close();
 if(initialized&&tables){mem_fill(get(24)>>4,0,12288,0);put(464,1);put(948,1);}
 host_drop_xms();
 if(started){gfx_stop();gfx_driver_release();p_finish();}
 mem_free(scratch);mem_free(tables);scratch=tables=0;
 gui_record.scratch=gui_record.tables=0;gui_record.graphics=0;
 if(get(16)&&!gui_record.error)gui_record.error=get(16);
done:
 gui_record.reserved[0]=1;
 for(unsigned i=0;i<16;i++)if(*(volatile u8 *)(0xd500+i)!=0xa5){gui_record.reserved[0]=0;gui_record.error=9;}
 /* Terminal status is a publication boundary for external observers. In
  * particular, the final DOS allocation query must finish before ready is
  * cleared; otherwise a successful exit can expose largest_after == 0. */
 gui_record.largest_after=largest();
 gui_record.state=get(12)==4?4:gui_record.error?6:3;
 gui_record.completed=1;
 gui_record.ready=0;gui_record.busy=0;
 p_output(gui_record.error?"KGUI32 REFUSED/FAILED\r\n":gui_record.state==4?"KGUI32 FAULT: resources reclaimed\r\n":"KGUI32 DONE: resources reclaimed\r\n");
 if(reboot_requested&&!gui_record.error&&gui_record.state==3){
  unsigned a=0x0d00; /* Flush DOS buffers after the last transaction. */
  __asm__ volatile("int $0x21; xorb %%al,%%al; outb %%al,$0xf0":"+a"(a)::"ebx","ecx","edx","esi","edi","cc","memory");
 }
 return gui_record.error||gui_record.state==4?1:0;
}
