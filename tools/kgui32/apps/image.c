#include "../sdk/window-ui.h"
/* Bounded BMP editor; Work writes use the native revision-checked broker. */
#include "../sdk/kgui.h"
#include "../sdk/widgets.h"
#include "../sdk/picker.h"
#include "../../k38632/sdk/libc.h"
#include "../sdk/bitmap.h"
#include "../../k38632/sdk/io.h"
#include "ui-image.h"
typedef struct {u32 magic,version,frames,events,width,height,image_width,image_height,hash,original_hash,uploads,surface,heartbeat,error,dirty,mode,zoom,secondary,source_bits;} ImageStats;
#include "../sdk/menu.h"
static const KmItem app_menu[]={
 {"Load",KG_KEY,'o',0},
 {"Save",KG_KEY,19,0},
 {"Root / Work",KG_KEY,23,0},
 {"Recovery",KG_KEY,18,0},
 {"Invert",KG_KEY,'i',0},
 {"Flip H",KG_KEY,'h',0},
 {"Undo",KG_KEY,'u',0},
 {"Original image",KG_KEY,'r',0},
 {"Paint",KG_KEY,'p',0},
 {"Zoom in",KG_KEY,'+',0},
 {"Zoom out",KG_KEY,'-',0},
 {"Actual size",KG_KEY,'0',0},
 {"Preview",KG_KEY,'v',0},
 {"Close",KG_KEY,'q',0},
 {"Open BMP",KG_KEY,15,0},
 {"Save BMP As",KG_KEY,25,0},
 {"Copy image",KG_KEY,3,0},
 {"Paste image",KG_KEY,22,0},
 {"Copy to KDESK",KG_KEY,2,0},
 {"Paste from KDESK",KG_KEY,10,0},
 {"Open in new window",KG_KEY,16647,0},
};
volatile ImageStats image_stats __attribute__((section(".data.gui_stats")))={.magic=0x3149474b,.version=1};
static u16 pixels[KG_BITMAP_PIXELS],original[KG_BITMAP_PIXELS],undo_pixels[KG_BITMAP_PIXELS],candidate[KG_BITMAP_PIXELS],load_backup[KG_BITMAP_PIXELS],thumbnail[64*48];
static KgBmp image,baseline,undo_image;static KwInput filename;static unsigned handle,sw,sh,undo_valid,paintmode,painting;static int panx,pany,lastx,lasty;
static const char *message;
static unsigned open_another;
static unsigned work,loaded_work,modal,pending,kind,closing;
static unsigned common_read,generic_recovery,zoom,preview,secondary;
static char current[13],recovery_base[13],current_path[K32_FS_PATH],open_path[K32_FS_PATH];
static unsigned open_volume;
enum { IMAGE_NAME=600, IMAGE_ZOOM, RESTORE_NAME };
static KwPanel controls,dialog_controls;
static KwSlider scale;
static unsigned dialog_mode;
static KwInput rescue;
static K32Work revision,replacement;
static K32RecoveryInfo recovery;
static KpPicker picker;
static u8 encoded[KG_BITMAP_FILE_BYTES];
static unsigned capture,fit_preview;
static unsigned extend_hash(unsigned v,const u8 *p,unsigned n){while(n--)v=(v^*p++)*16777619;return v;}
static unsigned raw_hash(const u8 *p,unsigned n){return extend_hash(2166136261u,p,n);}
static void namecopy(char *to,const char *from){unsigned i=0;for(;i<12&&from[i];i++)to[i]=from[i];to[i]=0;}
static void remember_path(char *to,const char *from){k32_memcpy(to,from,k32_len(from)+1);}
static K32Work request(unsigned op,const char *name){K32Work r=k32_work_name(op,name);r.flags=K32_WORK_BMP;return r;}

