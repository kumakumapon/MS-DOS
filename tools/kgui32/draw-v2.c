#include "draw-v2.h"
#include "sdk/text.h"

int kg_draw_decode(KgDraw *out,const void *data,unsigned available){
 if(available<4)return -22;
 const KgDrawRecord *r=data;
 unsigned op=r->op,bytes=r->bytes;
 if(bytes>available||(bytes&3))return -22;
 if(op==KG_CLIP_RESET){
  if(bytes!=4)return -22;
  *out=(KgDraw){.op=op};return 4;
 }
 if(bytes<sizeof *r||op<KG_RECT||op>KG_GRADIENT)return -22;
 if(r->x < -800||r->x>1600||r->y < -600||r->y>1200)return -22;
 unsigned payload=bytes-sizeof *r;
 const char *text=(const char *)(r+1);
 if(op==KG_TEXT||op==KG_TEXT_DOUBLE||op==KG_BUTTON){
  int length=payload&&payload<=sizeof out->text?kt_cstr(text,payload):-1;
  if(length<0||((unsigned)(length+4)&~3u)!=payload)return -22;
 }else if(payload!=(op==KG_BITMAP_SCALE?12u:0u))return -22;
 if(op==KG_ROUND_RECT&&(r->id>64||r->id*2>(unsigned)r->w||r->id*2>(unsigned)r->h))return -22;
 if(op==KG_GRADIENT&&r->id>0xffffff)return -22;
 if(op==KG_LINE){
  if(r->w < -800||r->w>1600||r->h < -600||r->h>1200)return -22;
 }else if(op!=KG_TEXT&&op!=KG_TEXT_DOUBLE){
  if(r->w<=0||r->w>4096||r->h<=0||r->h>4096)return -22;
  if(op==KG_BUTTON&&(r->w<12||r->h<18||kt_cstr(text,payload)>(r->w-4)/8))return -22;
 }
 if(op!=KG_BITMAP&&op!=KG_BITMAP_SCALE&&r->color>0xffffff)return -22;
 if(op==KG_BITMAP_SCALE){
  const u8 *v=(const u8 *)text;
  unsigned sx=v[0]|v[1]<<8,sy=v[2]|v[3]<<8;
  unsigned cw=v[8]|v[9]<<8,ch=v[10]|v[11]<<8;
  if(!sx||!sy||sx>384||sy>256||((cw==0)!=(ch==0)))return -22;
 }
 *out=(KgDraw){.op=op,.x=r->x,.y=r->y,.w=r->w,.h=r->h,.color=r->color,.id=r->id};
 for(unsigned i=0;i<payload;i++)out->text[i]=text[i];
 return (int)bytes;
}

int kg_draw_validate(const void *data,unsigned bytes){
 if(!bytes||bytes>KG_V2_FRAME_BYTES||(bytes&3))return -22;
 const u8 *p=data;
 unsigned count=0;
 for(unsigned at=0;at<bytes;){
  KgDraw d;
  int n=kg_draw_decode(&d,p+at,bytes-at);
  if(n<0)return n;
  if(++count>KG_V2_COMMANDS)return -28;
  at+=n;
 }
 return 0;
}
