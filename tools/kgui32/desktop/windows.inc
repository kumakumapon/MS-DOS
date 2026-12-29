static Rect child_content(const ChildWindow *w){
 return (Rect){w->bounds.x+CHILD_BORDER,w->bounds.y+CHILD_TITLE,w->relative.w,w->relative.h};
}
static Rect child_damage(Rect r){
 if(r.w){r.w+=5;r.h+=5;}
 return r;
}
static ChildWindow *find_child(unsigned id,unsigned owner){
 if(id)for(unsigned i=0;i<child_capacity;i++)if(children[i].id==id&&children[i].owner==owner)return &children[i];
 return 0;
}
static Rect locate_child(const ChildWindow *w){
 return child_bounds(&scene.window[w->owner+2],w->relative,info.width,info.height);
}
static void sync_children(void){
 for(unsigned i=0;i<child_capacity;i++)if(children[i].id){
  ChildWindow *w=&children[i];
  Rect next=locate_child(w);
  int root=(int)w->owner+2;
  if(!same_rect(w->bounds,next)||(layers_active!=scene.active&&(layers_active==root||scene.active==root))){
   scene_damage(&scene,child_damage(w->bounds));w->bounds=next;
   scene_damage(&scene,child_damage(next));
  }
 }
 layers_active=scene.active;
 gui_state.layer_focus=scene.active>=2?tasks[scene.active-2].child_focus:0;
}
static void drop_frame(KgDrawFrame *f){
 if(f->front)k32_free(f->front);
 if(f->staging)k32_free(f->staging);
 *f=(KgDrawFrame){0};
}
static void destroy_child(ChildWindow *w){
 unsigned owner=w->owner,id=w->id;
 scene_damage(&scene,child_damage(w->bounds));
 if(tasks[owner].child_focus==id)tasks[owner].child_focus=0;
 if(child_capture==id)child_capture=0;
 drop_canvas(&canvas_cache[OWNER_CAPACITY+(w-children)]);
 drop_frame(&w->frame);*w=(ChildWindow){0};
}
static void drop_child_owner(unsigned owner){
 tasks[owner].title[0]=0;
 for(unsigned i=0;i<child_capacity;i++)if(children[i].id&&children[i].owner==owner)destroy_child(&children[i]);
 drop_canvas(&canvas_cache[owner]);
 drop_frame(&primary_frames[owner]);
}
static unsigned child_min_width(unsigned kind){return kind==KG_WINDOW_DIALOG?328:96;}
static unsigned child_min_height(unsigned kind){return kind==KG_WINDOW_DIALOG?168:48;}
static int window_spec(const KgWindowSpec *spec){
 if(spec->kind<KG_WINDOW_NORMAL||spec->kind>KG_WINDOW_TOOLTIP||kt_cstr(spec->title,sizeof spec->title)<1||
    spec->x < -800||spec->x>800||spec->y < -600||spec->y>600||
    spec->width<child_min_width(spec->kind)||spec->width>info.width-24||
    spec->height<child_min_height(spec->kind)||spec->height>info.height-80-CHILD_TITLE-CHILD_BORDER)return -22;
 return 0;
}
/* Grow the child records, caches and paint scratch together. No child
 * pointer survives a dispatch: capture and focus store window IDs. */
