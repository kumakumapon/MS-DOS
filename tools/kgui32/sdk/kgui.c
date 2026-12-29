#include "kgui.h"
#include "text.h"
#include "i18n.h"
#include "menu.h"
#include "../../desktop-style.h"
static KmMenu menu;static unsigned input_flags;
static KmHandler handler;
void kg_menu(const KmItem *items,unsigned count){
 handler=0;
 menu=(KmMenu){.items=items,.count=count<=KM_MAX?count:0,.enabled=1};
}
void kg_menu_install(const KmSection *sections,KmHandler fn){
 if(!sections)return;
 for(unsigned i=0;i<2;i++){
  if(!sections[i].title||!sections[i].count||sections[i].first>=menu.count||
     sections[i].count>menu.count-sections[i].first)return;
 }
 handler=fn;
 menu.bar=sections;
}
void kg_menu_enable(unsigned enabled){menu.enabled=enabled;}
void kg_menu_state(unsigned enabled,unsigned checked){menu.disabled=~enabled;menu.checked=checked;}
void kg_menu_labels(const KuPair *labels,unsigned count){menu.labels=labels;menu.label_count=count;}
unsigned ku_language;static unsigned language_dirty,large_text;
static KgRequest request;static unsigned reported_ime,token,width,height,surface_handle[2],surface_width[2],surface_height[2];
static unsigned ticket,event_window,window_events,draw_v2,draw_window,draw_width,draw_height;
static unsigned frame_bytes,frame_count;
static int frame_error;
static u8 *frame;
static void copy(char *to,const char *from,unsigned n){unsigned i=0;while(from[i]){unsigned k=kt_unit(from+i,from[i+1]?2:1);if(!k)k=1;if(k>=n-i)break;for(unsigned j=0;j<k;j++)to[i+j]=from[i+j];i+=k;}to[i]=0;}
static int call(unsigned op){request.version=1;request.size=sizeof request;request.operation=op;request.token=token;return k32_call(13,(u32)&request,sizeof request);}
int kg_open(const char *title,unsigned w,unsigned h){
 if(!(k32_query()&KG_FEATURE))return -38;
 request=(KgRequest){.width=w,.height=h};copy(request.title,title,sizeof request.title);
 int e=call(KG_OPEN);if(e<0)return e;token=e;reported_ime=draw_v2=event_window=window_events=0;width=request.width;height=request.height;surface_handle[0]=surface_handle[1]=0;kg_subscribe(0);return e;
}

static int v2_request(unsigned op,unsigned window,unsigned value,const void *data,unsigned bytes){
 KgV2Header header={op,window,value};
 kg_transport_copy(request.draw,&header,sizeof header);
 if(bytes)kg_transport_copy((u8 *)request.draw+sizeof header,data,bytes);
 if(!++ticket)ticket++;
 request.width=ticket;request.count=sizeof header+bytes;
 int e=call(KG_V2_SUBMIT);if(e<0)return e;window_events=1;
 for(unsigned i=0;i<256;i++){
  e=call(KG_V2_RESULT);
  if(e!=-11)return e<0?e:(int)request.height;
  k32_wait(K32_WAIT_TIME,16);
 }
 return -110;
}

