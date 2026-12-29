/* Only retain the decoded RGB565 surface. The source may be a bottom-up,
 * indexed or padded BMP, so use the same bounded decoder as Images. */
static u16 *wall_pixels;
static KgBmp wall_info;

static int discard_wallpaper(void){
 if(!wall_pixels)return 0;
 k32_free(wall_pixels);wall_pixels=0;
 return 1;
}
static void load_wallpaper(void){
 discard_wallpaper();
 if(preferences.wallpaper!=KG_WALL_BMP||preferences.theme==KG_THEME_CONTRAST)return;
 unsigned bytes;
 int file=k32_io_open(KG_WALL_FILE,0,&bytes);
 if(file<0)return;
 u8 *data=bytes>=54&&bytes<=KG_BITMAP_FILE_BYTES?k32_alloc(bytes):0;
 unsigned used=0;
 while(data&&used<bytes){
  unsigned chunk=bytes-used;
  if(chunk>4096)chunk=4096;
  if(k32_io_read(file,data+used,chunk)!=(int)chunk)break;
  used+=chunk;
 }
 int closed=k32_io_close(file);
 if(!data)return;
 if(!closed&&used==bytes&&!kg_bmp_header(data,bytes,bytes,&wall_info)){
  unsigned pixels=wall_info.width*wall_info.height;
  wall_pixels=k32_alloc(pixels*sizeof *wall_pixels);
  if(wall_pixels&&kg_bmp_decode(data,bytes,&wall_info,wall_pixels,pixels))discard_wallpaper();
 }
 k32_free(data);
}
