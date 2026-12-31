#include <assert.h>
#include <string.h>
#include "client-policy.h"
#include "document.h"
static KgRequest request;static KgClient client;static u32 serial;
static void open_window(void){request=(KgRequest){.version=1,.size=sizeof request,.operation=KG_OPEN,.width=328,.height=200};strcpy(request.title,"Application");}
static void snapshots(void){
 KgClient c={.generation=7,.token=18,.revision=9,.input_flags=KG_INPUT_CLOSE};
 KgViewKey key={.version=1,.generation=7,.token=18,.revision=9};
 assert(!kg_view_reuse(&c,&key,c.token)); /* old desktop expects the full reply */
 key.version=2;assert(kg_view_reuse(&c,&key,c.token)==1);
 assert(!kg_view_reuse(&c,&key,0)); /* lost ownership */
 key.generation--;assert(!kg_view_reuse(&c,&key,c.token));key.generation++;
 key.token--;assert(!kg_view_reuse(&c,&key,c.token));key.token++;
 c.surface.pending=9;assert(!kg_view_reuse(&c,&key,c.token));c.surface.pending=0;
 c.extra_surface.pending=9;assert(!kg_view_reuse(&c,&key,c.token));c.extra_surface.pending=0;
 KgRequest r={.version=1,.size=sizeof r,.token=c.token,.operation=KG_IME_REPORT,.count=KG_IME_ROMAJI};
 assert(!kg_policy(&c,&r,c.generation,&serial,640,400));
 assert(kg_view_reuse(&c,&key,c.token)==1+KG_IME_ROMAJI);
 r.operation=KG_CANCEL_CLOSE;assert(!kg_policy(&c,&r,c.generation,&serial,640,400));
 assert(!kg_view_reuse(&c,&key,c.token));
 key.revision=c.revision;r.operation=KG_FRAME;r.count=0;
 assert(!kg_policy(&c,&r,c.generation,&serial,640,400)&&!kg_view_reuse(&c,&key,c.token));
 key.revision=c.revision;r.operation=KG_CLOSE;
 assert(!kg_policy(&c,&r,c.generation,&serial,640,400)&&!kg_view_reuse(&c,&key,c.token));
}
int main(void){
 {
  KgClient c={.token=1,.input_flags=KG_INPUT_CLOSE};
  kg_enqueue(&c,&(KgEvent){.type=KG_KEY});
  kg_enqueue(&c,&(KgEvent){.type=KG_QUIT});
  for(unsigned i=0;i<KG_EVENTS;i++)kg_enqueue(&c,&(KgEvent){.type=KG_KEY,.key=i});
  assert(c.count==KG_EVENTS&&c.dropped==2&&c.event[c.head].type==KG_QUIT);
 }
 snapshots();
 open_window();assert(kg_policy(&client,&request,7,&serial,640,400)==1);assert(client.width==344&&client.height==200&&client.generation==7);
 assert(kg_policy(&client,&request,7,&serial,640,400)==-16);
 request.operation=KG_FRAME;request.count=1;request.draw[0]=(KgDraw){.op=KG_RECT,.w=344,.h=200,.color=0xffffff};
 assert(kg_policy(&client,&request,8,&serial,640,400)==-116);
 u32 rev=client.revision;request.token=2;assert(kg_policy(&client,&request,7,&serial,640,400)==-116&&client.revision==rev);request.token=1;
 assert(kg_policy(&client,&request,7,&serial,640,400)==0&&client.revision==rev+1);
 rev=client.revision;request.draw[0].w=345;assert(kg_policy(&client,&request,7,&serial,640,400)==-22&&client.revision==rev);
 request.draw[0].w=344;request.draw[0].x=-1;assert(kg_validate(&request,344,200)==-22);request.draw[0].x=0;
 request.draw[0].color=0x1000000;assert(kg_validate(&request,344,200)==-22);request.draw[0].color=0;
 request.count=41;assert(kg_validate(&request,344,200)==-22);request.count=1;
 request.draw[0]=(KgDraw){.op=KG_TEXT,.x=336,.y=184};strcpy(request.draw[0].text,"A");assert(!kg_validate(&request,344,200));strcpy(request.draw[0].text,"AB");assert(kg_validate(&request,344,200)==-22);
 memset(request.draw[0].text,'X',48);assert(kg_validate(&request,344,200)==-22);
 request.draw[0]=(KgDraw){.op=KG_TEXT,.x=328,.y=184};memcpy(request.draw[0].text,"\x93\xfa",3);assert(!kg_validate(&request,344,200));
 request.draw[0].x=336;assert(kg_validate(&request,344,200)==-22);request.draw[0].x=0;
 memcpy(request.draw[0].text,"\x81\x7f",3);assert(kg_validate(&request,344,200)==-22);
 memcpy(request.draw[0].text,"\x81",2);assert(kg_validate(&request,344,200)==-22);
 memcpy(request.draw[0].text,"\xb6\xc5",3);assert(!kg_validate(&request,344,200));
 request.draw[0]=(KgDraw){.op=KG_BUTTON,.x=0,.y=0,.w=20,.h=24};strcpy(request.draw[0].text,"ABC");assert(kg_validate(&request,344,200)==-22);
 request.version=2;assert(kg_validate(&request,344,200)==-22);request.version=1;request.size--;assert(kg_validate(&request,344,200)==-22);
 KgEvent e={.type=KG_KEY,.key='7'};kg_enqueue(&client,&e);request=(KgRequest){.version=1,.size=sizeof request,.operation=KG_POLL,.token=1};
 assert(kg_policy(&client,&request,7,&serial,640,400)==1&&request.event.key=='7');assert(kg_policy(&client,&request,7,&serial,640,400)==0);
 e=(KgEvent){.type=KG_RESIZE,.width=360,.height=200};kg_enqueue(&client,&e);e.width=400;kg_enqueue(&client,&e);assert(client.count==1&&client.width==400);
 for(unsigned i=0;i<20;i++){e=(KgEvent){.type=KG_KEY,.key=i};kg_enqueue(&client,&e);}assert(client.count==16&&client.dropped==5);
 request.operation=KG_CAPABILITIES;assert(kg_policy(&client,&request,7,&serial,640,400)==(KG_CAP_SUPPORTED|KG_CAP_BITMAP|KG_CAP_LANGUAGE|KG_CAP_SURFACES));
 request.operation=KG_SUBSCRIBE;request.count=64;assert(kg_policy(&client,&request,7,&serial,640,400)==-22);
 request.count=KG_INPUT_MENU;assert(!kg_policy(&client,&request,7,&serial,640,400)&&client.input_flags==KG_INPUT_MENU);
 request.count=3;assert(!kg_policy(&client,&request,7,&serial,640,400)&&client.input_flags==3);
 client.count=0;e=(KgEvent){.type=KG_POINTER,.x=1};kg_enqueue(&client,&e);e.x=2;kg_enqueue(&client,&e);assert(client.count==1&&client.event[client.head].x==2);
 for(int i=0;i<13;i++){e.type=KG_KEY;kg_enqueue(&client,&e);}e.type=KG_POINTER;kg_enqueue(&client,&e);assert(client.count==14);e.type=KG_MOUSE;e.key=0;kg_enqueue(&client,&e);assert(client.count==15);
 request.operation=KG_CLIP_SET;request.count=1025;assert(kg_policy(&client,&request,7,&serial,640,400)==-22);
 request.count=1024;assert(!kg_policy(&client,&request,7,&serial,640,400));
 request.operation=KG_CLIP_GET;request.token=999;assert(kg_policy(&client,&request,7,&serial,640,400)==-116);request.token=1;
 request.operation=KG_CANCEL_CLOSE;assert(kg_policy(&client,&request,7,&serial,640,400)==-22);
 request.operation=KG_SUBSCRIBE;request.count=KG_CAP_ALL;assert(!kg_policy(&client,&request,7,&serial,640,400));
 request.operation=KG_CANCEL_CLOSE;assert(!kg_policy(&client,&request,7,&serial,640,400)&&client.cancelled==1);
 char command[64];assert(!kg_document_command(1,"note.txt",command)&&!strcmp(command,"KGEDIT.EXE work NOTE.TXT"));
 const char *invalid[]={"../A.TXT","A:NOTE.TXT","NUL.TXT","COM1.TXT","A.EXE","A..TXT","LONGERNAM.TXT","A*.TXT"};
 for(unsigned i=0;i<sizeof invalid/sizeof *invalid;i++)assert(kg_document_command(0,invalid[i],command)==-22);
 assert(kg_document_command(2,"A.TXT",command)==-22);
 assert(!kg_document_command(0,"sample.bmp",command)&&!strcmp(command,"KGIMAGE.EXE root SAMPLE.BMP"));
 assert(!kg_document_command(1,"A.BMP",command)&&!strcmp(command,"KGIMAGE.EXE work A.BMP"));
 request.operation=KG_EDIT_DOCUMENT;request.count=1;strcpy(request.title,"NOTE.TXT");request.token=999;assert(kg_policy(&client,&request,7,&serial,640,400)==-116);request.token=1;
 assert(!kg_policy(&client,&request,7,&serial,640,400)&&client.edit_pending&&client.edit_namespace==1);
 assert(kg_policy(&client,&request,7,&serial,640,400)==-16);request.operation=KG_EDIT_STATUS;assert(kg_policy(&client,&request,7,&serial,640,400)==-11);
 client.edit_pending=0;client.edit_result=-16;assert(kg_policy(&client,&request,7,&serial,640,400)==-16);
 client.edit_pending=1;
 request.operation=KG_IME_REPORT;request.count=KG_IME_ROMAJI|KG_IME_COMPOSING;
 assert(kg_request_bytes(request.operation)==KG_REQUEST_HEADER);
 assert(kg_policy(&client,&request,8,&serial,640,400)==-116&&!client.ime);
 assert(!kg_policy(&client,&request,7,&serial,640,400)&&client.ime==request.count);
 request.count=KG_IME_COMPOSING;assert(kg_validate(&request,344,200)==-22);
 request.operation=KG_NOTIFY;request.count=KG_NOTICE_CANCELLED+1;assert(kg_validate(&request,344,200)==-22);
 request.count=KG_NOTICE_COPIED;assert(!kg_policy(&client,&request,7,&serial,640,400));
 request.operation=KG_CLOSE;assert(!kg_policy(&client,&request,7,&serial,640,400));assert(!client.token&&!client.count&&!client.edit_pending);
 request.operation=KG_POLL;assert(kg_policy(&client,&request,7,&serial,640,400)==-116);
 open_window();assert(kg_policy(&client,&request,8,&serial,800,600)==2);assert(client.generation==8&&request.token==2&&!client.ime);
 request=(KgRequest){.version=1,.size=sizeof request,.operation=KG_SUBSCRIBE,.token=2,.count=KG_CAP_SUPPORTED};
 assert(!kg_policy(&client,&request,8,&serial,800,600));client.count=client.head=0;
 e=(KgEvent){.type=KG_KEY,.key=259,.control=KG_MOD_SHIFT};kg_enqueue(&client,&e);assert(client.event[0].control==KG_MOD_SHIFT);
 request.count=KG_CAP_ALL;assert(!kg_policy(&client,&request,8,&serial,800,600));client.count=client.head=0;kg_enqueue(&client,&e);assert(client.event[0].control==0);
 return 0;
}
