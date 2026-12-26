/* Optional HDD package. Seconds come from the desktop's civil clock. */
#include "../sdk/kgui.h"
#include "ui-timer.h"
static unsigned duration=300,left=300,running;
static void paint(void){
 unsigned w=kg_width(),h=kg_height(),step=(w-16)/4;
 char clock[]="00:00";
 clock[0]+=left/600;clock[1]+=left/60%10;clock[3]+=left/10%6;clock[4]+=left%10;
 kg_begin();kg_rect(0,0,w,h,0xf5f8fc);
 kg_rect(8,8,w-16,52,left?0x153655:0x136c53);
 kg_text_double((w-80)/2,18,clock,0xffffff);
 kg_rect(8,60,(w-16)*left/duration,4,0x1895af);
 kg_label(12,76,!left?"Time is up":running?"Counting down":"Adjust with - / +",0x173854);
 kg_button('-',8,100,step-3,32,"-1m");
 kg_button('+',8+step,100,step-3,32,"+1m");
 kg_button_color('s',8+step*2,100,step-3,32,KU(running?"Pause":"Start"),0x11599e);
 kg_button('r',8+step*3,100,step,32,"Reset");
 kg_present();
}
int main(void){
 if(kg_open("Timer",352,152)<0)return 1;
 unsigned last=~0u;
 for(;;){
  KgEvent e;int n=kg_poll(&e);if(n<0)return 2;
  int dirty=n||last==~0u;
  if(running&&e.seconds!=last){
   unsigned dt=(86400+e.seconds-last)%86400;
   if(dt<43200)left=dt>=left?0:left-dt;
   if(!left)running=0;
   dirty=1;
  }
  last=e.seconds;
  unsigned key=!n?0:e.type==KG_KEY?e.key:e.type==KG_MOUSE&&(e.key&1)?e.control:0;
  if(key=='q'||key=='Q')break;
  if(key=='r'||key=='R'){running=0;left=duration;}
  if(!running&&(key=='+'||key=='-')){
   if(key=='+'&&duration<5940)duration+=60;
   if(key=='-'&&duration>60)duration-=60;
   left=duration;
  }
  if(key=='s'||key=='S'||key==13||key==' '){if(!left)left=duration;running^=1;}
  if(dirty)paint();
  k32_wait(K32_WAIT_TIME,100);
 }
 return kg_close()?3:0;
}
