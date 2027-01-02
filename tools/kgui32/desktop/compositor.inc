static void collect_layers(void){
 paint_layer_count=0;
 for(int i=0;i<scene.slots+2;i++){
  int id=scene.order[i];GuiWindow *w=&scene.window[id];
  if(!w->open||w->hidden)continue;
  paint_layers[paint_layer_count++]=(PaintLayer){w->r,id,0};
  if(id>=2)append_children(id-2);
 }
}
static void compose_windows(unsigned first){
 Rect saved=clip,parts[VISIBLE_PARTS],next[VISIBLE_PARTS];
 for(unsigned i=first;i<paint_layer_count;i++){
  PaintLayer *layer=&paint_layers[i];
  Rect area=intersect(saved,child_damage(layer->opaque));
  if(!area.w||!area.h)continue;
  unsigned count=1;parts[0]=area;
  for(unsigned j=i+1;j<paint_layer_count&&count;j++){
   unsigned used=visible_fragments(parts,count,paint_layers[j].opaque,next);
   if(used>VISIBLE_PARTS)break;
   for(unsigned k=0;k<used;k++)parts[k]=next[k];
   count=used;
  }
  for(unsigned k=0;k<count;k++){
   clip=parts[k];
   if(layer->child)child_window(layer->child);else window(layer->root);
  }
 }
 clip=saved;
}
/* The sky, ridges and water are anchored to the whole screen. No extra
 * framebuffer is needed and a small repaint never walks the whole skyline. */
