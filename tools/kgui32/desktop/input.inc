typedef struct {unsigned valid,owner,window,token,ticks;int x,y;} ClickTarget;
static ClickTarget last_click;
static unsigned pointer_down;
static void send_mouse(unsigned owner,unsigned window,const GuiEvent *e,KgEvent *event){
 client_event_to(owner,window,event);
 if(!pointer_down||event->type!=KG_MOUSE||!(clients[owner].event.control&KG_INPUT_GESTURES))return;
 unsigned elapsed=(e->ticks-last_click.ticks)&0xffffff;
 int dx=(int)e->x-last_click.x,dy=(int)e->y-last_click.y;
 if(last_click.valid&&last_click.owner==owner&&last_click.window==window&&last_click.token==clients[owner].token&&
    elapsed<=153600&&dx>=-5&&dx<=5&&dy>=-5&&dy<=5){
  event->type=KG_DOUBLE_CLICK;client_event_to(owner,window,event);last_click.valid=0;
 }else last_click=(ClickTarget){1,owner,window,clients[owner].token,e->ticks,e->x,e->y};
}
static void client_mouse(const GuiEvent *e){
 if(e->type!=GUI_BUTTON&&e->type!=GUI_MOTION)return;
 if(capture){unsigned id=capture-1;GuiWindow *w=&scene.window[id+2];
  if(scene.active!=(int)id+2||!w->open||w->hidden||tasks[id].editing||scene.drag||scene.resize||clients[id].token!=capture_token||views[id].generation!=capture_generation)capture=0;
 }
 if(scene.active<2||scene.drag||scene.resize)return;
 unsigned id=capture?capture-1:(unsigned)scene.active-2;
 if(!scene.task[id].graphical||!clients[id].token||tasks[id].editing)return;
 GuiWindow *w=&scene.window[id+2];int x=(int)e->x-w->r.x-8,y=(int)e->y-w->r.y-KG_CLIENT_TOP;
 if(!w->open||w->hidden||(!capture&&(x<0||y<0||x>=w->r.w-16||y>=w->r.h-KG_CLIENT_TRIM)))return;
 Rect canvas=app_canvas(&scene,id);
 x=(int)e->x-canvas.x;y=(int)e->y-canvas.y;
 unsigned flags=clients[id].event.control;
 if(e->type==GUI_MOTION&&(!(flags&KG_INPUT_MOTION)||!capture))return;
 if(e->type==GUI_BUTTON&&(e->buttons&1)&&(flags&KG_INPUT_MOTION)){
  capture=id+1;capture_generation=views[id].generation;capture_token=clients[id].token;
 }
 KgEvent event={.type=e->type==GUI_MOTION?KG_POINTER:KG_MOUSE,.x=x,.y=y,.key=e->buttons};
 KgRequest *r=&clients[id];
 if(primary_frames[id].front)event.control=frame_button(&primary_frames[id],(Rect){0,0,canvas.w,canvas.h},x,y);
 else for(unsigned i=0;i<r->count;i++){KgDraw *d=&r->draw[i];if(d->op==KG_BUTTON&&x>=d->x&&y>=d->y&&x-d->x<d->w&&y-d->y<d->h)event.control=d->id;}
 send_mouse(id,0,e,&event);
 if(!(e->buttons&1))capture=0;
}
/* Secondary windows share their owner's taskbar group. Dialogs and
 * popups stay above the group's ordinary windows. */