int kg_window_create(const KgWindowSpec *spec){return v2_request(KG_WINDOW_CREATE,0,0,spec,sizeof *spec);}
int kg_window_set(unsigned window,const KgWindowSpec *spec){return v2_request(KG_WINDOW_SET,window,0,spec,sizeof *spec);}
int kg_window_destroy(unsigned window){return v2_request(KG_WINDOW_DESTROY,window,0,0,0);}
unsigned kg_event_window(void){return event_window;}
int kg_frame_target(unsigned window,unsigned w,unsigned h){
 if(!frame){frame=k32_alloc(KG_V2_FRAME_BYTES);if(!frame)return -12;}
 draw_v2=1;draw_window=window;draw_width=w?w:width;draw_height=h?h:height;
 return 0;
}
void kg_frame_default(void){draw_v2=0;}
void kg_begin(void){
 request.count=frame_bytes=frame_count=0;frame_error=0;
 request.width=width;request.height=height;
}
static int emit(const KgDraw *d){
 if(!draw_v2){
  if(request.count==KG_COMMANDS)return -28;
  request.draw[request.count++]=*d;return 0;
 }
 unsigned op=d->op,bytes=sizeof(KgDrawRecord),payload=0;
 if(op==KG_CLIP_RESET)bytes=4;
 if(op==KG_TEXT||op==KG_TEXT_DOUBLE||op==KG_BUTTON)payload=(k32_len(d->text)+4)&~3u;
 if(op==KG_BITMAP_SCALE)payload=12;
 if(d->x < -32768||d->x>32767||d->y < -32768||d->y>32767||
    d->w < -32768||d->w>32767||d->h < -32768||d->h>32767)return frame_error=-22;
 if(frame_count==KG_V2_COMMANDS||bytes+payload>KG_V2_FRAME_BYTES-frame_bytes)return frame_error=-28;
 KgDrawRecord r={op,bytes+payload,d->x,d->y,d->w,d->h,d->color,d->id};
 kg_transport_copy(frame+frame_bytes,&r,bytes);
 if(payload)kg_transport_copy(frame+frame_bytes+bytes,d->text,payload);
 frame_bytes+=bytes+payload;frame_count++;return 0;
}
int kg_rect(int x,int y,int w,int h,u32 c){return emit(&(KgDraw){.op=KG_RECT,.x=x,.y=y,.w=w,.h=h,.color=c});}
static int draw_text(unsigned op,int x,int y,const char *s,u32 color){
 KgDraw d={.op=op,.x=x,.y=y,.color=color};copy(d.text,s,sizeof d.text);return emit(&d);
}
int kg_text(int x,int y,const char *s,u32 c){return draw_text(KG_TEXT,x,y,s,c);}
int kg_text_double(int x,int y,const char *s,u32 c){return draw_text(KG_TEXT_DOUBLE,x,y,s,c);}
unsigned kg_large_text(void){return large_text;}
int kg_button_color(u32 id,int x,int y,int w,int h,const char *s,u32 color){
 KgDraw d={.op=KG_BUTTON,.x=x,.y=y,.w=w,.h=h,.color=color,.id=id};copy(d.text,s,sizeof d.text);return emit(&d);
}
int kg_button(u32 id,int x,int y,int w,int h,const char *s){return kg_button_color(id,x,y,w,h,s,DESKTOP_COLOR_SECONDARY_BUTTON);}
static int primitive(unsigned op,int x,int y,int w,int h,u32 c){
 return draw_v2?emit(&(KgDraw){.op=op,.x=x,.y=y,.w=w,.h=h,.color=c}):-38;
}
int kg_round_rect(int x,int y,int w,int h,unsigned radius,u32 color){
 return draw_v2?emit(&(KgDraw){.op=KG_ROUND_RECT,.x=x,.y=y,.w=w,.h=h,.color=color,.id=radius}):-38;
}
int kg_gradient(int x,int y,int w,int h,u32 top,u32 bottom){
 return draw_v2?emit(&(KgDraw){.op=KG_GRADIENT,.x=x,.y=y,.w=w,.h=h,.color=top,.id=bottom}):-38;
}
int kg_document_window(const char *path,unsigned volume,unsigned bitmap){
 char name[KG_RECENT_PATH]={0};if(k32_len(path)>=sizeof name||volume>26||bitmap>2)return -22;
 copy(name,path,sizeof name);
 return v2_request(KG_WINDOW_DOCUMENT,0,volume|(bitmap<<8),name,sizeof name);
}
int kg_window_file_title(const char *title,const char *work_path){
 char value[32+KG_RECENT_PATH]={0};copy(value,title,32);
 if(work_path&&*work_path&&k32_len(work_path)<KG_RECENT_PATH){
  copy(value+32,work_path,KG_RECENT_PATH);
  int e=v2_request(KG_WINDOW_TITLE,0,0,value,sizeof value);
  if(e!=-22)return e; /* Original desktop accepts only the display title. */
 }
 return v2_request(KG_WINDOW_TITLE,0,0,value,32);
}
int kg_window_title(const char *title){return kg_window_file_title(title,0);}
int kg_line(int x,int y,int x2,int y2,u32 c){return primitive(KG_LINE,x,y,x2,y2,c);}
int kg_outline(int x,int y,int w,int h,u32 c){return primitive(KG_OUTLINE,x,y,w,h,c);}
int kg_clip(int x,int y,int w,int h){return primitive(KG_CLIP,x,y,w,h,0);}
int kg_clip_reset(void){return primitive(KG_CLIP_RESET,0,0,0,0,0);}
int kg_submit_frame(void){
 if(!draw_v2)return call(KG_FRAME);
 if(frame_error)return frame_error;
 int e=v2_request(KG_DRAW_START,draw_window,frame_bytes,0,0);
 if(e<0)return e;
 for(unsigned at=0;at<frame_bytes;){
  unsigned n=frame_bytes-at;
  if(n>KG_V2_PACKET_BYTES-sizeof(KgV2Header))n=KG_V2_PACKET_BYTES-sizeof(KgV2Header);
  e=v2_request(KG_DRAW_PART,draw_window,at,frame+at,n);
  if(e<0){v2_request(KG_DRAW_CANCEL,draw_window,0,0,0);return e;}
  at+=n;
 }
 return v2_request(KG_DRAW_COMMIT,draw_window,0,0,0);
}
int kg_present(void){
 if(menu.open&&(!draw_v2||!draw_window)){
  if(handler){
   int result=handler(&menu,0,0);
   if(result!=-116)return result;
   menu.open=0;kg_subscribe(input_flags);language_dirty=1;
   return -22;
  }
  km_layout(&menu,height);
  km_draw(&menu);
 }
 return kg_submit_frame();
}
int kg_poll(KgEvent *e){int n=call(KG_POLL);if(n>=0){
 *e=request.event;event_window=n&&window_events?request.count:0;width=request.width;height=request.height;
 unsigned language=!!(e->control&KG_LANGUAGE_JA),large=!!(e->control&KG_LARGE_TEXT);e->control&=~(KG_LANGUAGE_JA|KG_LARGE_TEXT);
 if(large!=large_text){large_text=menu.large=large;language_dirty=1;}

 if(language!=ku_language){ku_language=language;language_dirty=1;}
 if(!n&&language_dirty){language_dirty=0;*e=(KgEvent){.type=KG_RESIZE,.width=width,.height=height,.seconds=e->seconds};return 1;}
 if(n&&(handler||!event_window)){
  unsigned was=menu.open;
  int handled=handler?handler(&menu,e,&event_window):km_event(&menu,e,height);
  if(was!=menu.open)kg_subscribe(input_flags);
  if(was&&!menu.open&&!handled)language_dirty=1;
  if(handled==1)*e=(KgEvent){.type=KG_RESIZE,.width=width,.height=height,.seconds=e->seconds};
 }
 }return n;}