static void dusk(void){
 int h=info.height-32,water=h/10,shore=h-water;
 int scale=info.width==800?2:1,sun=info.width-112*scale,cy=shore-23*scale;
 int end=clip.y+clip.h;
 for(int y=clip.y;y<end;y++){
  int band=y<shore?y*10/shore:5-(y-shore)*4/water;
  if(y>=h)break;
  box(clip.x,y,clip.w,1,tone(KG_SKY+band));
 }
 if(clip.y<140){
  for(int i=0;i<32;i++){
   int x=(i*239+34)%info.width,y=38+(i*i*19+7)%97;
   box(x,y,2,1,tone(KG_MIST));
   if(!(i%5)){box(x-1,y,4,1,tone(KG_MIST));box(x,y-2,1,5,tone(KG_MIST));}
  }
 }
 if(clip.y>=h||end<shore-65*scale)return;
 static const unsigned char disk[]={16,16,16,16,15,15,15,14,14,13,12,11,10,9,7,5};
 for(int i=-15;i<=15;i++){
  int w=disk[i<0?-i:i]*scale;
  box(sun-w,cy+i*scale,w*2,scale,tone(KG_SKY+10));
  if(i==2||i==6)box(sun-w,cy+i*scale,w*2,scale,tone(KG_SKY+9));
 }
 /* Two-pixel steps on an eight-segment skyline, repeated every 256 pixels. */
 static const unsigned char ridge[][9]={{9,29,55,40,26,49,32,22,9},{19,12,6,6,5,21,16,23,19}};
 for(int layer=0;layer<2;layer++){
  const unsigned char *r=ridge[layer];
  u32 shade=tone(KG_SKY+(layer?0:3));
  for(int x=clip.x&~1;x<clip.x+clip.w;x+=2){
   int p=(x-sun+1024+layer*112)/scale,k=(p>>5)&7;
   int rise=(r[k]+(r[k+1]-r[k])*(p&31)/32)*scale;
   if(layer&&rise>14*scale)rise+=((x*41^(x>>3))%5)*scale;
   box(x,shore-rise,2,rise,shade);
  }
 }
 for(int i=0;i<water;i+=3){
  int x=sun+(i*13%17-8)*scale,w=(water-i)*3/4;
  box(x-w/2,shore+i,w,1,tone(KG_SKY+9));
  for(int j=0;j<4;j++){
   int p=(i*137+j*181)%info.width;
   box(p,shore+i,(p%17+4)*scale,1,tone(KG_SKY+4-i*4/water));
  }
 }
}
static void compose(void){
 /* The title fills the top corners. Keep the bottom two rounded rows
  * composited over real window pixels. */
 if(scene.shell_page){
  Rect p=shell_panel(&scene);
  if(clip.x>=p.x&&clip.x+clip.w<=p.x+p.w&&clip.y>=p.y&&clip.y+clip.h<=p.y+p.h-2){
   draw_shell();return;
  }
 }
 /* An opaque root covering this entire band replaces every pixel below.
  * Keep its children and all higher layers in their original order. */
 unsigned first=paint_layer_count;
 while(first){
  PaintLayer *layer=&paint_layers[--first];
  if(!layer->child&&scene_covers(layer->opaque,clip)){
   gui_state.covered_bands++;goto windows;
  }
 }
 unsigned dark=preferences.theme!=KG_THEME_CLASSIC;
 if(wall_pixels)draw_bitmap(wall_pixels,wall_info.width,0,0,wall_info.width,wall_info.height,(Rect){0,0,info.width,info.height},clip);
 else if((preferences.wallpaper==KG_WALL_GRADIENT||preferences.wallpaper==KG_WALL_BMP)&&!dark)dusk();
 else box(clip.x,clip.y,clip.w,clip.h,dark?color(0):rgb(22,50,69));
 if(preferences.wallpaper==KG_WALL_GRID){
  unsigned line=dark?color(4):rgb(40,75,94);
  for(int y=(clip.y+31)&~31;y<clip.y+clip.h;y+=32)box(clip.x,y,clip.w,1,line);
  for(int x=(clip.x+31)&~31;x<clip.x+clip.w;x+=32)box(x,clip.y,1,clip.h,line);
 }
 desktop_shortcuts();
windows:
 compose_windows(first);
 if(in_clip((Rect){0,status_rect.y,scene.width,32}))draw_command_bar();
 draw_taskbar();
 if(scene.preview.w){
  Rect r=scene.preview;
  style_outline(r.x,r.y,r.w,r.h,4,DESKTOP_COLOR_FOCUS);
  style_outline(r.x+4,r.y+4,r.w-8,r.h-8,1,0xffffff);
 }
 draw_notice();draw_shell();
}
static u32 pointer;
static int paint(void){
 sync_children();
 prepare_switcher();
 gui_state.background_damage_skipped=scene.suppressed;
 unsigned cached=0;
 for(int id=0;id<scene.slots&&id<K386_DOS_LIMIT;id++){
  GuiWindow *w=&scene.window[id+2];
  if(!w->open||w->hidden)discard_video(id);
  else if(!video_generation[id]&&views[id].owned&&!views[id].kind)refresh_video(id,&views[id]);
  cached+=video_cache[id]!=0;
 }
 if(!cached){
  unsigned pages=(video_stage?(sizeof *video_stage+4095)/4096:0)+(video_pixel_bytes+4095)/4096;
  if(free_video_scratch())gui_state.scratch_pages+=pages;
 }
 /* Allocations while painting can evict the optional background.
  * Never mutate the current damage list in the middle of a band. */
 if(wall_evicted){wall_evicted=0;scene_damage(&scene,(Rect){0,0,info.width,info.height});}
 u32 position=(u32)scene.mx|(u32)scene.my<<16;
 int cursor_dirty=pointer!=position;
 for(unsigned i=0;i<scene.damage_count&&!cursor_dirty;i++){
  Rect overlap=intersect(scene.damage[i],(Rect){scene.mx,scene.my,16,16});
  cursor_dirty=overlap.w&&overlap.h;
 }
 if(!scene.damage_count&&!cursor_dirty)return 0;
 unsigned started=(unsigned)k32_call(GUI_TICKS,0,0),pixels=0;
 static unsigned resume;
 unsigned deferred=0;
 if(scene.damage_count)collect_layers();
 for(unsigned i=0;i<scene.damage_count;i++){
  Rect r=scene.damage[i];
  for(int y=r.y;y<r.y+r.h;y+=PAINT_ROWS){
   int h=r.y+r.h-y;if(h>PAINT_ROWS)h=PAINT_ROWS;
   clip=tile=(Rect){r.x,y,r.w,h};tile_pitch=r.w*info.bpp;
   compose();
   GuiPresent p={(u32)framebuffer,tile.x,tile.y,tile.w,tile.h,tile_pitch};
   int e=k32_call(GUI_PRESENT,(u32)&p,sizeof p);if(e)return e;
   pixels+=r.w*h;
   /* Finish the next pass even during continuous pointer motion. */
   if(!resume&&!input_pending&&gui_state.frames&&scene.slots>=8&&
      (y+h<r.y+r.h||i+1<scene.damage_count)){
    gui_state.queue_checks++;
    if(k32_call(GUI_EVENT,0,0)>0){
     scene_resume_damage(&scene,i,y+h);
     gui_state.paint_yields++;deferred=1;break;
    }
   }
  }
  if(deferred)break;
 }
 resume=deferred;
 if(cursor_dirty){
  int e=k32_call(GUI_CURSOR,position,pointer);if(e)return e;
  pointer=position;gui_state.cursor_updates++;
 }
 gui_state.cache_bytes=canvas_used;
 if(!pixels){gui_state.presents++;gui_state.frames++;return 0;}
 gui_state.scene_paints++;
 unsigned ended=(unsigned)k32_call(GUI_TICKS,0,0);
 GuiPaintSample sample={(ended-started)&0xffffff,pixels,
                       input_pending?(ended-input_sample)&0xffffff:0,input_pending};
 if(close_feedback_pending&&!deferred){
  if(sample.input>gui_state.close_feedback)gui_state.close_feedback=sample.input;
  close_feedback_pending=0;
 }
 if(input_pending&&sample.input>gui_state.latency_peak){
  gui_state.latency_queue=(input_taken-input_sample)&0xffffff;
  gui_state.latency_work=(started-input_taken)&0xffffff;
  gui_state.latency_paint=sample.elapsed;
  gui_state.latency_source=input_source;
  gui_state.latency_peak=sample.input;
 }
 k32_call(GUI_PERFORMANCE,(u32)&sample,sizeof sample);
 if(!deferred){input_pending=0;scene.damage_count=0;gui_state.presents++;gui_state.frames++;}
 return 0;
}
