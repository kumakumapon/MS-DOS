#include "stats.h"
#include "../sdk/stopwatch.h"
static KmStopwatch stopwatch;static unsigned watch;
#include "../sdk/menu.h"
#include "../sdk/widgets.h"
#include "ui-clock.h"
static KwPanel controls;
static const KmItem app_menu[]={
 {"12 / 24 hour",KG_KEY,'t',0},
 {"Stopwatch",KG_KEY,'w',0},
 {"Start / stop",KG_KEY,'s',0},
 {"Reset stopwatch",KG_KEY,'r',0},
 {"Close",KG_KEY,'q',0},
};
volatile KgStats clock_stats __attribute__((section(".data.gui_stats")))={.magic=0x324b474b,.version=1};
static void two(char *p,unsigned v){p[0]='0'+v/10;p[1]='0'+v%10;}
static int draw(unsigned seconds){
 unsigned w=kg_width(),h=kg_height(),hour=seconds/3600;char text[12]="00:00:00";
 if(watch){seconds=stopwatch.elapsed;hour=seconds/3600;}
 else if(clock_stats.mode){hour%=12;if(!hour)hour=12;}
 two(text,hour);two(text+3,seconds/60%60);two(text+6,seconds%60);
 if(!watch&&clock_stats.mode){text[8]=' ';text[9]=seconds/3600>=12?'P':'A';text[10]='M';}
 unsigned cells=!watch&&clock_stats.mode?11:8;
 kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 kg_rect(12,10,w-24,50,0x182c46);
 kg_rect(12,10,4,50,DESKTOP_COLOR_PRIMARY_BUTTON);
 kg_text_double((w-16*cells)/2,19,text,DESKTOP_COLOR_ON_ACCENT);
 kw_label(16,78,watch?(stopwatch.running?"Stopwatch / running":"Stopwatch / stopped"):"PC-98 / DOS wall clock",(w-148)/8,DESKTOP_COLOR_INK);
 kw_reset(&controls);
 kw_add(&controls,(KwRect){(int)w-124,68,112,36},'w',KU(watch?"Clock":"Watch"),KW_SECONDARY,0);
 KwRect row={12,112,w-24,36};
 const KwNode buttons[]={
  KW_ACTION(watch?'s':'t',watch?(stopwatch.running?"Stop":"Start"):clock_stats.mode?"24-hour":"12-hour",KW_PRIMARY,0),
  KW_ACTION(watch?'r':'q',watch?"Reset":"Close",KW_SECONDARY,0),
  KW_ACTION('q',"Close",KW_SECONDARY,0)
 };
 unsigned count=watch?3:2;
 const KwNode actions={.children=buttons,.columns=count,.count=count};
 KW_STRIP(&controls,row,&actions);
 if(kw_paint(&controls))return -22;
 kg_menu_state(watch?31:19,(watch?2u:0u)|(stopwatch.running?4u:0u));
 int e=kg_present();clock_stats.error=e<0?-e:0;if(!e)clock_stats.frames++;
 clock_stats.width=w;clock_stats.height=h;clock_stats.seconds=seconds;clock_stats.value=stopwatch.elapsed;clock_stats.reserved[0]=watch;clock_stats.reserved[1]=stopwatch.running;return e;
}
int main(int argc,char **argv){
 controls.focus='w';
 kg_menu(app_menu,sizeof app_menu/sizeof *app_menu);
 kg_menu_labels(ku_labels,sizeof ku_labels/sizeof *ku_labels);
 int token=kg_open("Clock",328,160);if(token<0){clock_stats.error=-token;return 1;}clock_stats.token=token;unsigned previous=~0u;int system_time=-1;
 kg_subscribe(KG_INPUT_TAB|KG_INPUT_MODIFIERS);
 for(;;){
  KgEvent event;int got=kg_poll(&event);if(got<0){clock_stats.error=-got;return 2;}clock_stats.heartbeat++;
  unsigned elapsed=stopwatch.elapsed;km_stopwatch_tick(&stopwatch,event.seconds);
  int dirty=elapsed!=stopwatch.elapsed;unsigned k=0;
  if(got){clock_stats.events++;
   if(event.type==KG_KEY){k=event.key;clock_stats.keys++;}
   if(event.type==KG_MOUSE&&(event.key&1))clock_stats.clicks++;
   int cmd=kw_panel_event(&controls,&event);
   if(cmd==KW_MOVED)dirty=1;
   if(cmd>0)k=cmd;
   if(event.type==KG_RESIZE)dirty=1;
  }
  if(k=='q'||k=='Q')break;
  if(k=='t'||k=='T'){clock_stats.mode^=1;dirty=1;}
  if(k=='w'||k=='W'){watch^=1;controls.focus='w';dirty=1;}
  if(k=='s'||k=='S'){stopwatch.running^=1;watch=1;dirty=1;}
  if(k=='r'||k=='R'){stopwatch.elapsed=0;dirty=1;}
  if(previous!=event.seconds){
   int format=kg_ui_format();
   if(format>=0&&((format>>2)&1)!=system_time){system_time=(format>>2)&1;clock_stats.mode=system_time;}
  }
  if(previous!=event.seconds||dirty){previous=event.seconds;int e=draw(previous);if(e==-22)previous=~0u;else if(e<0)return 3;}
  if(argc>1&&same(argv[1],"fault"))*(volatile unsigned *)0x10000=1;
  k32_wait(K32_WAIT_TIME,100);
 }
 return kg_close()?4:0;
}
