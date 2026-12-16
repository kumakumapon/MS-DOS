static void app_icon(int x,int y,int action,unsigned fallback){
 static const unsigned char hues[]={KG_BLUE,KG_TEAL,KG_STEEL,KG_VIOLET,KG_BLUE,KG_TEAL,
  KG_VIOLET,KG_SLATE,KG_CORAL,KG_STEEL,KG_CORAL};
 _Static_assert(sizeof hues==ACT_MEMO-ACT_CALCULATOR+1,"app colours");
 _Static_assert(sizeof kg_chrome_icons/8==KG_ICON_CALC+sizeof hues,"app icons");
 const ShellApp *app=shell_app(action);
 unsigned i=app?app->icon:0;
 pad((Rect){x,y,24,24},preferences.theme==KG_THEME_CONTRAST?color(0):tone(app?hues[i]:KG_STEEL));
 chrome_icon(x+4,y+4,app?KG_ICON_CALC+i:fallback,16,color(7));
}
static void launcher(int x,int y){
 for(int i=0;i<(int)launcher_count();i++){
  Rect r=scene_launcher_button(i);r.x+=x;r.y+=y;
  if(!in_clip(r))continue;
  int action=scene_launcher_action(i);
  const ShellApp *app=shell_app(action);
  const char *label=app?(ku_language?app->japanese:app->name):i==LAUNCHER_SEARCH?"Find apps":"Shortcuts";
  int focus=scene.active==0&&scene.launcher_focus==i+1;
  keycap(r,focus?accent():paper(),focus?accent():hairline());
  if(focus)box(r.x+2,r.y+4,3,r.h-8,preferences.theme==KG_THEME_CONTRAST?color(7):tone(KG_GOLD));
  app_icon(r.x+7,r.y+5,action,i==LAUNCHER_SEARCH?KG_ICON_SEARCH:KG_ICON_KEYS);
  label=app?label:KU(label);
  char clipped[20];unsigned n=kt_prefix(label,k32_len(label),(r.w-40)/8);
  for(unsigned j=0;j<n;j++)clipped[j]=label[j];
  clipped[n]=0;text(r.x+37,r.y+9,clipped,focus?color(7):ink());
  if(i==LAUNCHER_SEARCH&&r.w>=190)text(r.x+138,r.y+9,"Ctrl+K",focus?color(7):ink());
 }
 ui_label(x+14,y+LAUNCHER_HINT_Y,scene.action_result<0?"Slots full / error":
  scene.launcher_focus?"Arrows: select  Enter: open  Esc: back":"F2: Select app    F8: Language",ink());
}

static void welcome(int x,int y){
  if(!scene.help){launcher(x,y);return;}
  if(scene.help==LAUNCHER_GALLERY){kgallery_draw(x,y,&gallery_painter);return;}
  ui_label(x+18,y+46,"Keyboard shortcuts",ink());
  for(unsigned i=0;i<2;i++){
   Rect b=scene_launcher_button(i);
   b.x+=x;b.y+=y;
   desktop_button(b,KU(i?"Components":"Back"),DESKTOP_BUTTON_SECONDARY);
  }
  if(scene.help){
   ui_label(x+18,y+124,"F1: Shortcuts   F2: Apps",ink());
   ui_label(x+18,y+150,"Tab: Switch window",ink());
   ui_label(x+18,y+176,"F8: Language   F10: Exit",ink());
   ui_label(x+18,y+202,"G: Components",ink());
   ui_label(x+18,y+228,"Ctrl+Tab: DOS controls",ink());
  }
}
static void system_monitor(int x,int y){
 desktop_button((Rect){x+10,y+30,224,34},KU("Task manager"),DESKTOP_BUTTON_PRIMARY);
 ui_label(x+12,y+72,"Workspaces",ink());
 for(int i=0;i<2;i++)
  desktop_button((Rect){x+10+i*114,y+96,110,48},i?"2":"1",
   scene.space==(unsigned)i?DESKTOP_BUTTON_PRIMARY:DESKTOP_BUTTON_SECONDARY);
 ui_label(x+12,y+154,"Move via Kuma > Desktop",ink());
 desktop_button((Rect){x+10,y+184,224,36},KU("Settings  F9"),DESKTOP_BUTTON_SECONDARY);
}
