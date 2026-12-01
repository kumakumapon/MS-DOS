/* Distribution E2E client. Uses the public SDK and real graphical ownership. */
#include "../sdk/kgui.h"

volatile unsigned window_test[16] __attribute__((section(".data.stats")))={0x32544757,1};
enum { RED=0xe63333, GREEN=0x33cc66, BLUE=0x3355cc };
static unsigned windows[4];

static int pattern(unsigned window,unsigned color){
 int e=kg_frame_target(window,0,0);if(e)return e;
 kg_begin();
 kg_rect(0,0,480,264,0xf4f4f4);
 kg_outline(8,8,88,56,color);
 kg_line(10,12,92,60,color);
 kg_clip(26,76,32,32);
 kg_rect(10,64,64,64,color);
 kg_clip_reset();
 for(int i=0;i<94;i++)kg_rect(116+i%16*10,12+i/16*10,6,6,color);
 kg_gradient(182,86,40,33,0xff0000,0x0000ff);
 kg_round_rect(232,86,40,32,12,color);
 kg_text(8,132,"Variable drawing and clipping",0x112233);
 kg_button(4500,8,154,104,24,"Change title");
 e=kg_present();kg_frame_default();return e;
}

static int make_window(unsigned at,unsigned color){
 KgWindowSpec spec={.kind=KG_WINDOW_NORMAL,.x=28+(int)at*26,.y=18+(int)at*18,
                    .width=480,.height=244,.title="V2 Window A"};
 spec.title[10]='A'+at;
 int id=kg_window_create(&spec);if(id<0)return id;
 windows[at]=id;window_test[4+at]=id;
 return pattern(id,color);
}

int main(int argc,char **argv){
 int e=kg_open("Window SDK v2",400,220);if(e<0)return 1;
 int caps=kg_capabilities();window_test[2]=caps;
 if(caps<0||(caps&(KG_CAP_WINDOWS|KG_CAP_DRAW_V2))!=(KG_CAP_WINDOWS|KG_CAP_DRAW_V2))return 2;
 kg_subscribe(KG_CAP_SUPPORTED);
 if(argc==2){
  unsigned foreign=0;
  for(const char *p=argv[1];*p>='0'&&*p<='9';p++)foreign=foreign*10+*p-'0';
  window_test[11]=kg_window_destroy(foreign);
  kg_begin();kg_text(8,8,"Other owner",0x112233);kg_present();
 }else if((e=pattern(0,RED))||(e=make_window(0,GREEN))||(e=make_window(1,BLUE))){
  window_test[15]=-e;return 3;
 }
 window_test[1]=2;
 for(;;){
  KgEvent event;
  e=kg_poll(&event);if(e<0)return 4;
  if(e){
   unsigned window=kg_event_window();
   window_test[8]=window;window_test[9]=event.type;
   if(event.type==KG_QUIT)break;
   if(event.type==KG_MOUSE&&(event.key&1)&&event.control==4500&&window){
    KgWindowSpec spec={.kind=KG_WINDOW_NORMAL,.x=52,.y=44,.width=480,.height=244,.title="Renamed window"};
    window_test[12]=kg_window_set(window,&spec);
   }
   if(event.type==KG_KEY&&event.key=='b'){
    kg_frame_target(0,0,0);kg_begin();kg_line(5000,4,8,10,GREEN);
    window_test[10]=kg_present();kg_frame_default();
   }
   if(event.type==KG_KEY&&event.key=='p'){
    for(unsigned i=2;i<4;i++)if(!windows[i]){
     e=make_window(i,i==2?RED:GREEN);
     if(e){window_test[15]=-e;break;}
    }
   }
   if(event.type==KG_KEY&&event.key=='c'){
    unsigned old=windows[0];
    for(unsigned i=0;i<4;i++)if(windows[i]){kg_window_destroy(windows[i]);windows[i]=0;}
    window_test[13]=kg_window_destroy(old);window_test[1]=3;
   }
  }
  k32_wait(K32_WAIT_TIME,16);
 }
 return kg_close()?5:0;
}
