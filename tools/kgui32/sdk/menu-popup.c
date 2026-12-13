/* Linked by apps offering grouped commands. A null event draws the menu. */
#include "kgui.h"
#include "menu.h"
#include "ui-menu.h"
static unsigned menu_window;
enum {MENU_WIDTH=344,MENU_HEIGHT=248};
static void close_popup(void){
 if(menu_window)kg_window_destroy(menu_window);
 menu_window=0;
}

static int present(const KmMenu *menu){
 KmMenu page=km_page(menu);
 if(menu_window){
  kg_frame_target(menu_window,MENU_WIDTH,MENU_HEIGHT);
  km_layout(&page,MENU_HEIGHT);km_draw_bar(&page);
  int error=kg_submit_frame();
  kg_frame_default();
  if(!error)return 0;
  close_popup();
  if(error==-116)return -116;
 }
 km_layout(&page,kg_height());km_draw_bar(&page);
 return kg_submit_frame();
}
static void open_popup(const KgEvent *e){
 int caps=kg_capabilities();
 if(caps<0||(caps&(KG_CAP_WINDOWS|KG_CAP_DRAW_V2))!=(KG_CAP_WINDOWS|KG_CAP_DRAW_V2))return;
 /* Reserve the frame before exposing a child. Failure leaves the sheet usable. */
 if(kg_frame_target(0,MENU_WIDTH,MENU_HEIGHT)<0)return;
 kg_frame_default();
 KgWindowSpec spec={.kind=KG_WINDOW_POPUP,.x=e->x+8,.y=e->y+30,
                    .width=MENU_WIDTH,.height=MENU_HEIGHT};
 const char *title=KU("App menu");
 unsigned len=k32_len(title);
 if(len>=sizeof spec.title)return;
 kg_transport_copy(spec.title,title,len);
 int id=kg_window_create(&spec);if(id>0)menu_window=id;
}

static int dispatch(KmMenu *menu,KgEvent *e,unsigned *window){
 if(!e)return present(menu);
 if(*window){
  if(*window!=menu_window)return 0;
  *window=0;
  if(e->type==KG_WINDOW_DISMISSED){
   menu_window=0;
   *e=(KgEvent){.type=KG_KEY,.key=27,.seconds=e->seconds};
  }
 }
 if(menu->enabled&&!menu->open&&e->type==KG_CONTEXT)open_popup(e);
 int handled=km_bar_event(menu,e,menu_window?MENU_HEIGHT:kg_height());
 if(!menu->open)close_popup();
 return handled;
}
void kg_menu_bar(const KmSection groups[2]){
 kg_menu_install(groups,dispatch);
}
