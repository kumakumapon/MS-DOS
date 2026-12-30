/* Transient graphical service. Called only in real mode; the INT 2F callback
 * never invokes DOS, BIOS, scheduling or rendering. Its stack is separate. */
#include "gui.h"
#include "client-policy.h"
#include "../window/hardware.h"
#include "../window/k386_client.h"
extern u8 loader_buffer[4096];
#include "ownership.h"

extern int gui_copy(u32,void *,unsigned,int);
extern void kg_gate(void);
extern u32 kg_old_vector;extern u16 kg_sender_segment,kg_sender_offset;
unsigned kg_language,kg_preferences_revision,kg_ui_format;
static u8 notices[8];static unsigned notice_head,notice_count;
int kg_take_notice(void){
 if(!notice_count)return 0;
 unsigned note=notices[notice_head];notice_head=(notice_head+1)%sizeof notices;notice_count--;
 return (int)note;
}
int kg_clients_command(unsigned,char *,unsigned);
int kg_image_clip_request(KgRequest *,unsigned,u32);
void kg_image_clip_drop(unsigned,u32);
int kg_clients_grow(void);
static int trim_clients(unsigned);
static unsigned process_pump(unsigned seg,unsigned off,unsigned op){
 unsigned a=0xd3a0;
 __asm__ volatile("pushw %%es; int $0x2f; popw %%es":"+a"(a):"b"(op):"ecx","edx","esi","edi","cc","memory");
 return mem_get(seg,off+40)|(unsigned)mem_get(seg,off+41)<<8;
}
/* Pump process work only after returning from K32HOST. On a growth request
 * allocate host + GUI pages together, then resume the exact queued child.
 * A failed load gives the speculative slot back before the next GUI frame. */
void kg_process_tick(void){
 unsigned a=0xd3a0,b=0,di;u16 es;
 __asm__ volatile("pushw %%es; int $0x2f; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=D"(di):"b"(b):"edx","esi","cc","memory");
 if((a&65535)!=0x3a0d)return;
 unsigned segment=es,offset=di&65535;
 unsigned start=process_pump(segment,offset,2);
 if(!start)return;
 if(mem_get(segment,offset+8)==1)start=__builtin_ctz(start)+1;
 if(start==65535){
  unsigned old=k386_capacity();
  int grown=kg_clients_grow();
  start=process_pump(segment,offset,3);
  if(!start&&grown>0)trim_clients(old);
 }
 unsigned id=start-1;
 if(id<k386_capacity()){
  K386Usage u;if(k386_usage(id,&u)){kg_claim(id,1,u.generation);kg_clients_command(id,"",1);}
 }
}

/* The request and client staging record share the loader page. Reload this
 * staging record after DOS or scheduling calls that may reenter the bridge. */
#define client (*(KgClient *)(loader_buffer+KG_CLIENT_META))
static unsigned arena,self,host_segment,installed,base_slots;
static unsigned clipboard(void){return base_slots*4096;}
/* Private final KiB of the clipboard page. First three KiB remain text,
 * file request and file reply. Upper halfword is an optional PM32 page. */
_Static_assert(K386_SLOT_LIMIT*4<=1024,"client directory");
static unsigned entry(unsigned id){
 unsigned r;mem_copy(self,(unsigned)&r,arena,clipboard()+3072+id*4,4);return r;
}
static void set_entry(unsigned id,unsigned r){
 mem_copy(arena,clipboard()+3072+id*4,self,(unsigned)&r,4);
}
/* Compact records retain the old offsets relative to a biased segment.
 * Never use that segment for offsets below 3072. */