static unsigned child_level(const ChildWindow *w){return w->kind==KG_WINDOW_TOOLTIP?2:w->kind-1;}
static ChildWindow *top_child(unsigned owner,unsigned kind,int x,int y,int hit){
 ChildWindow *top=0;
 for(unsigned i=0;i<child_capacity;i++){
  ChildWindow *w=&children[i];
  if(!w->id||w->owner!=owner||!w->bounds.w||w->kind==KG_WINDOW_TOOLTIP||
     (kind&&w->kind!=kind)||(hit&&!point_in(w->bounds,x,y)))continue;
  if(!top||child_level(w)>child_level(top)||(w->kind==top->kind&&w->z>top->z))top=w;
 }
 return top;
}
static void dismiss_child(ChildWindow *w){
 unsigned id=w->id,owner=w->owner;
 destroy_child(w);
 client_event_to(owner,id,&(KgEvent){.type=KG_WINDOW_DISMISSED});
}
static void child_mouse(ChildWindow *w,const GuiEvent *e){
 Rect a=child_content(w);
 int x=(int)e->x-a.x,y=(int)e->y-a.y;
 KgEvent event={.type=e->type==GUI_MOTION?KG_POINTER:KG_MOUSE,.x=x,.y=y,.key=e->buttons,
                .control=frame_button(&w->frame,(Rect){0,0,a.w,a.h},x,y)};
 send_mouse(w->owner,w->id,e,&event);
}
/* Wheel and context actions follow the topmost eligible window under the
 * pointer. A modal also blocks gestures aimed at its owner. */