int kg_close(void){int e=call(KG_CLOSE);if(!e){token=draw_v2=0;surface_handle[0]=surface_handle[1]=0;if(frame){k32_free(frame);frame=0;}}return e;}
int kg_date(unsigned *year,unsigned *month,unsigned *day){
 int result=call(KG_DATE);
 if(result<0)return result;
 unsigned y=(unsigned)result>>16,m=(unsigned)result>>8&255u,d=(unsigned)result&255u;
 if(y<1980||y>2099||m<1||m>12||d<1||d>31)return -5;
 *year=y;*month=m;*day=d;
 return 0;
}
int kg_preferences_changed(void){return call(KG_PREFERENCES_CHANGED);}
int kg_ui_format(void){return call(KG_UI_FORMAT);}
int kg_notify(unsigned notice){request.count=notice;return call(KG_NOTIFY);}
void kg_ime_report(unsigned scheme,unsigned composing,unsigned candidates){
 unsigned value=(scheme+KG_IME_OFF)|(candidates?KG_IME_CANDIDATES:composing?KG_IME_COMPOSING:0);
 if(value==reported_ime)return;
 request.count=value;if(!call(KG_IME_REPORT))reported_ime=value;
}
int kg_capabilities(void){int e=call(KG_CAPABILITIES);if(e>=0)window_events=!!(e&KG_CAP_WINDOWS);return e;}
int kg_subscribe(unsigned flags){input_flags=flags;unsigned basic=flags|KG_INPUT_LANGUAGE|(menu.count?KG_INPUT_MENU:0)|(menu.open?KG_INPUT_TAB|KG_INPUT_MODIFIERS:0);request.count=basic|KG_INPUT_GESTURES;int e=call(KG_SUBSCRIBE);if(e==-22){request.count=basic;e=call(KG_SUBSCRIBE);}if(e==-22){request.count=flags;e=call(KG_SUBSCRIBE);}return e;}
unsigned kg_width(void){return draw_v2?draw_width:width;}
unsigned kg_height(void){return draw_v2?draw_height:height;}

