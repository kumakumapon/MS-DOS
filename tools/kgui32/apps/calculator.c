/* Reuse the existing fixed-decimal calculator without its 16-bit UI/driver. */
#include "stats.h"
#include "../../window/utilities.h"
#include "../sdk/menu.h"
#include "../sdk/widgets.h"
#include "ui-calculator.h"
static const KmItem app_menu[]={
 {"Memory add",KG_KEY,CALC_PLUS,0},
 {"Memory subtract",KG_KEY,CALC_MINUS,0},
 {"Memory recall",KG_KEY,CALC_MR,0},
 {"Memory clear",KG_KEY,CALC_MC,0},
 {"Clear calculator",KG_KEY,'c',0},
 {"Close",KG_KEY,'q',0},
};
volatile KgStats calc_stats __attribute__((section(".data.gui_stats")))={.magic=0x3243474b,.version=1};
static Calculator calc;
static const unsigned short keys[]={'7','8','9','/','4','5','6','*','1','2','3','-','0','.','=','+','c',CALC_CE,CALC_SIGN,'%'};
static KwPanel pad;
static unsigned keypad;
static int draw(void){
 unsigned w=kg_width(),h=kg_height();kg_begin();
 unsigned large=kg_large_text(),top=large?48:40;
 kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 kg_rect(8,6,w-16,top-10,DESKTOP_COLOR_PAPER);
 kg_rect(8,6,3,top-10,calc.error?DESKTOP_COLOR_DANGER_BUTTON:DESKTOP_COLOR_ACCENT);
 kw_readable(16,large?7:13,calc_text(&calc),w-50,DESKTOP_COLOR_INK);
 if(calc.memory)kg_text(w-24,13,"M",DESKTOP_COLOR_ACCENT);
 static const char labels[][4]={"7","8","9","/","4","5","6","*","1","2","3","-","0",".","=","+","C","CE","+/-","%"};
 KwRect grid={8,top,w-16,h-top-4};kw_reset(&pad);
 KwNode buttons[sizeof keys/sizeof *keys];
 for(unsigned i=0;i<sizeof keys/sizeof *keys;i++){
  unsigned role=keys[i]=='c'?KW_DANGER:keys[i]=='='||i%4==3?KW_PRIMARY:KW_SECONDARY;
  buttons[i]=(KwNode)KW_ACTION(keys[i],labels[i],role,0);
 }
 const KwNode keypad_grid=KW_GRID(4,0,buttons);
 KW_STRIP(&pad,grid,&keypad_grid);
 if(kw_paint(&pad))return -22;
 int e=kg_present();calc_stats.error=e<0?-e:0;if(!e)calc_stats.frames++;
 calc_stats.width=w;calc_stats.height=h;calc_stats.mode=calc.error;
 const char *s=calc_text(&calc);unsigned negative=*s=='-',value=0;if(negative)s++;for(;*s>='0'&&*s<='9';s++)value=value*10+*s-'0';calc_stats.value=negative?0u-value:value;return e;
}
int main(int argc,char **argv){
 kg_menu(app_menu,sizeof app_menu/sizeof *app_menu);
 kg_menu_labels(ku_labels,sizeof ku_labels/sizeof *ku_labels);
 int token=kg_open("Calculator",328,200);if(token<0){calc_stats.error=-token;return 1;}calc_stats.token=token;calc_init(&calc);
 kg_subscribe(KG_INPUT_TAB|KG_INPUT_MODIFIERS);
 if(draw()<0)return 2;
 if(argc>1&&same(argv[1],"fault"))*(volatile unsigned *)0x10000=1;
 for(;;){
  KgEvent event;int got=kg_poll(&event);if(got<0){calc_stats.error=-got;return 3;}calc_stats.heartbeat++;
  int dirty=0;
  if(got){calc_stats.events++;
   if(event.type==KG_KEY){
    calc_stats.keys++;if(event.key=='q'||event.key=='Q')break;
    /* Plain Enter evaluates a typed expression. Tab starts at the next
     * key after 7, as on the original keypad. */
    if(event.key==9&&!pad.focus)pad.focus=keys[0];
    int cmd=kw_panel_event(&pad,&event);
    if(cmd==KW_MOVED){keypad=1;dirty=1;}
    else{
     unsigned k=keypad&&cmd>0?(unsigned)cmd:event.key;
     if(!cmd&&keypad){pad.focus=keypad=0;dirty=1;}
     dirty|=calc_key(&calc,k);
    }
   }
   if(event.type==KG_MOUSE){
    int cmd=kw_panel_event(&pad,&event);
    if(cmd>0){calc_stats.clicks++;keypad=0;pad.focus=0;dirty=calc_key(&calc,cmd);}
   }
   if(event.type==KG_RESIZE)dirty=1;
  }
  if(dirty||calc_stats.error==22)draw();
  k32_wait(K32_WAIT_TIME,30);
 }
 return kg_close()?4:0;
}
