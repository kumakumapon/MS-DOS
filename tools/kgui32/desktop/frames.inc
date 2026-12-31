static void child_window(ChildWindow *w){
 Rect r=w->bounds;if(!r.w||!in_clip(child_damage(r)))return;
 int active=scene.active==(int)w->owner+2&&tasks[w->owner].child_focus==w->id;
 const KgChromeTheme *t=&kg_chrome_themes[preferences.theme];
 u32 border=style_color(t->edge),shadow=style_color(t->shadow);
 box(r.x+5,r.y+5,r.w,r.h,shadow);
 box(r.x,r.y,r.w,r.h,border);
 style_box(r.x+1,r.y+1,r.w-2,r.h-2,t->face);
 style_box(r.x+1,r.y+1,r.w-2,DESKTOP_TITLE_HEIGHT,active?t->active:t->inactive);
 Rect saved=clip;
 clip=intersect(clip,(Rect){r.x+8,r.y+4,r.w-40,22});
 text(r.x+8,r.y+7,w->title,style_color(active?t->active_ink:t->idle_ink));
 clip=saved;
 if(w->kind!=KG_WINDOW_TOOLTIP){
  chrome_control((Rect){r.x+r.w-26,r.y+4,22,22},KG_ICON_CLOSE);
 }
 client_canvas(w->owner,child_content(w),&w->frame,w->id,&canvas_cache[OWNER_CAPACITY+(w-children)]);
 if(w->kind==KG_WINDOW_NORMAL||w->kind==KG_WINDOW_DIALOG)text(r.x+r.w-11,r.y+r.h-14,"/",color(10));
}
static unsigned paint_layer_count;
static void append_children(unsigned owner){
 for(unsigned level=0;level<3;level++){
  u32 previous=0;
  for(;;){
   ChildWindow *next=0;
   for(unsigned i=0;i<child_capacity;i++){
    ChildWindow *w=&children[i];
    if(w->id&&w->owner==owner&&w->bounds.w&&child_level(w)==level&&w->z>previous&&(!next||w->z<next->z))next=w;
   }
   if(!next)break;
   paint_layers[paint_layer_count++]=(PaintLayer){next->bounds,-1,next};previous=next->z;
  }
 }
}

static void window(int id){
 GuiWindow *w=&scene.window[id];if(!w->open||(w->hidden&&!sampling_window))return;
 int x=w->r.x,y=w->r.y,width=w->r.w,height=w->r.h;
 if(x+width+6<=clip.x||x>=clip.x+clip.w||y+height+6<=clip.y||y>=clip.y+clip.h)return;
 const KgChromeTheme *t=&kg_chrome_themes[preferences.theme];
 u32 shadow=style_color(t->shadow),border=style_color(t->edge);
 box(x+width,y+5,5,height-5,shadow);box(x+5,y+height,width,5,shadow);
 box(x,y,width,1,border);box(x,y+height-1,width,1,border);
 box(x,y+1,1,height-2,border);box(x+width-1,y+1,1,height-2,border);
 box(x+1,y+1,width-2,height-2,id<2?panel():scene.task[id-2].graphical?style_color(t->face):color(2));
 u32 title=scene.active==id?t->active:t->inactive;
 box(x+1,y+1,width-2,DESKTOP_TITLE_HEIGHT,preferences.theme==KG_THEME_CLASSIC?
  tone(scene.active==id?KG_BLUE:KG_RULE):style_color(title));
 char label[8]="DOS 1";
 if(id>=2){
  if(scene.task[id-2].graphical){label[0]='A';label[1]='p';label[2]='p';}
  task_digits(label+4,id-1);
 }
 if(id>=2&&scene.task[id-2].menu){box(x+8,y+3,56,26,color(3));ui_label(x+12,y+9,"Menu",color(0));}
 else {
  u32 fg=style_color(scene.active==id?t->active_ink:t->idle_ink);
  if(id<2)chrome_icon(x+10,y+7,id?KG_ICON_TILE:KG_ICON_BEAR,16,fg);
  ui_label(x+(id>=2?12:34),y+7,id>=2?label:id?"System":"Welcome",fg);
 }
 chrome_control(scene_title_control(w->r,0),KG_ICON_MINIMIZE);
 chrome_control(scene_title_control(w->r,1),id>=2&&tasks[id-2].close_token?KG_ICON_TIMER:KG_ICON_CLOSE);
 if(id>=2){
  Rect saved=clip;
  int title_right=x+width-126;
  if(clip.x+clip.w>title_right)clip.w=title_right>clip.x?title_right-clip.x:0;
  int left=x+72;
  if(width>=288){
   if(in_clip((Rect){left,y+7,16,16}))chrome_icon(left,y+7,window_icon(id-2),16,style_color(scene.active==id?t->active_ink:t->idle_ink));
   left+=22;
  }
  ui_label(left,y+9,scene.task[id-2].graphical?(tasks[id-2].title[0]?tasks[id-2].title:clients[id-2].title):views[id-2].program,style_color(scene.active==id?t->active_ink:t->idle_ink));
  clip=saved;
  chrome_control((Rect){x+width-120,y+2,32,26},KG_ICON_TILE);
  chrome_control((Rect){x+width-84,y+2,32,26},scene.task[id-2].placement==1?KG_ICON_RESTORE:KG_ICON_MAXIMIZE);
  if(scene.task[id-2].graphical)graphical(id-2,x,y,width,height);else terminal(id-2,x,y,width,height);
 }else if(!id)welcome(x,y);
 else system_monitor(x,y);
}