static unsigned hash(const u16 *p,unsigned n){unsigned v=2166136261u;const u8 *b=(const u8 *)p;for(unsigned i=0;i<n*2;i++)v=(v^b[i])*16777619;return v;}
static void copy(u16 *to,const u16 *from,unsigned n){for(unsigned i=0;i<n;i++)to[i]=from[i];}
static int equal(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static void stats(void){image_stats.width=kg_width();image_stats.height=kg_height();image_stats.image_width=image.width;image_stats.image_height=image.height;image_stats.hash=hash(pixels,image.width*image.height);image_stats.dirty=image_stats.hash!=image_stats.original_hash;image_stats.surface=handle;image_stats.mode=(controls.focus==IMAGE_NAME)|paintmode<<1|painting<<2|work<<3|modal<<4;image_stats.zoom=zoom==3?50:100u<<zoom;image_stats.secondary=secondary;image_stats.source_bits=image.bits;}
static int preview_upload(void){
 if(!secondary){int h=kg_surface_create_extra(64,48);if(h<0)return h;secondary=(unsigned)h;}
 for(unsigned y=0;y<48;y++)for(unsigned x=0;x<64;x++)thumbnail[y*64+x]=original[(y*baseline.height/48)*baseline.width+x*baseline.width/64];
 return kg_surface_upload(secondary,thumbnail,sizeof thumbnail);
}
static int upload(void){
 if(!handle||sw!=image.width||sh!=image.height){
  if(handle){int e=kg_surface_destroy(handle);if(e<0)return e;handle=0;}
  int h=kg_surface_create(image.width,image.height);if(h<0)return h;handle=h;sw=image.width;sh=image.height;
 }
 int e=kg_surface_upload(handle,pixels,image.width*image.height*2);if(!e)image_stats.uploads++;return e;
}
static int read_data(unsigned h,void *p,unsigned n){return common_read?k32_io_read(h,p,n):k32_read(h,p,n);}
static int exact(unsigned h,void *p,unsigned n){u8 *b=p;unsigned at=0;while(at<n){unsigned chunk=n-at;if(chunk>4096)chunk=4096;int got=read_data(h,b+at,chunk);if(got<=0)return got?got:-5;at+=got;}return 0;}
enum { IMAGE_CANCEL_TRANSFER=2600 };
static int transfer_progress(unsigned done,unsigned bytes,const void *label){
 kg_begin();kg_rect(0,0,kg_width(),kg_height(),DESKTOP_COLOR_SURFACE);
 kw_draw_progress((KwRect){8,24,(int)kg_width()-16,36},label,done,bytes,IMAGE_CANCEL_TRANSFER);
 int submitted=kg_present();if(submitted<0&&submitted!=-22)return submitted;
 k32_wait(K32_WAIT_TIME,16);
 /* Cancel the transfer first so a dirty image still gets normal close confirmation. */
 for(unsigned n=0;n<KG_EVENTS;n++){
  KgEvent event;int got=kg_poll(&event);
  if(got<0)return got;
  if(!got)break;
  if(event.type==KG_QUIT){kg_cancel_close();return -125;}
  if(kw_progress_cancel(&event,IMAGE_CANCEL_TRANSFER))return -125;
 }
 return 0;
}
static int read_bmp_body(unsigned handle,unsigned bytes){
 if(bytes<=65536)return exact(handle,encoded,bytes);
 for(unsigned at=0;at<bytes;){
  int error=transfer_progress(at,bytes,KU("Reading BMP"));if(error)return error;
  unsigned chunk=bytes-at;if(chunk>32768)chunk=32768;
  error=exact(handle,encoded+at,chunk);if(error)return error;
  at+=chunk;
 }
 return 0;
}
/* Desktop BMPs can exceed both the surface and encoded buffer limits.
 * Keep the palette and one batch of complete scanlines in encoded. */
static unsigned field(const u8 *p){
 return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;
}
static int read_capture(unsigned h,unsigned bytes,KgBmp *out,const K32WorkRevision *expected){
 u8 *p=encoded;
 int e=exact(h,p,54);if(e)return e;
 unsigned w=field(p+18),height=field(p+22),bits=p[28],offset=bits==8?1078:66;
 if(p[0]!='B'||p[1]!='M'||field(p+2)!=bytes||field(p+6)||field(p+10)!=offset||
    field(p+14)!=40||!w||w>800||!height||height>600||p[26]!=1||p[27]||p[29]||
    (bits!=8&&bits!=16)||field(p+30)!=(bits==8?0u:3u)||field(p+46))return -22;
 unsigned stride=(w*(bits/8)+3)&~3u;
 if(field(p+34)!=stride*height||bytes!=offset+stride*height)return -22;
 e=exact(h,p+54,offset-54);if(e)return e;
 if(bits==16&&(field(p+54)!=0xf800||field(p+58)!=0x7e0||field(p+62)!=31))return -22;
 unsigned sum=raw_hash(p,offset),dw=w,dh=height;
 if(dw>320){dh=height*320/w;dw=320;}
 if(dh>240){dw=w*240/height;dh=240;}
 if(!dw)dw=1;
 if(!dh)dh=1;
 unsigned y=dh;
 for(unsigned row=0;row<height;){
  e=transfer_progress(offset+row*stride,bytes,KU("Reading BMP"));if(e)return e;
  unsigned rows=32768/stride;if(rows>height-row)rows=height-row;
  e=exact(h,p+offset,rows*stride);if(e)return e;
  sum=extend_hash(sum,p+offset,rows*stride);
  while(y){
   unsigned src=height-1-(y-1)*height/dh;
   if(src>=row+rows)break;
   const u8 *line=p+offset+(src-row)*stride;
   --y;
   for(unsigned x=0;x<dw;x++){
    unsigned sx=x*w/dw;
    const u8 *q=bits==8?p+54+4*line[sx]:line+2*sx;
    candidate[y*dw+x]=bits==8?((q[2]>>3)<<11)|((q[1]>>2)<<5)|(q[0]>>3):q[0]|q[1]<<8;
   }
  }
  row+=rows;
 }
 if(expected&&(expected->length!=bytes||expected->hash!=sum))return -116;
 *out=(KgBmp){.width=dw,.height=dh,.bits=bits};
 return 0;
}
static int decode(unsigned h,KgBmp *next,const K32WorkRevision *expected,unsigned *shot){
 u8 header[54],extra;int e=exact(h,header,54);
 unsigned bytes=e?0:field(header+2);
 unsigned regular=0,allow=shot!=0;if(!shot)shot=&regular;
 const char *name=filename.text;
 int named=name[0]=='S'&&name[1]=='H'&&name[2]=='O'&&name[3]=='T';
 *shot=allow&&!e&&((header[28]==16&&field(header+30)==3)||
  (header[28]==8&&field(header+10)==1078&&field(header+34)&&
   (named||field(header+18)>KG_BITMAP_WIDTH||(int)field(header+22)>(int)KG_BITMAP_HEIGHT)));
 if(!e&&!*shot&&(bytes>KG_BITMAP_FILE_BYTES||kg_bmp_header(header,54,bytes,next)))e=-22;
 if(!e){e=common_read?k32_io_seek(h,0):k32_seek(h,0);if(e>=0)e=*shot?read_capture(h,bytes,next,expected):read_bmp_body(h,bytes);}
 if(!e){int got=read_data(h,&extra,1);if(got)e=got<0?got:-22;}
 if(!e&&!*shot&&expected&&(bytes!=expected->length||raw_hash(encoded,bytes)!=expected->hash))e=-116;
 if(!e&&!*shot)e=kg_bmp_decode(encoded,bytes,next,candidate,KG_BITMAP_PIXELS);
 int closed=common_read?k32_io_close(h):k32_close(h);
 if(e==-125)kg_notify(KG_NOTICE_CANCELLED);
 return e?e:closed;
}
static int load(void){
 unsigned n=filename.length;if(n<5||n>12)return -22;
 K32Work next_revision=request(K32_WORK_STAT,filename.text);int e=0;
 common_read=open_path[0]||(work&&!!(k32_query()&K32_FEATURE_IO));
 if(work){if(common_read){K32Revision r;e=open_path[0]?k32_fs_revision(open_path,&r):k32_io_revision(filename.text,0,&r);if(!e){next_revision.exists=r.exists;next_revision.length=r.length;next_revision.hash=r.hash;}}else e=k32_work(&next_revision);if(e<0)return e;if(!next_revision.exists)return -2;}
 K32Work opened=request(K32_WORK_OPEN,filename.text);
 int h=open_path[0]?k32_fs_read(open_path,open_volume,0):common_read?k32_io_open(filename.text,0,0):work?k32_work(&opened):k32_open(filename.text);if(h<0)return h;
 KgBmp next;K32WorkRevision expected={next_revision.exists,next_revision.length,next_revision.hash,0};
 unsigned shot;e=decode(h,&next,work?&expected:0,&shot);if(e)return e;
 /* A rejected file never changes the image, baseline or Undo. */
 KgBmp before=image;copy(load_backup,pixels,image.width*image.height);image=next;copy(pixels,candidate,image.width*image.height);
 e=upload();if(e){image=before;copy(pixels,load_backup,image.width*image.height);if(image.width)(void)upload();return e;}
 message=0;capture=fit_preview=shot;baseline=image;copy(original,pixels,image.width*image.height);undo_valid=painting=zoom=0;panx=pany=0;
 revision=next_revision;loaded_work=work;namecopy(current,filename.text);remember_path(current_path,work?open_path:"");
 image_stats.original_hash=hash(original,image.width*image.height);if(preview&&preview_upload())preview=0;
 kg_document_file("Images",current,work?(open_path[0]?open_path:current):0);
 kg_note_document(open_path[0]?open_path:filename.text,work?0:open_volume?open_volume:1,1);return 0;
}
static int save_image(unsigned approved){
 if(!image.width)return -22;
 /* Compare DOS names without case or path aliases. */
 if(capture&&loaded_work){
  unsigned i=0;
  while(current[i]&&((current[i]|32)==(filename.text[i]|32)))i++;
  if(!current[i]&&!filename.text[i])return -13;
 }
 if(open_volume>1||(!work&&open_path[0]))return -13;
 K32Work r=request(K32_WORK_STAT,filename.text);int e;
 if(approved)r=replacement;
 else if(loaded_work&&equal(current,filename.text)&&equal(current_path,open_path))r=revision;
 else {
  /* Preserve the legacy protected-target refusal before overwrite prompts.
   * Large regular files alone fall back to the common binary revision scan. */
  if(open_path[0]){
   K32Revision old;e=k32_fs_revision(open_path,&old);if(e<0)return e;
   r.exists=old.exists;r.length=old.length;r.hash=old.hash;
  }else {
   e=k32_work(&r);if(e==-27){K32Revision old;e=k32_io_revision(filename.text,0,&old);if(e<0)return e;r.exists=old.exists;r.length=old.length;r.hash=old.hash;}else if(e<0)return e;
  }
  if(r.exists){replacement=r;modal=1;return 2;}
 }
 int bytes=kg_bmp_encode(pixels,image.width,image.height,encoded,sizeof encoded);if(bytes<0)return bytes;
 r.operation=K32_WORK_SAVE;r.data=(unsigned)encoded;r.bytes=bytes;
 K32Revision old={r.exists,r.length,r.hash};
 if(bytes>65536){
  K32Io writer;
  e=open_path[0]?k32_fs_begin_save(open_path,&old,&writer):k32_io_begin(r.name,&old,&writer);
  if(!e)e=k32_io_finish_save_progress(&writer,encoded,bytes,transfer_progress,KU("Saving BMP"));
 }else if(open_path[0])e=k32_fs_save(open_path,encoded,(unsigned)bytes,&old);
 else if((unsigned)bytes>K32_BMP_LIMIT||r.length>K32_BMP_LIMIT||image.width>256||image.height>192)
  e=k32_io_save(r.name,encoded,(unsigned)bytes,&old);
 else e=k32_work(&r);
 if(e<0)return e;
 capture=fit_preview=0;revision=request(K32_WORK_STAT,r.name);revision.exists=1;revision.length=bytes;revision.hash=raw_hash(encoded,bytes);
 namecopy(current,r.name);remember_path(current_path,open_path);loaded_work=1;baseline=image;copy(original,pixels,image.width*image.height);image_stats.original_hash=hash(original,image.width*image.height);
 if(preview&&preview_upload())preview=0;
 kg_document_file("Images",filename.text,open_path[0]?open_path:filename.text);
 kg_note_document(open_path[0]?open_path:filename.text,0,1);
 message=e?"Saved / BAK retained: inspect recovery":"Saved to Work";return 0;
}
static int save(unsigned approved){
 int result=save_image(approved);
 if(result<=0)kg_notify(result==-125?KG_NOTICE_CANCELLED:result<0?KG_NOTICE_SAVE_FAILED:KG_NOTICE_SAVED);
 return result;
}
static int inspect(void){
 if(open_path[0])return -13;
 K32Work r=request(K32_WORK_REC_INFO,filename.text);r.data=(unsigned)&recovery;r.bytes=sizeof recovery;
 int e=k32_work(&r);if(e)return e;generic_recovery=0;
 for(unsigned i=0;i<3;i++)if(recovery.file[i].error==-27)generic_recovery=1;
 if(generic_recovery)for(unsigned i=0;i<3;i++){K32Revision old;e=k32_io_revision(filename.text,i,&old);recovery.file[i]=(K32WorkRevision){0};if(e)recovery.file[i].error=e;else {recovery.file[i].exists=old.exists;recovery.file[i].length=old.length;recovery.file[i].hash=old.hash;}}
 namecopy(recovery_base,filename.text);modal=2;kind=0;
 rescue=(KwInput){0};namecopy(rescue.text,"RESCUED.BMP");rescue.cursor=rescue.length=k32_len(rescue.text);return 0;
}
static int select_candidate(unsigned selected){
 K32WorkRevision *v=&recovery.file[selected];if(v->error||!v->exists)return v->error?v->error:-2;
 K32Work r=request(K32_WORK_REC_OPEN_TMP+selected-1,recovery_base);common_read=generic_recovery;int h=generic_recovery?k32_io_open(recovery_base,selected,0):k32_work(&r);if(h<0)return h;
 KgBmp next;int e=decode(h,&next,v,0);if(!e){kind=selected;modal=4;}return e;
}
static int restore(void){
 K32RecoveryRestore target={.expected=recovery};namecopy(target.destination,rescue.text);
 K32Work r=request(K32_WORK_REC_RESTORE_TMP+kind-1,recovery_base);r.data=(unsigned)&target;r.bytes=sizeof target;
 int e;if(generic_recovery){K32WorkRevision *v=&recovery.file[kind];K32Revision old={v->exists,v->length,v->hash};e=k32_io_recover(recovery_base,kind,rescue.text,&old);}else e=k32_work(&r);if(!e){modal=0;message="Recovered to unused BMP / image kept";}return e;
}
static const char *error_text(int e){return e==-125?"Transfer cancelled / image kept":e==-116?"File changed / original kept":e==-17?"TMP or destination exists / kept":e==-117?"Inspect TMP/BAK / original kept":e==-28?"Disk full / original kept":e==-13?"Protected file / original kept":"Invalid BMP or I/O error / original kept";}
static void hex(char out[9],unsigned v){for(unsigned i=0;i<8;i++)out[i]="0123456789ABCDEF"[v>>(28-i*4)&15];out[8]=0;}
static int dialog(void){
 unsigned w=kg_width(),h=kg_height();
 KwPanel *panel=&dialog_controls;
 if(dialog_mode!=modal)panel->focus=modal==4?RESTORE_NAME:27;
 dialog_mode=modal;kw_reset(panel);
 kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 int e;
 if(modal==1||modal==3){
  kg_label(8,6,modal==1?"Replace existing Work BMP?":"Unsaved image",DESKTOP_COLOR_INK);
  kg_text(8,26,filename.text,DESKTOP_COLOR_INK);
  kg_label(8,46,modal==1?"R: replace / Esc: cancel":"S: save / D: discard / Esc: cancel",DESKTOP_COLOR_INK);
  e=kw_confirm(panel,(KwRect){8,66,w-16,76},modal==1?'R':'S',modal==3?'D':0,27);
 }else {
  kg_label(8,4,"Work BMP recovery / original kept",DESKTOP_COLOR_INK);
  kg_text(8,24,recovery_base,DESKTOP_COLOR_INK);
  KwRect row={8,h-56,w-16,32};
  if(modal==2){
   const char *labels[]={"BMP","TMP","BAK"};
   for(unsigned i=0;i<3;i++){
    char value[9];hex(value,recovery.file[i].hash);
    kg_text(8,44+i*20,labels[i],DESKTOP_COLOR_INK);
    kg_label(56,44+i*20,recovery.file[i].error?"Error":recovery.file[i].exists?value:"Absent",DESKTOP_COLOR_INK);
   }
   kw_add(panel,kw_cell(row,3,1,0),'T',KU("Inspect TMP"),KW_PRIMARY,0);
   kw_add(panel,kw_cell(row,3,1,1),'B',KU("Inspect BAK"),KW_SECONDARY,0);
  }else{
   kg_label(8,42,kind==1?"Valid BMP in TMP":"Valid BMP in BAK",DESKTOP_COLOR_INK);
   kg_label(8,60,"Only move to an unused BMP name",DESKTOP_COLOR_INK);
   KwRect name={8,76,w-16,kg_large_text()&&h>=176?36:28};
   kw_add(panel,name,RESTORE_NAME,0,0,0);
   kw_draw_input(name,&rescue,panel->focus==RESTORE_NAME);
   kw_add(panel,kw_cell(row,2,1,0),'R',KU("Restore"),KW_PRIMARY,0);
  }
  unsigned columns=modal==2?3:2;
  kw_add(panel,kw_cell(row,columns,1,columns-1),27,KU("Cancel"),KW_SECONDARY,0);
  e=kw_paint(panel);
 }
 if(e)return e;
 if(message)kw_label(8,h-20,message,(w-16)/8,DESKTOP_COLOR_INK);
 e=kg_present();if(!e)image_stats.frames++;return e;
}
static void backup(void){undo_image=image;copy(undo_pixels,pixels,image.width*image.height);undo_valid=1;}
static int publish_paste(KgBmp next){
 unsigned w=next.width,h=next.height;
 int e;
 KgBmp old=image;copy(load_backup,pixels,old.width*old.height);
 image=next;copy(pixels,candidate,w*h);
 e=upload();
 if(e){image=old;copy(pixels,load_backup,old.width*old.height);if(old.width)(void)upload();return e;}
 undo_image=old;copy(undo_pixels,load_backup,old.width*old.height);undo_valid=!!old.width;
 painting=zoom=0;panx=pany=0;if(!baseline.width)preview=0;
 return 0;
}
static int paste(void){
 unsigned w,h;int e=kg_clip_image_paste(candidate,KG_BITMAP_PIXELS,&w,&h);
 return e?e:publish_paste((KgBmp){.width=w,.height=h,.bits=24});
}
static int shared_image(unsigned put){
 K32WorkInfo workspace;kp_workspace_info(&workspace);
 if(workspace.error||!(workspace.flags&K32_WORK_HDD))return -15;
 if(put){
  if(!image.width||image.width>KG_SHARED_WIDTH||image.height>KG_SHARED_HEIGHT)return -27;
  int bytes=kg_bmp_encode(pixels,image.width,image.height,encoded,sizeof encoded);if(bytes<0)return bytes;
  K32Revision old;int e=k32_io_revision(KG_SHARED_IMAGE,0,&old);
  return e?e:k32_io_save(KG_SHARED_IMAGE,encoded,(unsigned)bytes,&old);
 }
 common_read=1;int file=k32_io_open(KG_SHARED_IMAGE,0,0);if(file<0)return file;
 KgBmp next;int e=decode(file,&next,0,0);
 if(e)return e;
 if(next.width>KG_SHARED_WIDTH||next.height>KG_SHARED_HEIGHT)return -27;
 return publish_paste(next);
}
#include "paint.inc"
static int change(unsigned key){
 if(!image.width)return 0;
 unsigned n=image.width*image.height;
 if(key=='i'){backup();kg_bitmap_invert(pixels,n);}
 else if(key=='h'){backup();kg_bitmap_flip(pixels,image.width,image.height);}
 else if(key=='u'){if(!undo_valid)return 0;unsigned m=undo_image.width*undo_image.height;if(m>n)n=m;KgBmp swap=image;image=undo_image;undo_image=swap;for(unsigned i=0;i<n;i++){u16 p=pixels[i];pixels[i]=undo_pixels[i];undo_pixels[i]=p;}}
 else if(key=='r'){if(!baseline.width)return 0;backup();image=baseline;copy(pixels,original,image.width*image.height);}
 else return 0;
 return upload();
}
static KgSheet sheet;
/* Share preview scaling between rendering and pointer input. */
static void display_size(unsigned *dw,unsigned *dh){
 unsigned z=zoom==3?1:2u<<zoom;
 *dw=image.width*z/2;*dh=image.height*z/2;
 if(fit_preview&&!zoom&&image.width&&image.height){
  unsigned w=kg_width()-32,h=kg_height()-132;
  if(*dw>w){*dh=(*dh*w)/(*dw);*dw=w;}
  if(*dh>h){*dw=(*dw*h)/(*dh);*dh=h;}
 }
 if(!*dw)*dw=1;
 if(!*dh)*dh=1;
}
static int draw_image(void){
 unsigned w=kg_width(),h=kg_height();kg_begin();kg_rect(0,0,w,h,0xeaf0f5);
 kw_reset(&controls);
 KwRect name={8,2,w-180,36},row={8,42,w-16,34};
 kw_add(&controls,name,IMAGE_NAME,0,0,0);
 kw_add(&controls,(KwRect){w-168,2,60,36},'o',KU("Load"),KW_PRIMARY,0);
 kw_add(&controls,(KwRect){w-72,2,64,36},'q',KU("Close"),KW_SECONDARY,0);
 const KwNode buttons[]={
  KW_ACTION('i',"Invert",KW_SECONDARY,!image.width),
  KW_ACTION('h',"Flip H",KW_SECONDARY,!image.width),
  KW_ACTION('u',"Undo",KW_SECONDARY,!undo_valid),
  KW_ACTION('p',"Paint",KW_CHECKBOX+!!paintmode,!image.width)
 };
 const KwNode actions=KW_GRID(4,0,buttons);
 KW_STRIP(&controls,row,&actions);
 int extra=w>400?48:0;
 KwRect track={w-166-extra,h-34,58+extra,32};
 kw_add(&controls,(KwRect){track.x-32,h-34,28,32},'-',"-",KW_SECONDARY,zoom==3);
 kw_add(&controls,track,IMAGE_ZOOM,0,0,0);
 kw_add(&controls,(KwRect){w-104,h-34,28,32},'+',"+",KW_SECONDARY,zoom==2);
 kw_add(&controls,(KwRect){w-104,2,28,36},'v',"V",preview?KW_PRIMARY:KW_SECONDARY,!image.width);
 kw_add(&controls,(KwRect){w-72,h-34,64,32},19,KU("Save"),KW_PRIMARY,!image.width);
 int error=kw_paint(&controls);if(error)return error;
 kw_draw_input(name,&filename,controls.focus==IMAGE_NAME);
 scale.last=3;scale.value=zoom==3?0:zoom+1;
 kw_draw_slider(track,&scale,controls.focus==IMAGE_ZOOM);
 kg_rect(8,80,w-16,h-116,0x182c46);
 if(handle&&image.width&&(zoom||fit_preview)){unsigned dw,dh;display_size(&dw,&dh);kg_bitmap_scaled_clip(handle,16+panx,88+pany,0,0,image.width,image.height,dw,dh,8,80,w-16,h-116);}
 else if(handle&&image.width){
  int x=16+panx,y=88+pany,sx=x<8?8-x:0,sy=y<80?80-y:0;x+=sx;y+=sy;
  int width=(int)image.width-sx,height=(int)image.height-sy;
  if(x+width>(int)w-8)width=(int)w-8-x;
  if(y+height>(int)h-36)height=(int)h-36-y;
  if(width>0&&height>0)kg_bitmap(handle,x,y,sx,sy,width,height);
 }
 if(preview&&secondary)kg_bitmap(secondary,w-80,h-96,0,0,64,48);
 const char *percent[]={"100%","200%","400%","50%"};
 const char *status=message?message:paintmode?(tool==1?"2 Line / U:undo":tool==2?"3 Box / U:undo":tool==3?"4 Fill / U:undo":tool==4?"5 Stamp / clipboard":"Paint / U:undo"):image_stats.dirty?"Modified / Ctrl S:save":capture?"Preview / Save As":percent[zoom];
 kw_label(8,h-26,status,(w-208-extra)/8,DESKTOP_COLOR_INK);
 int e=kg_present();if(!e)image_stats.frames++;return e;
}
static int draw_content(void){
 if(modal>=5){int e=kp_draw(&picker);if(!e)image_stats.frames++;return e;}
 return modal?dialog():draw_image();
}
static int draw(void){
 stats();
 if(!modal)dialog_mode=0;else scale.dragging=0;
 kg_menu_enable(!modal);
 unsigned previous=sheet.id;
 if(modal==6||(modal==5&&open_another))
  kg_sheet_show(&sheet,modal,KG_WINDOW_DIALOG,KU(modal==6?"Save As":"Open in new window"),kg_width()<480?kg_width():480,kg_height()<264?kg_height():264);
 else if(modal==1||modal==3)
  kg_sheet_show(&sheet,modal,KG_WINDOW_DIALOG,KU(modal==1?"Replace workspace file?":"Unsaved image"),344,168);
 else kg_sheet_close(&sheet);
 if(sheet.id&&sheet.id!=previous){
  kg_frame_default();
  int e=draw_image();if(e<0){kg_sheet_close(&sheet);return e;}
  kg_sheet_target(&sheet);
 }
 int e=draw_content();kg_frame_default();return e;
}
int main(int argc,char **argv){
 controls.focus='o';
 kg_menu(app_menu,sizeof app_menu/sizeof *app_menu);
 static const KmSection groups[]={{"Edit",4,5},{"View",9,4}};
 kg_menu_bar(groups);
 kg_menu_labels(ku_labels,sizeof ku_labels/sizeof *ku_labels);
 int token=kg_open("Images / BMP",328,196);if(token<0){image_stats.error=-token;return 1;}
 kg_subscribe(KG_INPUT_TAB|KG_INPUT_KEYS|KG_INPUT_MOTION|KG_INPUT_MODIFIERS|KG_INPUT_CLOSE);
 unsigned fault=argc>1&&equal(argv[1],"fault");
 work=argc>2&&equal(argv[1],"work");
 const char *name=fault?"SAMPLE.BMP":argc>2&&(equal(argv[1],"root")||work)?argv[2]:argc>1?argv[1]:"SAMPLE.BMP";
 int recent=argc==3?kg_recent_volume(argv[1]):-1;
 if(recent>=0&&k32_len(argv[2])<sizeof open_path){
  open_volume=recent;work=!recent;
  remember_path(open_path,argv[2]);name=argv[2];
  for(const char *c=name;*c;c++)if(*c=='\\')name=c+1;
 }
 for(unsigned i=0;name[i]&&i<12;i++)filename.text[i]=name[i];
 filename.length=k32_len(filename.text);filename.cursor=filename.length;
 int e=k32_len(name)>12?-22:load();if(e<0){image_stats.error=-e;message=error_text(e);}
 if(draw()<0)return 2;
 if(fault)*(volatile unsigned *)0x10000=1;
 for(;;){
  KgEvent v;int got=kg_poll(&v);if(got<0)return 3;if(got&&!kg_sheet_event(&sheet,&v))got=0;image_stats.heartbeat++;unsigned key=0,dirty=0;e=0;
  if(got&&v.type==KG_QUIT){
   open_another=0;
   if(modal>=5)kp_close(&picker);
   if(!image_stats.dirty)break;
   pending='q';modal=3;closing=1;message=0;
   if(draw()<0)return 4;
   continue;
  }
  if(modal>=5){
   if(kp_tick(&picker))dirty=1;
   char name[13];kg_sheet_target(&sheet);int selected=kp_event(&picker,got?&v:0,name);kg_frame_default();
   if(got||selected){
    if(selected<0){modal=0;open_another=0;}
    if(selected>0&&open_another){
     open_another=modal=0;kg_sheet_close(&sheet);
     e=kg_document_window(picker.folder[0]||picker.volume>1?picker.target:name,picker.work?0:picker.volume?picker.volume:1,1);
     if(e<0)message="Cannot open another document window";
    }else if(selected>0){
     unsigned opening=modal==5;
     namecopy(filename.text,name);filename.length=filename.cursor=k32_len(name);
     work=picker.work;open_volume=picker.volume;
     remember_path(open_path,picker.folder[0]||picker.volume>1?picker.target:"");
     modal=0;kg_sheet_close(&sheet);e=opening?load():save(0);
     image_stats.error=e<0?-e:0;if(e<0)message=error_text(e);
    }
    dirty=1;
   }
   if(dirty&&draw()<0)return 4;
   k32_wait(K32_WAIT_TIME,50);continue;
  }
  if(got){image_stats.events++;
   if(modal){
    int cmd=kw_panel_event(&dialog_controls,&v);
    unsigned action=cmd>0?(unsigned)cmd:v.type==KG_KEY&&cmd!=KW_MOVED?v.key:0;
    unsigned old=modal;
    if(action==27){if(closing){kg_cancel_close();closing=0;}modal=pending=0;message=0;}
    else if(old==1&&(action=='R'||action=='r')){kg_sheet_close(&sheet);e=save(1);if(!e){modal=0;key=pending;pending=~0u;}}
    else if(old==3&&(action=='D'||action=='d')){modal=0;key=pending;pending=~0u;}
    else if(old==3&&(action=='S'||action=='s')){kg_sheet_close(&sheet);e=save(0);if(!e){modal=0;key=pending;pending=~0u;}}
    else if(old==2&&(action=='T'||action=='t'||action=='B'||action=='b'))e=select_candidate(action=='T'||action=='t'?1:2);
    else if(old==4&&(cmd=='R'||(action==13&&dialog_controls.focus==RESTORE_NAME)))e=restore();
    else if(old==4&&dialog_controls.focus==RESTORE_NAME&&cmd!=KW_MOVED)kw_input(&rescue,&v);
    if(e<0){image_stats.error=-e;message=error_text(e);if(!closing)pending=0;}else if(action)image_stats.error=0;
    if(!key){if(draw()<0)return 4;k32_wait(K32_WAIT_TIME,50);continue;}
   }
   else {
   if(v.type==KG_RESIZE)dirty=1;
   if((v.type==KG_MOUSE||v.type==KG_POINTER)&&!(v.key&1)&&painting){painting=0;dirty=1;}
   if(kw_slider_event(&scale,&controls,IMAGE_ZOOM,&v)){
    zoom=scale.value?scale.value-1:3;message=0;dirty=1;
   }else if(paintmode&&image.width&&(v.type==KG_MOUSE||v.type==KG_POINTER)&&(v.key&1)&&kw_inside((KwRect){8,80,(int)kg_width()-16,(int)kg_height()-116},v.x,v.y)){
    unsigned dw,dh;display_size(&dw,&dh);
    int rx=v.x-16-panx,ry=v.y-88-pany;
    int x=rx<0?-1:rx*(int)image.width/(int)dw,y=ry<0?-1:ry*(int)image.height/(int)dh;
    if(x>=0&&y>=0&&(unsigned)x<image.width&&(unsigned)y<image.height){
     stroke(x,y);e=upload();if(!e){message=0;image_stats.error=0;}dirty=1;
    }
   }else{
    int cmd=kw_panel_event(&controls,&v);
    if(cmd==KW_MOVED||(v.type==KG_MOUSE&&(v.key&1)))dirty=1;
    if(cmd>0)key=cmd;
    else if(v.type==KG_KEY&&cmd!=KW_MOVED){
    if(v.key==2||v.key==10||v.key==3||v.key==22||v.key==19||v.key==23||v.key==18||v.key==15||v.x==-1){
     key=v.key==15&&(v.control&KG_MOD_SHIFT)?16647:v.key==19&&(v.control&KG_MOD_SHIFT)?25:v.key;
     if(controls.focus==IMAGE_NAME)controls.focus='o';
    }
    else if(controls.focus==IMAGE_NAME){
     if(v.key==13)key='o';
     else if(kw_input(&filename,&v)==2){open_path[0]=0;open_volume=0;message=0;}
     dirty=1;
    }
    else if(v.key>=256&&v.key<=259){panx+=v.key==258?-8:v.key==259?8:0;pany+=v.key==256?-8:v.key==257?8:0;if(panx < -1536)panx=-1536;if(panx>1536)panx=1536;if(pany < -1024)pany=-1024;if(pany>1024)pany=1024;dirty=1;}
    else key=v.key;
    }
   }
   }
  }
  if((key=='q'||key=='Q'||key=='o'||key=='O'||key==15)&&image_stats.dirty&&pending!=~0u){pending=key;modal=3;message=0;draw();continue;}
  if(key=='q'||key=='Q')break;
  if(pending==~0u)pending=0;
  if(key==16647){open_another=1;key=15;}
  if(capture&&(key==19||key=='s'||key=='S'))key=25;
  if(key==15){kp_open_kind(&picker,K32_WORK_BMP);modal=5;dirty=1;}
  else if(key==25){kp_save_kind(&picker,capture?"SMALL.BMP":filename.text,54+((image.width*3+3)&~3u)*image.height,K32_WORK_BMP);modal=6;dirty=1;}
  else if(key==3){e=kg_clip_image_copy(pixels,image.width,image.height);dirty=1;}
  else if(key==22){e=paste();dirty=1;}
  else if(key==2||key==10){e=shared_image(key==2);dirty=1;}
  else if(key==19||key=='s'||key=='S'){e=save(0);dirty=1;}
  else if(key==23){open_path[0]=0;open_volume=0;work^=1;message=work?"Work / enter BMP name then Load":"A: root / read only";dirty=1;}
  else if(key==18){e=inspect();dirty=1;}
  else if(key=='o'||key=='O'){e=load();controls.focus='o';dirty=1;}
  else if(paintmode&&key>='1'&&key<='5'){tool=key-'1';painting=0;dirty=1;}
  else if(key=='p'||key=='P'){paintmode^=1;painting=0;dirty=1;}
  else if(key=='+'||key=='='){zoom=zoom==3?0:zoom<2?zoom+1:2;dirty=1;}
  else if(key=='-'){zoom=zoom==3?3:zoom?zoom-1:3;dirty=1;}
  else if(key=='0'){fit_preview=0;zoom=0;panx=pany=0;dirty=1;}
  else if(key=='v'||key=='V'){if(image.width){preview^=1;if(preview){e=preview_upload();if(e)preview=0;}}dirty=1;}
  else if(key=='i'||key=='h'||key=='u'||key=='r'){e=change(key);dirty=1;}
  if(dirty){if(e<0){image_stats.error=-e;message=key==3?"Image clipboard limit: 128 x 128":key==22?"No available clipboard image":(key==2||key==10)&&e==-15?"Shared clipboard requires verified HDD":(key==2||key==10)&&e==-27?"Shared limit: 256 x 192":error_text(e);}else if(key){image_stats.error=0;if(key==2)message=e?"Shared with KDESK / BAK retained":"Shared with KDESK";else if(key==10)message="Pasted from KDESK";else if(key==3)message="Image copied";else if(key==22)message="Image pasted";else if(key!=19&&key!=23&&key!=18&&key!='s'&&key!='S')message=0;}e=draw();if(e<0){image_stats.error=-e;return 4;}}
  k32_wait(K32_WAIT_TIME,50);
 }
 if(handle)kg_surface_destroy(handle);
 if(secondary)kg_surface_destroy(secondary);
 kg_sheet_close(&sheet);return kg_close()?5:0;
}
