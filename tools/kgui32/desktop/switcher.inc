/* One snapshot per visible switch card. Render the root into the existing
 * tile buffer before any damage is composed, so occlusion and the switcher
 * itself never leak into the sample. Do not allocate full-size surfaces. */
enum { SAMPLE_W=160,SAMPLE_H=82 };
static struct {
 int id,w,h;
 unsigned generation;
} samples[SHELL_ROWS];
static u8 *sample_pixels;
static u8 *sample_row(unsigned card,unsigned y){
 return sample_pixels+(card*SAMPLE_H+y)*SAMPLE_W*info.bpp;
}
static void sample_window(unsigned card,int id){
 Rect r=scene.window[id].r;
 int w=SAMPLE_W,h=w*r.h/r.w;
 if(h>SAMPLE_H){h=SAMPLE_H;w=h*r.w/r.h;}
 samples[card].w=w;samples[card].h=h;
 Rect saved_clip=clip,saved_tile=tile;
 unsigned pitch=tile_pitch;
 sampling_window=1;
 for(int y=0,row=0;y<r.h;y+=PAINT_ROWS){
  int rows=r.h-y>PAINT_ROWS?PAINT_ROWS:r.h-y;
  clip=tile=(Rect){r.x,r.y+y,r.w,rows};tile_pitch=r.w*info.bpp;
  window(id);
  for(;row<h;row++){
   int source=row*r.h/h;
   if(source>=y+rows)break;
   const u8 *src=pixel(r.x,r.y+source);
   u8 *dst=sample_row(card,row);
   for(int col=0;col<w;col++){
    int x=col*r.w/w;
    if(info.bpp==1)dst[col]=src[x];
    else ((u16 *)dst)[col]=((const u16 *)src)[x];
   }
  }
 }
 sampling_window=0;clip=saved_clip;tile=saved_tile;tile_pitch=pitch;
}
static void prepare_switcher(void){
 if(scene.shell_page!=SHELL_SWITCH){
  if(sample_pixels){k32_free(sample_pixels);sample_pixels=0;}
  return;
 }
 if(!scene.damage_count&&!sample_pixels)return;
 if(!sample_pixels){
  sample_pixels=k32_alloc(SHELL_ROWS*SAMPLE_W*SAMPLE_H*info.bpp);
  if(!sample_pixels)return; /* Keep labels and navigation under memory pressure. */
  for(unsigned i=0;i<SHELL_ROWS;i++)samples[i].id=-1;
 }
 /* Publish navigation immediately. Under load render one thumbnail per
  * pass, selected first. Later timer paints also visit pending cards. */
 unsigned rendered=0;
 for(unsigned n=0;n<SHELL_ROWS;n++){
  unsigned i=(scene.shell_selected-scene.shell_top+n)%SHELL_ROWS;
  int id=shell_item(&scene,scene.shell_top+i);
  unsigned generation=id>=2?views[id-2].generation:0;
  if(samples[i].id==id&&samples[i].generation==generation)continue;
  if(id>=0&&scene.slots>=8&&rendered){
   if(samples[i].id>=0)scene_damage(&scene,switch_card(i));
   samples[i].id=-1;continue;
  }
  samples[i].id=id;samples[i].generation=generation;
  if(id>=0){sample_window(i,id);rendered++;}
  scene_damage(&scene,switch_card(i));
 }
}
static void draw_switcher(void){
 ui_label(20,66,"Alt+Tab / Enter",ink());
 if(shell_count(&scene)>SHELL_ROWS)button(224,62,88,"Next page");
 for(unsigned i=0;i<SHELL_ROWS;i++){
  unsigned at=scene.shell_top+i;
  int id=shell_item(&scene,at);
  if(id<0)break;
  Rect r=switch_card(i);
  if(!in_clip(r))continue;
  int selected=at==scene.shell_selected;
  u32 fg=selected?color(7):ink();
  keycap(r,selected?accent():paper(),selected?accent():hairline());
  box(r.x+4,r.y+4,r.w-8,86,tone(KG_STEEL));
  if(sample_pixels&&samples[i].id==id){
   int w=samples[i].w,h=samples[i].h;
   Rect image={r.x+(r.w-w)/2,r.y+4+(86-h)/2,w,h};
   Rect part=intersect(image,clip);
   if(part.w>0)for(int y=part.y;y<part.y+part.h;y++)
    kg_transport_copy(pixel(part.x,y),sample_row(i,y-image.y)+(part.x-image.x)*info.bpp,part.w*info.bpp);
  }
  if(scene.window[id].hidden)chrome_icon(r.x+7,r.y+7,KG_ICON_MINIMIZE,16,color(7));
  const char *label=id==0?"Welcome":id==1?"System":scene.task[id-2].graphical?
   (tasks[id-2].title[0]?tasks[id-2].title:clients[id-2].title):views[id-2].program;
  if(!*label)label="DOS Shell";
  if(id<2)label=KU(label);
  Rect saved=clip;
  clip=intersect(r,clip);
  if(preferences.large)text_double(r.x+6,r.y+91,label,fg);
  else text(r.x+8,r.y+99,label,fg);
  clip=saved;
 }
}