int kg_link_packet(void *data,int reply){
 request.height=KG_FILE_LINK;request.count=1024;
 if(reply)kg_transport_copy(request.draw,data,1024);
 int e=call(reply?KG_CLIP_SET:KG_CLIP_GET);
 request.height=height;
 if(!reply&&e==1024)kg_transport_copy(data,request.draw,1024);
 return e;
}
int kg_clip_set(const char *s,unsigned n){if(n>1024)return -22;for(unsigned i=0;i<n;i++)((char *)request.draw)[i]=s[i];request.count=n;return call(KG_CLIP_SET);}
int kg_clip_get(char *s,unsigned n){if(n>1024)n=1024;request.count=n;int e=call(KG_CLIP_GET);if(e>0)for(int i=0;i<e;i++)s[i]=((char *)request.draw)[i];return e;}
int kg_note_document(const char *path,unsigned volume,unsigned bitmap){
 char *out=(char *)request.draw;
 unsigned n=0;for(;n<KG_RECENT_PATH-1&&path[n];n++)out[n]=path[n];
 if(path[n])return -22;
 out[n]=0;request.width=volume;request.height=bitmap;
 return call(KG_RECENT_DOCUMENT);
}
int kg_note_move(const char *path,const char *destination){
 char *out=(char *)request.draw;
 const char *paths[]={path,destination};
 for(unsigned i=0;i<2;i++,out+=KG_RECENT_PATH){
  unsigned n=0;
  for(;n<KG_RECENT_PATH-1&&paths[i][n];n++)out[n]=paths[i][n];
  if(!n||paths[i][n])return -22;
  out[n]=0;
 }
 return call(KG_RECENT_MOVE);
}
int kg_recent_volume(const char *arg){
 if(arg[0]!='@'||!arg[1]||arg[2])return -1;
 if(arg[1]=='-')return 0;
 return arg[1]>='A'&&arg[1]<='Z'?arg[1]-'A'+1:-1;
}
int kg_clip_image_copy(const u16 *pixels,unsigned w,unsigned h){
 if(!w||!h||w>KG_CLIP_IMAGE_SIDE||h>KG_CLIP_IMAGE_SIDE)return -27;
 request.width=w;request.height=h;
 int e=call(KG_IMAGE_COPY_BEGIN);if(e<0)return e;
 const u8 *bytes=(const u8 *)pixels;
 for(unsigned at=0,total=w*h*2;at<total;){
  unsigned n=total-at;if(n>sizeof request.draw)n=sizeof request.draw;
  request.width=at;request.count=n;
  kg_transport_copy(request.draw,bytes+at,n);
  e=call(KG_IMAGE_COPY_DATA);if(e<0)return e;at+=n;
 }
 return 0;
}
int kg_clip_image_paste(u16 *pixels,unsigned capacity,unsigned *width,unsigned *height){
 int e=call(KG_IMAGE_PASTE_INFO);if(e<0)return e;
 unsigned w=request.width,h=request.height,serial=request.count;
 if(!w||!h||w>KG_CLIP_IMAGE_SIDE||h>KG_CLIP_IMAGE_SIDE||w*h>capacity)return -27;
 u8 *bytes=(u8 *)pixels;
 for(unsigned at=0,total=w*h*2;at<total;){
  unsigned n=total-at;if(n>sizeof request.draw)n=sizeof request.draw;
  request.width=at;request.height=serial;request.count=n;
  e=call(KG_IMAGE_PASTE_DATA);if(e<0)return e;
  kg_transport_copy(bytes+at,request.draw,n);at+=n;
 }
 *width=w;*height=h;return 0;
}
int kg_cancel_close(void){return call(KG_CANCEL_CLOSE);}

int kg_edit_document(const char *name,unsigned work){copy(request.title,name,sizeof request.title);request.count=work;return call(KG_EDIT_DOCUMENT);}
int kg_edit_status(void){return call(KG_EDIT_STATUS);}

/* Surface transfers are bounded, acknowledged between desktop turns, and
 * must precede kg_begin(). Caller pixels always remain in its private pages. */