static unsigned page(unsigned id){return (u16)entry(id);}
static void release_page(unsigned id){
 unsigned r=entry(id);mem_free((u16)r+(r>>16?192:0));set_entry(id,0);
}
static int frame_io(unsigned id,int write){
 unsigned r=entry(id);
 if(r>>16)return gui_copy((r>>16)<<12,loader_buffer,sizeof(KgRequest),write);
 if(write)mem_copy((u16)r,0,self,(unsigned)loader_buffer,sizeof(KgRequest));
 else mem_copy(self,(unsigned)loader_buffer,(u16)r,0,sizeof(KgRequest));
 return 0;
}
static unsigned edit_work;
/* Private space between the ABI request and its event state travels with
 * the owner. The request copy never overwrites the ownership check. */
typedef struct {unsigned owner;u32 generation;} Claim;
_Static_assert(sizeof(KgRequest)>=3072&&sizeof(KgRequest)+sizeof(Claim)<=KG_CLIENT_META,"owner metadata");
static Claim claim(unsigned id){
 Claim c={0};
 unsigned seg=page(id);if(seg)mem_copy(self,(unsigned)&c,seg,sizeof(KgRequest),sizeof c);
 return c;
}
unsigned kg_owned(unsigned id){return claim(id).owner;}
u32 kg_generation(unsigned id){return claim(id).generation;}
void kg_claim(unsigned id,unsigned owner,u32 generation){
 Claim c={owner,generation};
 unsigned seg=page(id);if(seg)mem_copy(seg,sizeof(KgRequest),self,(unsigned)&c,sizeof c);
}
#define META KG_CLIENT_META
_Static_assert(sizeof(KgRequest)<=META&&sizeof(KgClient)<=4096-META,"private per-slot far metadata");
static void load(unsigned id){unsigned seg=page(id);if(seg)mem_copy(self,(unsigned)&client,seg,META,sizeof client);else client=(KgClient){0};}
static void save(unsigned id){unsigned seg=page(id);if(seg)mem_copy(seg,META,self,(unsigned)&client,sizeof client);}
/* Restart commands share the existing private far page; no extra DOS block. */
int kg_clients_command(unsigned id,char *path,unsigned write){
 unsigned at=KG_CLIENT_COMMAND,segment=id<k386_capacity()?page(id):0;
 if(!segment)return -38;
 if(write){unsigned n=0;while(n<128&&path[n])n++;if(n==128)return -22;mem_fill(segment,at,128,0);mem_copy(segment,at,self,(unsigned)path,n+1);}
 else{mem_copy(self,(unsigned)path,segment,at,128);path[127]=0;if(!path[0])return -22;}
 return 0;
}

static u32 serial,seconds,last_clock,dos_date;
unsigned kg_clients_time(void){return seconds;}
unsigned kg_clients_date(void){return dos_date;}
volatile struct {
 char signature[8];u32 version,size,owner,arena,old_vector,vector,ready,requests,rejected;
 u32 generation[2],token[2],revision[2],events[2],dropped[2];
 /* Optional trailer for an explicit webnp2 text exchange. The public
  * v1 prefix is still 84 bytes. The guest never uses host-supplied pointers. */
 u32 text_tag,text_pages,text_length,file_link;
} kg_producer={.signature={'K','G','C','L','N','T','0','1'},.version=1,.size=84,.text_tag=0x3154584b,.file_link=KG_FILE_LINK};
_Static_assert(__builtin_offsetof(__typeof__(kg_producer),text_tag)==84,"KGCLNT01 prefix");
/* Keep the original 84-byte discovery record intact; metrics are additive. */
volatile struct {char signature[8];u32 version,size,owner,request_bytes,reply_bytes,status_requests,status_bytes,uploads,upload_bytes;} kg_transfer={.signature={'K','G','X','F','E','R','0','1'},.version=1,.size=sizeof kg_transfer};
static void publish(unsigned i){
 extern volatile GuiDriverRecord gui_record;
 if(i<2){kg_producer.generation[i]=client.generation;kg_producer.token[i]=client.token;kg_producer.revision[i]=client.revision;kg_producer.events[i]=client.received;kg_producer.dropped[i]=client.dropped;}
 if(i>=4)return;
 gui_record.reserved[8+i]=client.surface.handle;gui_record.reserved[12+i]=client.surface.uploaded;
 gui_record.reserved[16+i]=client.surface.pending;gui_record.reserved[20+i]=client.generation;
}