static void gesture_at(const GuiEvent *e,unsigned type){
 if(scene.shell_page||scene.drag||scene.resize||capture)return;
 if(e->y<32||e->y>=info.height-32||point_in(shell_taskbar(&scene),e->x,e->y)){
  if(type==KG_CONTEXT)shell_context(&scene,-1,e->y);
  return;
 }
 for(int z=scene.slots+1;z>=0;z--){
  int n=scene.order[z];GuiWindow *root=&scene.window[n];
  if(!root->open||root->hidden)continue;
  if(n<2){
   if(!point_in(root->r,e->x,e->y))continue;
   if(type==KG_CONTEXT)shell_context(&scene,n,e->y);
   return;
  }
  unsigned owner=n-2;
  ChildWindow *w=top_child(owner,0,e->x,e->y,1);
  if(!w&&!point_in(root->r,e->x,e->y))continue;
  ChildWindow *modal=top_child(owner,KG_WINDOW_POPUP,0,0,0);
  if(!modal)modal=top_child(owner,KG_WINDOW_DIALOG,0,0,0);
  if(modal&&modal!=w)return;
  Rect area=w?child_content(w):(Rect){root->r.x+8,root->r.y+KG_CLIENT_TOP,root->r.w-16,root->r.h-KG_CLIENT_TRIM};
  if(!point_in(area,e->x,e->y)||!(clients[owner].event.control&KG_INPUT_GESTURES)){
   if(!w&&type==KG_CONTEXT)shell_context(&scene,n,e->y);
   return;
  }
  if(!w)area=app_canvas(&scene,owner);
  if(type==KG_CONTEXT){scene_focus(&scene,n);tasks[owner].child_focus=w?w->id:0;}
  client_event_to(owner,w?w->id:0,&(KgEvent){.type=type,.x=e->x-area.x,.y=e->y-area.y,
   .key=type==KG_WHEEL?(u32)(int)(short)e->key:2});
  return;
 }
 if(type==KG_CONTEXT)shell_context(&scene,-1,e->y);
}
static void child_pointer_update(const GuiEvent *e){
 scene.mx=e->x;scene.my=e->y;scene.buttons=e->buttons;
 capture=0;
}
static int handle_child_event(const GuiEvent *e){
 int active=scene.active-2;
 if(scene.shell_page)return 0;
 sync_children();
 if(e->type==GUI_KEY){
  if(active<0||e->key==281||e->key==289||
     ((e->buttons&KG_MOD_ALT)&&(e->key==9||(e->key>=256&&e->key<=259))))return 0;
  ChildWindow *w=top_child(active,KG_WINDOW_POPUP,0,0,0);
  if(!w)w=top_child(active,KG_WINDOW_DIALOG,0,0,0);
  if(!w)w=find_child(tasks[active].child_focus,active);
  if(!w||!w->bounds.w)return 0;
  if((e->buttons&KG_MOD_ALT)&&e->key==283)dismiss_child(w);
  else client_event_to(active,w->id,&(KgEvent){.type=KG_KEY,.key=e->key,.control=e->buttons&7u});
  return 1;
 }
 if(e->type!=GUI_MOTION&&e->type!=GUI_BUTTON)return 0;
 int x=e->x,y=e->y,down=(e->buttons&1)&&!(scene.buttons&1);
 if(child_swallow){child_pointer_update(e);if(!(e->buttons&1))child_swallow=0;return 1;}
 if(child_capture){
  ChildWindow *w=find_child(child_capture,child_capture_owner);
  if(w&&w->bounds.w&&active==(int)w->owner){
   Rect root=scene.window[w->owner+2].r;
   if(child_pointer==CHILD_DRAG){w->relative.x=x-root.x-child_dx;w->relative.y=y-root.y-child_dy;}
   if(child_pointer==CHILD_RESIZE){
    int width=limit(x-w->bounds.x+child_dx,child_min_width(w->kind),(int)info.width-w->bounds.x-16);
    int height=limit(y-w->bounds.y+child_dy,child_min_height(w->kind),(int)info.height-w->bounds.y-40-CHILD_TITLE-CHILD_BORDER);
    if(width!=w->relative.w||height!=w->relative.h){
     w->relative.w=width;w->relative.h=height;
     client_event_to(w->owner,w->id,&(KgEvent){.type=KG_RESIZE,.width=width,.height=height});
    }
   }
   if(child_pointer==CHILD_INPUT&&(e->type==GUI_BUTTON||(clients[w->owner].event.control&KG_INPUT_MOTION)))child_mouse(w,e);
   child_pointer_update(e);
   if(!(e->buttons&1))child_capture=0;
   return 1;
  }
  child_capture=0;
 }
 if(!down||scene.drag||scene.resize)return 0;
 ChildWindow *popup=active>=0?top_child(active,KG_WINDOW_POPUP,0,0,0):0;
 if(popup&&!point_in(popup->bounds,x,y)){
  dismiss_child(popup);child_swallow=1;child_pointer_update(e);return 1;
 }
 if(y<32||y>=scene.height-32||point_in(shell_taskbar(&scene),x,y))return 0;
 for(int z=scene.slots+1;z>=0;z--){
  int n=scene.order[z];GuiWindow *root=&scene.window[n];
  if(!root->open||root->hidden)continue;
  if(n<2){if(point_in(root->r,x,y))return 0;continue;}
  unsigned owner=n-2;
  ChildWindow *w=top_child(owner,0,x,y,1);
  if(!w&&!point_in(root->r,x,y))continue;
  ChildWindow *modal=top_child(owner,KG_WINDOW_DIALOG,0,0,0);
  if(modal&&w!=modal&&(!w||w->kind!=KG_WINDOW_POPUP)){
   scene_focus(&scene,n);child_swallow=1;child_pointer_update(e);return 1;
  }
  if(!w){
   ChildWindow *focused=find_child(tasks[owner].child_focus,owner);
   if(focused)scene_damage(&scene,child_damage(focused->bounds));
   tasks[owner].child_focus=0;return 0;
  }
  scene_focus(&scene,n);
  w->z=++child_z;tasks[owner].child_focus=w->id;
  Rect r=w->bounds;
  scene_damage(&scene,child_damage(r));
  child_pointer_update(e);
  if(y<r.y+CHILD_TITLE&&x>=r.x+r.w-28){
   dismiss_child(w);child_swallow=1;return 1;
  }
  child_capture=w->id;child_capture_owner=owner;
  child_pointer=CHILD_INPUT;
  if(y<r.y+CHILD_TITLE&&w->kind!=KG_WINDOW_POPUP){
   child_pointer=CHILD_DRAG;child_dx=x-r.x;child_dy=y-r.y;
  }else if(w->kind!=KG_WINDOW_POPUP&&x>=r.x+r.w-12&&y>=r.y+r.h-12){
   child_pointer=CHILD_RESIZE;child_dx=w->relative.w-(x-r.x);child_dy=w->relative.h-(y-r.y);
  }else if(point_in(child_content(w),x,y))child_mouse(w,e);
  return 1;
 }
 return 0;
}
