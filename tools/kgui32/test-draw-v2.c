#include <assert.h>
#include <string.h>
#include "draw-v2.h"

int main(void){
 const KgDrawRecord rect={KG_RECT,sizeof(KgDrawRecord),8,6,32,24,0xff0000,0};
 KgDraw out;
 assert(kg_draw_decode(&out,&rect,sizeof rect)==sizeof rect);
 assert(out.x==8&&out.y==6&&out.w==32&&out.h==24&&out.color==0xff0000);
 assert(kg_draw_decode(&out,&rect,sizeof rect-1)==-22);
 struct {KgDrawRecord record;char text[4];} caption={
  .record={KG_TEXT,sizeof caption,0,0,0,0,0,0},.text={'A',0,0,0}
 };
 assert(kg_draw_validate(&caption,sizeof caption)==0);
 memset(caption.text,'A',sizeof caption.text);
 assert(kg_draw_validate(&caption,sizeof caption)==-22);
 caption.text[1]=0;caption.record.bytes=sizeof caption-1;
 assert(kg_draw_validate(&caption,sizeof caption)==-22);
 KgDrawRecord line={KG_LINE,sizeof line,-3,4,21,28,0x00ff00,0};
 assert(kg_draw_validate(&line,sizeof line)==0);
 line.x=5000;assert(kg_draw_validate(&line,sizeof line)==-22);
 line.x=0;line.op=99;assert(kg_draw_validate(&line,sizeof line)==-22);
 KgDrawRecord shape={KG_ROUND_RECT,sizeof shape,0,0,20,12,0xff0000,6};
 assert(kg_draw_validate(&shape,sizeof shape)==0);
 shape.id=7;assert(kg_draw_validate(&shape,sizeof shape)==-22);
 shape.op=KG_GRADIENT;shape.id=0x77ff88;assert(!kg_draw_validate(&shape,sizeof shape));
 shape.id=0x1000000;assert(kg_draw_validate(&shape,sizeof shape)==-22);
 const u16 reset[]={KG_CLIP_RESET,4};
 assert(kg_draw_validate(reset,sizeof reset)==0);
 KgDrawRecord frame[KG_V2_COMMANDS+1];
 for(unsigned i=0;i<KG_V2_COMMANDS+1;i++)frame[i]=rect;
 assert(kg_draw_validate(frame,sizeof frame-sizeof rect)==0);
 assert(kg_draw_validate(frame,sizeof frame)==-28);
 assert(kg_draw_validate(frame,0)==-22);
 return 0;
}