static int surface_wait(unsigned handle){
 for(unsigned n=0;n<2048;n++){request.width=handle;int e=call(KG_SURFACE_STATUS);if(e!=-11)return e;k32_wait(K32_WAIT_TIME,16);}return -110;
}
static int create_surface(unsigned index,unsigned w,unsigned h){
 if(!(kg_capabilities()&KG_CAP_BITMAP))return -38;
 request.width=w;request.height=h;request.count=index;int handle=call(KG_SURFACE_CREATE);if(handle<0)return handle;
 int e=surface_wait(handle);if(e<0)return e;surface_handle[index]=handle;surface_width[index]=w;surface_height[index]=h;return handle;
}
int kg_surface_create(unsigned w,unsigned h){return create_surface(0,w,h);}
int kg_surface_create_extra(unsigned w,unsigned h){if(!(kg_capabilities()&KG_CAP_SURFACES))return -38;return create_surface(1,w,h);}
static int surface_index(unsigned handle){if(handle&&handle==surface_handle[0])return 0;if(handle&&handle==surface_handle[1])return 1;return -1;}
int kg_surface_upload(unsigned handle,const u16 *pixels,unsigned bytes){
 int index=surface_index(handle);if(index<0)return -116;
 if(!bytes||bytes!=surface_width[index]*surface_height[index]*2||(bytes&1)||bytes>384*256*2)return -22;
 for(unsigned at=0;at<bytes;){unsigned n=bytes-at;if(n>sizeof request.draw)n=sizeof request.draw;
  request.width=handle;request.height=at;request.count=n;
  kg_transport_copy(request.draw,(const u8 *)pixels+at,n);
  int e=call(KG_SURFACE_UPLOAD);if(e<0)return e;e=surface_wait(handle);if(e<0)return e;at+=n;
 }return 0;
}
int kg_surface_destroy(unsigned handle){int index=surface_index(handle);if(index<0)return -116;request.width=handle;int e=call(KG_SURFACE_DESTROY);if(e>=0)e=surface_wait(handle);if(!e)surface_handle[index]=0;return e;}
int kg_bitmap(unsigned handle,int x,int y,unsigned sx,unsigned sy,unsigned w,unsigned h){
 int index=surface_index(handle);if(index<0)return -116;
 if(sx>=surface_width[index]||sy>=surface_height[index]||!w||w>surface_width[index]-sx||!h||h>surface_height[index]-sy)return -22;
 return emit(&(KgDraw){.op=KG_BITMAP,.x=x,.y=y,.w=w,.h=h,.id=handle,.color=sy<<16|sx});
}
static int bitmap_scaled(unsigned handle,int x,int y,unsigned sx,unsigned sy,unsigned sw,unsigned sh,unsigned dw,unsigned dh,const unsigned *clip){
 int index=surface_index(handle);if(index<0)return -116;
 if(sx>=surface_width[index]||sy>=surface_height[index]||!sw||!sh||sw>surface_width[index]-sx||sh>surface_height[index]-sy||!dw||dw>4096||!dh||dh>4096)return -22;
 KgDraw d={.op=KG_BITMAP_SCALE,.x=x,.y=y,.w=dw,.h=dh,.color=sy<<16|sx,.id=handle};
 d.text[0]=sw;d.text[1]=sw>>8;d.text[2]=sh;d.text[3]=sh>>8;
 if(clip)for(unsigned i=0;i<4;i++){d.text[4+i*2]=clip[i];d.text[5+i*2]=clip[i]>>8;}
 return emit(&d);
}
int kg_bitmap_scaled(unsigned handle,int x,int y,unsigned sx,unsigned sy,unsigned sw,unsigned sh,unsigned dw,unsigned dh){
 return bitmap_scaled(handle,x,y,sx,sy,sw,sh,dw,dh,0);
}
int kg_bitmap_scaled_clip(unsigned handle,int x,int y,unsigned sx,unsigned sy,unsigned sw,unsigned sh,unsigned dw,unsigned dh,unsigned cx,unsigned cy,unsigned cw,unsigned ch){
 unsigned w=kg_width(),h=kg_height();
 if(!cw||!ch||cx>=w||cy>=h||cw>w-cx||ch>h-cy)return -22;
 unsigned clip[4]={cx,cy,cw,ch};return bitmap_scaled(handle,x,y,sx,sy,sw,sh,dw,dh,clip);
}
