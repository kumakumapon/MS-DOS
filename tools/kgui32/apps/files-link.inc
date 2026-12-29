/* One explicitly approved Work transfer. Never accept a DOS path from the
 * host. The broker owns the handle, revision checks and temporary file. */
#include "../../k38632/sdk/io.h"
enum { LINK_IMPORT=1, LINK_EXPORT, LINK_CANCEL, LINK_MORE, LINK_DONE, LINK_CONFIRM };
typedef struct {
 u32 tag,nonce,op,offset,total,hash;
 char name[16];
 u8 data[984];
} LinkPacket;
_Static_assert(sizeof(LinkPacket)==1024,"KFL1 mailbox");
static LinkPacket incoming,outgoing;
static int link_name(const char *s){
 unsigned i=0;
 for(;i<8;i++)if(!(s[i]>='A'&&s[i]<='Z')&&!(s[i]>='0'&&s[i]<='9')&&s[i]!='_')break;
 if(!i||s[i]!='.'||s[i+4])return 0;
 const char *ext=s+i+1;
 return contains(ext,"TXT")||contains(ext,"CSV")||contains(ext,"BMP")||contains(ext,"BIN");
}
static int link_view(int active,unsigned offset,unsigned total){
 kg_begin();
 kg_text(14,12,incoming.op==LINK_IMPORT?"New file in Work":"Share from Work",0x123252);
 kg_text_double(14,42,outgoing.name,0x123252);
 kg_text(14,86,active?"Transferring...":"Allow browser transfer?",0x123252);
 if(active)kg_rect(14,120,total?offset*280/total:0,8,0x187896);
 else kg_button(690,14,112,132,42,"Allow");
 kg_button(691,162,112,132,42,"Cancel");
 return kg_present();
}
static int link_run(void){
 if(kg_link_packet(&incoming,0)!=1024||incoming.tag!=KG_FILE_LINK||!incoming.nonce||
    (incoming.op!=LINK_IMPORT&&incoming.op!=LINK_EXPORT)||incoming.offset||
    incoming.total>K32_IO_LIMIT||!link_name(incoming.name))return -22;
 unsigned nonce=incoming.nonce,op=incoming.op,offset=0,total=incoming.total,check=incoming.hash;
 unsigned digest=2166136261u,active=0,idle=0;
 outgoing.tag=KG_FILE_LINK;outgoing.nonce=nonce;outgoing.op=LINK_CONFIRM;
 kg_transport_copy(outgoing.name,incoming.name,sizeof incoming.name);
 if(kg_link_packet(&outgoing,1)<0||link_view(0,0,0)<0)return -5;
 K32Io writer;
 int file=-1,error=-125;
 for(;;){
  KgEvent e;int got=kg_poll(&e);
  if(got<0||++idle>3000)break;
  int click=got&&e.type==KG_MOUSE&&(e.key&1);
  if(got&&(e.type==KG_QUIT||(e.type==KG_KEY&&e.key==27)||(click&&e.control==691)))break;
  if(kg_link_packet(&incoming,0)!=1024||incoming.tag!=KG_FILE_LINK||
     incoming.nonce!=nonce||incoming.op!=op)break;
  if(!active){
   if(!(click&&e.control==690)&&!(got&&e.type==KG_KEY&&e.key==13))goto wait;
   if(op==LINK_IMPORT){
    error=k32_io_begin(outgoing.name,&(K32Revision){0},&writer);
    if(error<0)break;
   }else{
    file=k32_io_open(outgoing.name,0,&total);
    if(file<0){error=file;break;}
    if(total>K32_IO_LIMIT){error=-27;break;}
   }
   active=1;error=-125;
  }
  if(incoming.offset!=offset)goto wait;
  if(op==LINK_IMPORT&&(check!=incoming.hash||total!=incoming.total))break;
  unsigned n=total-offset;
  if(n>sizeof incoming.data)n=sizeof incoming.data;
  u8 *data=op==LINK_IMPORT?incoming.data:outgoing.data;
  int done=n?(op==LINK_IMPORT?k32_io_write(&writer,data,n):k32_io_read(file,data,n)):0;
  if(done!=(int)n){error=done<0?done:-5;break;}
  for(unsigned i=0;i<n;i++)digest=(digest^data[i])*16777619u;
  idle=0;offset+=n;
  outgoing.total=total;outgoing.offset=offset;outgoing.hash=digest;
  if(offset==total){
   error=op==LINK_IMPORT?(digest==check?k32_io_commit(&writer):-5):0;
   break;
  }
  outgoing.op=LINK_MORE;
  if(kg_link_packet(&outgoing,1)<0)break;
  if(offset==n||offset%(sizeof incoming.data*16)==0)link_view(1,offset,total);
wait:
  k32_wait(K32_WAIT_TIME,16);
 }
 if(file>=0){int closed=k32_io_close(file);if(!error)error=closed;}
 if(active&&op==LINK_IMPORT&&error<0)k32_io_abort(&writer,0);
 return error;
}
static int files_link(void){
 if(kg_open("Files / webnp2",312,168)<0)return 1;
 if(kg_subscribe(KG_INPUT_KEYS|KG_INPUT_CLOSE)<0){kg_close();return 1;}
 int error=link_run();
 if(outgoing.nonce){
  outgoing.op=error<0?(unsigned)error:LINK_DONE;
  kg_link_packet(&outgoing,1);
  kg_notify(error==-125?KG_NOTICE_CANCELLED:error<0?KG_NOTICE_COPY_FAILED:KG_NOTICE_COPIED);
 }
 kg_close();return 0;
}