static ChildWindow *grow_children(void){
 unsigned n=child_capacity*2;
 if(n>K386_SLOT_LIMIT*CHILD_PER_OWNER)return 0;
 unsigned first=child_capacity;
 if(resize_layers(OWNER_CAPACITY,n))return 0;
 return children+first;
}
static int configure_child(unsigned owner,const KgV2Header *r,const KgWindowSpec *spec){
 int e=window_spec(spec);if(e)return e;
 ChildWindow *w=find_child(r->window,owner);
 if(r->op==KG_WINDOW_CREATE){
  unsigned count=0;ChildWindow *free=0;
  for(unsigned i=0;i<child_capacity;i++){
   ChildWindow *q=&children[i];
   if(!q->id){if(!free)free=q;continue;}
   if(q->owner!=owner)continue;
   count++;
   if(q->kind==spec->kind&&(q->kind==KG_WINDOW_DIALOG||q->kind==KG_WINDOW_POPUP))return -16;
  }
  if(count>=CHILD_PER_OWNER)return -28;
  if(!free&&!(free=grow_children()))return -8;
  w=free;
  if(++scene.window_serial>0x7fffffffu)scene.window_serial=3;
  w->id=scene.window_serial;w->owner=owner;w->generation=views[owner].generation;w->token=clients[owner].token;w->kind=spec->kind;
 }else if(!w||w->kind!=spec->kind||w->generation!=views[owner].generation||
           w->token!=clients[owner].token)return -116;
 w->relative=(Rect){spec->x,spec->y,(int)spec->width,(int)spec->height};
 w->z=++child_z;
 kg_transport_copy(w->title,spec->title,sizeof w->title);
 if(w->kind!=KG_WINDOW_TOOLTIP)tasks[owner].child_focus=w->id;
 scene_damage(&scene,child_damage(w->bounds));
 return r->op==KG_WINDOW_CREATE?(int)w->id:0;
}
static void cancel_frame(KgDrawFrame *f){
 if(f->staging)k32_free(f->staging);
 f->staging=0;f->total=f->received=0;
}
static int frame_request(KgDrawFrame *f,const KgV2Header *r,const u8 *data,unsigned bytes){
 if(r->op==KG_DRAW_PART){
  if(!f->staging||r->value!=f->received||!bytes||bytes>f->total-f->received){cancel_frame(f);return -22;}
  kg_transport_copy(f->staging+f->received,data,bytes);f->received+=bytes;return 0;
 }
 if(bytes)return -22;
 if(r->op==KG_DRAW_START){
  cancel_frame(f);
  if(!r->value||r->value>KG_V2_FRAME_BYTES||(r->value&3))return -22;
  f->staging=desktop_alloc(r->value);
  if(!f->staging)return -12;
  f->total=r->value;return 0;
 }
 if(r->value)return -22;
 if(r->op==KG_DRAW_CANCEL){cancel_frame(f);return 0;}
 if(r->op!=KG_DRAW_COMMIT)return -22;
 int e=f->staging&&f->received==f->total?kg_draw_validate(f->staging,f->total):-22;
 if(e){cancel_frame(f);return e;}
 if(f->front)k32_free(f->front);
 f->front=f->staging;f->bytes=f->total;f->staging=0;f->total=f->received=0;f->revision++;
 return 0;
}
static int launch_document(const ShellDocument *);
static int window_request(unsigned owner,const KgV2Header *r,unsigned bytes){
 const u8 *data=(const u8 *)(r+1);bytes-=sizeof *r;
 if(r->op==KG_WINDOW_DOCUMENT){
  if(r->window||bytes!=KG_RECENT_PATH||(r->value&~0x3ffu))return -22;
  ShellDocument doc={.volume=r->value&255,.bitmap=r->value>>8};
  kg_transport_copy(doc.path,data,bytes);
  if(!shell_valid_document(&doc))return -22;
  return launch_document(&doc);
 }
 if(r->op==KG_WINDOW_TITLE){
  if((bytes!=32&&bytes!=32+KG_RECENT_PATH)||r->window||r->value||kt_cstr((const char *)data,32)<1)return -22;
  char *path=tasks[owner].session_path;
  if(bytes==32)path[0]=0;
  else {
   ShellDocument d={.bitmap=equal(views[owner].program,"KGIMAGE.EXE")};
   kg_transport_copy(d.path,data+32,KG_RECENT_PATH);
   if((!d.bitmap&&!equal(views[owner].program,"KGEDIT.EXE"))||!shell_valid_document(&d))return -22;
   kg_transport_copy(path,d.path,KG_RECENT_PATH);
  }
  /* A successful Save As during close negotiation changes the snapshot.
   * The snapshot itself is committed only if every client agrees to exit. */
  if(exit_pending&&tasks[owner].snapshot)
   kg_transport_copy(exit_layout.windows[tasks[owner].snapshot-1].path,path,KG_RECENT_PATH);
  kg_transport_copy(tasks[owner].title,data,32);
  scene_window_damage(&scene,owner+2,scene.window[owner+2].r);
  return 0;
 }
 if(r->op==KG_WINDOW_CREATE||r->op==KG_WINDOW_SET){
  if(bytes!=sizeof(KgWindowSpec)||r->value||((r->op==KG_WINDOW_CREATE)!=(!r->window)))return -22;
  return configure_child(owner,r,(const KgWindowSpec *)data);
 }
 ChildWindow *w=find_child(r->window,owner);
 if(r->window&&(!w||w->generation!=views[owner].generation||w->token!=clients[owner].token))return -116;
 if(r->op==KG_WINDOW_DESTROY){
  if(!w||bytes||r->value)return -22;
  destroy_child(w);return 0;
 }
 KgDrawFrame *f=w?&w->frame:&primary_frames[owner];
 int e=frame_request(f,r,data,bytes);
 if(!e&&r->op==KG_DRAW_COMMIT){
  canvas_cache[w?OWNER_CAPACITY+(unsigned)(w-children):owner].dirty=1;
  if(w)scene_window_damage(&scene,owner+2,child_damage(w->bounds));
  else scene_window_damage(&scene,owner+2,scene.window[owner+2].r);
 }
 return e;
}
static int process_mailboxes(void){
 int processed=0;
 static u32 packet[KG_V2_PACKET_BYTES/4];
 for(unsigned id=0;id<(unsigned)scene.slots;id++){
  KgV2Channel *c=(KgV2Channel *)shared.groups[id/KG_CHANNEL_GROUP]+id%KG_CHANNEL_GROUP;
  /* K32HOST publishes the exact byte count last and does not replace a
   * pending request of this owner. A later process may reuse the slot. */
  unsigned bytes=*(volatile u32 *)&c->header.bytes;
  if(!bytes||!views[id].owned||c->header.generation!=views[id].generation||
     !clients[id].token||c->header.token!=clients[id].token)continue;
  KgV2Mailbox owner=c->header;
  int result=-22;
  if(bytes>=sizeof(KgV2Header)&&bytes<=sizeof c->packet&&!(bytes&3)){
   kg_transport_copy(packet,c->packet,bytes);
   if(c->header.ticket!=owner.ticket||c->header.generation!=owner.generation||c->header.token!=owner.token||c->header.bytes!=bytes)continue;
   result=window_request(id,(const KgV2Header *)packet,bytes);
  }
  if(c->header.ticket==owner.ticket&&c->header.generation==owner.generation&&c->header.token==owner.token){
   c->header.result=result;
   __asm__ volatile("":::"memory");
   *(volatile u32 *)&c->header.bytes=0;
   processed=1;
  }
 }
 return processed;
}