extern int gui_open_document(unsigned,u32,unsigned,const char *);
void kg_clients_tick(void){
 /* Metadata lives in far per-slot pages. Poll deferred work on the same
  * bounded 100 ms clock as DOS time, not after every preempted GUI slice. */
 u32 now=input_ticks();if(last_clock&&((now-last_clock)&0xffffff)<30720)return;last_clock=now;
 kg_process_tick();
 /* This tick is outside INT 2F: DOS/EXEC are allowed only at this boundary. */
 if(edit_work){
  edit_work=0;
 for(unsigned id=0;id<k386_capacity();id++){load(id);if(!client.edit_pending)continue;
  client.edit_pending=0;u32 generation=client.generation,token=client.token;save(id);
  int result=!token||!kg_owned(id)||kg_generation(id)!=generation?-116:gui_open_document(id,generation,client.edit_namespace,client.edit_name);
  /* DOS/EXEC can reenter the client bridge while replacing another slot. */
  load(id);if(client.generation==generation&&client.token==token){client.edit_result=result;save(id);}
 }
 }
 unsigned a=0x2c00,c=0,d=0;__asm__ volatile("int $0x21":"+a"(a),"=c"(c),"=d"(d)::"ebx","esi","edi","cc","memory");
 unsigned next=((c>>8)&255)*3600+(c&255)*60+((d>>8)&255);
 if(!dos_date||next!=seconds){
  a=0x2a00;__asm__ volatile("int $0x21":"+a"(a),"=c"(c),"=d"(d)::"ebx","esi","edi","cc","memory");
  dos_date=(c&65535u)<<16|(d&65535u);
 }
 seconds=next;
}
int kg_clients_start(void){
 kg_language=kg_preferences_revision=kg_ui_format=notice_head=notice_count=0;
 unsigned a=0xd394,b=0;__asm__ volatile("int $0x2f":"+a"(a),"+b"(b)::"ecx","edx","esi","edi","cc","memory");if((a&65535)==0x394d)return -16;
 a=0xd392;b=0;unsigned di;u16 es;
 __asm__ volatile("pushw %%es; int $0x2f; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=D"(di):"b"(b):"edx","esi","cc","memory");
 if((a&65535)!=0x392d)return 0;
 host_segment=es;__asm__ volatile("movw %%ds,%w0":"=r"(self));
 base_slots=k386_capacity();kg_producer.text_pages=base_slots;
 unsigned bytes=(base_slots+1)*4096;arena=mem_alloc(bytes);if(!arena)return -12;mem_fill(arena,0,bytes,0);
 for(unsigned id=0;id<base_slots;id++)set_entry(id,arena+id*256);
 a=0x352f;__asm__ volatile("pushw %%es; int $0x21; movw %%es,%1; popw %%es":"+a"(a),"=c"(es),"=b"(b)::"edx","esi","edi","cc","memory");kg_old_vector=(u32)es<<16|(b&65535);
 a=0x252f;__asm__ volatile("int $0x21":"+a"(a):"d"((u32)kg_gate):"ebx","ecx","esi","edi","cc","memory");installed=1;
 kg_transfer.owner=self;kg_producer.owner=self;kg_producer.arena=arena;kg_producer.old_vector=kg_old_vector;kg_producer.vector=(u32)self<<16|(unsigned)kg_gate;kg_producer.ready=1;
 kg_clients_tick();return 0;
}
static int grow_client(unsigned frame){
 if(!k386_dynamic()||!arena)return -16;
 unsigned id=k386_capacity();
 if(id==K386_SLOT_LIMIT)return -16;
 extern int gui_output_range(u32,unsigned);
 if(frame&&((frame&4095)||!gui_output_range(frame,4096)))return -14;
 unsigned bytes=frame?1024:4096,page=mem_alloc(bytes);
 if(!page)return -8;
 int e=k386_capacity_request(K386_CAPACITY_GROW);
 if(e){mem_free(page);return -e;}
 mem_fill(page,0,bytes,0);set_entry(id,frame?((frame>>12)<<16)|(page-192):page);
 return id+1;
}
int kg_clients_grow(void){return grow_client(0);}
static int trim_clients(unsigned keep){
 unsigned count=k386_capacity();
 if(keep<base_slots||keep>=count)return -22;
 int e=k386_capacity_request(K386_CAPACITY_TRIM+keep);
 if(e)return -e;
 for(unsigned i=keep;i<count;i++){
  kg_claim(i,0,0);release_page(i);
  client=(KgClient){0};publish(i);
 }
 return keep;
}
int kg_clients_capacity(unsigned op,unsigned keep){
 if(!op&&!keep)return k386_capacity();
 if(!arena||!k386_dynamic())return -16;
 if(op==3)return trim_clients(keep);
 if(op==1)return grow_client(keep);
 if(keep)return -22;
 if(op==5)return -k386_capacity_request(K386_CAPACITY_DOS+2);
 if(op<2||op>K386_DOS_LIMIT-2||(op&1))return -22;
 unsigned target=op+2;
 unsigned before=k386_capacity();
 int e=0;
 while(k386_capacity()<target)if((e=kg_clients_grow())<0)break;
 if(e>=0)e=-k386_capacity_request(target>10?K386_CAPACITY_PAIR+target:K386_CAPACITY_DOS+(op==2?0:op-3));
 if(e<0&&k386_capacity()>before)trim_clients(before);
 return e;
}
void kg_clients_close(void){
 if(!arena)return;
 kg_process_tick();
 if(installed){unsigned a=0x252f,d=kg_old_vector&65535,seg=kg_old_vector>>16;
  __asm__ volatile("pushw %%ds; movw %w1,%%ds; int $0x21; popw %%ds":"+a"(a),"+c"(seg):"d"(d):"ebx","esi","edi","cc","memory");installed=0;
 }
 for(unsigned id=base_slots;id<k386_capacity();id++)release_page(id);
 mem_free(arena);arena=0;
 kg_producer.ready=kg_producer.arena=0;
 client=(KgClient){0};
 for(unsigned i=0;i<k386_capacity();i++)publish(i);
}
void kg_dispatch(void){
 KgPacket p;unsigned id=K386_SLOT_LIMIT;kg_producer.requests++;
 if(kg_sender_segment!=host_segment||kg_sender_offset>65536-sizeof p)return;
 mem_copy(self,(unsigned)&p,kg_sender_segment,kg_sender_offset,sizeof p);
 p.result=-22;
 if(p.version!=1||p.size!=sizeof p||p.slot>=k386_capacity())goto done;
 id=p.slot;load(id);
 if(!p.operation){kg_image_clip_drop(id+1,p.generation);if(client.generation==p.generation){client.surface=client.extra_surface=(KgSurface){0};client.edit_pending=0;client.token=0;client.input_flags=0;client.revision++;client.head=client.count=0;}p.result=0;goto done;}
 if(p.operation!=1||p.bytes!=sizeof(KgRequest)||p.request>65536-sizeof(KgRequest))goto done;
 if(!kg_owned(id)||kg_generation(id)!=p.generation){p.result=-1;goto done;}
 KgRequest *r=(KgRequest *)loader_buffer;
 mem_copy(self,(unsigned)r,host_segment,p.request,KG_REQUEST_HEADER);
 unsigned input=kg_input_bytes(r);if(input>KG_REQUEST_HEADER)mem_copy(self,(unsigned)r+KG_REQUEST_HEADER,host_segment,p.request+KG_REQUEST_HEADER,input-KG_REQUEST_HEADER);
 kg_transfer.request_bytes+=input;
 extern volatile GuiDriverRecord gui_record;
 p.result=kg_policy(&client,r,p.generation,&serial,gui_record.width,gui_record.height);
 if(p.result>=0){
  r->slot=id;r->generation=p.generation;r->revision=client.revision;r->event.seconds=seconds;
  if(r->operation==KG_POLL&&(client.input_flags&KG_INPUT_LANGUAGE)){
   if(kg_language&1)r->event.control|=KG_LANGUAGE_JA;
   if(kg_language&2)r->event.control|=KG_LARGE_TEXT;
  }
  if(r->operation==KG_DATE)p.result=(int)dos_date;
  if(r->operation==KG_CLOSE)kg_image_clip_drop(id+1,p.generation);
  if(r->operation>=KG_IMAGE_COPY_BEGIN&&r->operation<=KG_RECENT_MOVE)p.result=kg_image_clip_request(r,id+1,p.generation);
  extern int kg_v2_transport(KgRequest *,unsigned,u32,int);
  if(r->operation>=KG_V2_SUBMIT||r->operation==KG_CAPABILITIES)p.result=kg_v2_transport(r,id,p.generation,p.result);
  if(r->operation==KG_UI_FORMAT)p.result=(int)kg_ui_format;
  if(r->operation==KG_NOTIFY){
   if(notice_count==sizeof notices)kg_take_notice();
   notices[(notice_head+notice_count++)%sizeof notices]=r->count;
  }
  if(r->operation==KG_PREFERENCES_CHANGED)kg_preferences_revision=(kg_preferences_revision+1)&0x7fffffffu;
  if(r->operation==KG_CLIP_SET){
   unsigned link=r->height==KG_FILE_LINK;
   mem_copy(arena,clipboard()+(link?2048:0),self,(unsigned)r->draw,r->count);
   if(!link)kg_producer.text_length=r->count;
  }
  if(r->operation==KG_CLIP_GET){
   unsigned link=r->height==KG_FILE_LINK,n=link?1024:kg_producer.text_length;
   if(n>r->count)n=r->count;
   mem_copy(self,(unsigned)r->draw,arena,clipboard()+(link?1024:0),n);p.result=n;
  }
  if(r->operation==KG_FRAME){r->width=client.width;r->height=client.height;for(unsigned i=0;i<32;i++)r->title[i]=client.title[i];}
  if(kg_surface_operation(r->operation)){
   KgSurface *s=kg_client_surface(&client,r);
   kg_surface_set(r,0,s->handle);kg_surface_set(r,4,r->operation==KG_SURFACE_UPLOAD?r->height:0);kg_surface_set(r,8,s->width);kg_surface_set(r,12,s->height);kg_surface_set(r,16,s==&client.extra_surface);
  }
  if(r->operation==KG_EDIT_DOCUMENT)edit_work=1;
  if(r->operation==KG_FRAME||kg_surface_operation(r->operation)){
   if(frame_io(id,1)){load(id);p.result=-5;goto done;}
   client.has_frame=1;
  }
  if(p.result>=0){unsigned output=kg_reply_bytes(r->operation);mem_copy(host_segment,p.request,self,(unsigned)r,output);kg_transfer.reply_bytes+=output;}
 }
 if(r->operation==KG_SURFACE_STATUS){kg_transfer.status_requests++;kg_transfer.status_bytes+=input+(p.result>=0?kg_reply_bytes(r->operation):0);}
 if(r->operation==KG_SURFACE_UPLOAD){kg_transfer.uploads++;kg_transfer.upload_bytes+=input+(p.result>=0?kg_reply_bytes(r->operation):0);}
done:
 if(id<k386_capacity()){save(id);publish(id);}
 if(p.result<0)kg_producer.rejected++;
 mem_copy(kg_sender_segment,kg_sender_offset,self,(unsigned)&p,sizeof p);
}
/* Keep the v2 prefix off the large real-mode dispatch frame. */
__attribute__((noinline)) int kg_clients_snapshot(u32 pointer,unsigned bytes){
 if(bytes!=sizeof(KgRequest))return -22;
 KgViewKey key;int e=gui_copy(pointer,&key,sizeof key,0);if(e)return e;
 if((key.version!=1&&key.version!=2)||key.size!=bytes||key.slot>=k386_capacity())return -22;
 unsigned id=key.slot;load(id);KgClient *c=&client;KgRequest *r=(KgRequest *)loader_buffer;
 Claim owner=claim(id);
 u32 token=owner.owner&&owner.generation==c->generation?c->token:0;
 int reused=kg_view_reuse(c,&key,token);if(reused)return reused;
 if(token&&c->has_frame){if(frame_io(id,0))return -5;}
 else {*r=(KgRequest){0};}
 r->version=1;r->size=sizeof *r;r->slot=id;r->generation=c->generation;r->token=token;
 r->revision=c->revision;r->width=c->width;r->height=c->height;r->event.control=c->input_flags;r->event.key=c->cancelled;r->event.x=r->token?c->ime:0;
 if(kg_surface_operation(r->operation)){
  KgSurface *s=kg_surface_word(r,16)?&c->extra_surface:&c->surface;
  if(s->pending)r->revision=s->pending;
  else {r->operation=0;r->count=0;}
 }else for(unsigned i=0;i<32;i++)r->title[i]=c->title[i];
 return gui_copy(pointer,r,sizeof *r,1);
}
int kg_clients_event(u32 pointer,unsigned bytes){
 if(bytes!=sizeof(KgRequest))return -22;
 KgRequest *r=(KgRequest *)loader_buffer;int e=gui_copy(pointer,r,sizeof *r,0);if(e)return e;
 if(r->version!=1||r->size!=sizeof *r||r->slot>=k386_capacity())return -22;
 unsigned id=r->slot;load(id);KgClient *c=&client;
 if(!kg_owned(id)||kg_generation(id)!=r->generation)return -1;
 if(c->generation!=r->generation||!c->token||c->token!=r->token)return -116;
 KgEvent v=r->event;
 if(v.type<KG_KEY||v.type>KG_CONTEXT)return -22;
 if(v.type>=KG_WHEEL&&!(c->input_flags&KG_INPUT_GESTURES))return -22;
 if(v.type==KG_KEY&&(v.control&~7u))return -22;
 if(v.type==KG_RESIZE&&(v.width<1||v.width>784||v.height<1||v.height>456))return -22;
 if((v.type==KG_POINTER||v.type==KG_MOUSE)&&(v.x < -800||v.x>800||v.y < -600||v.y>600||v.key>7))return -22;
 v.seconds=r->count;kg_enqueue(c,&v);save(id);publish(id);return 0;
}

int kg_clients_close_guard(void){for(unsigned i=0;i<k386_capacity();i++){load(i);if(client.token&&(client.input_flags&KG_INPUT_CLOSE))return 1;}return 0;}

int kg_clients_surface_ack(u32 pointer,unsigned bytes){
 GuiSurfaceAck r;if(bytes!=sizeof r)return -22;
 int e=gui_copy(pointer,&r,sizeof r,0);if(e)return e;
 if(r.version!=1||r.size!=sizeof r||r.slot>=k386_capacity())return -22;
 unsigned id=r.slot;load(id);KgClient *c=&client;
 if(!kg_owned(id)||kg_generation(id)!=r.generation)return -1;
 if(!c->token||c->token!=r.token||c->generation!=r.generation)return -116;
 /* The trusted desktop acknowledges only an accepted complete transport. */
 KgRequest *stored=(KgRequest *)loader_buffer;if(frame_io(id,0))return -5;
 KgSurface *s=kg_surface_word(stored,16)?&c->extra_surface:&c->surface;
 if(!s->pending||s->pending!=r.revision)return -116;
 e=kg_surface_ack(s,r.revision,stored->operation);if(e)return e;
 save(id);publish(id);return 0;
}
