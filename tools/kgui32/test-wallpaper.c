#include <assert.h>
#include <stdlib.h>
#include <string.h>
/* Exercise the identical loader on the host, replacing only CPL3 calls. */
#define K32_EXTENDED_SDK_H
#include "desktop/state-policy.h"
#include "sdk/bitmap.h"
static KgPreferences preferences;
static unsigned size,at,opens,closes,live,fail_alloc,short_read,fail_close;
static u8 source[54+KG_BITMAP_PIXELS*3];
static u16 pixels[KG_BITMAP_PIXELS];
static void *k32_alloc(unsigned n){
 if(fail_alloc==live+1)return 0;
 live++;return malloc(n);
}
static void k32_free(void *p){assert(live&&p);free(p);live--;}
int k32_io_open(const char *name,unsigned variant,unsigned *bytes){
 assert(!strcmp(name,"WALL.BMP")&&!variant);
 if(!size)return -2;
 opens++;at=0;*bytes=size;return 31;
}
int k32_io_close(unsigned fd){assert(fd==31);closes++;return fail_close?-5:0;}
int k32_io_read(unsigned fd,void *dst,unsigned bytes){
 assert(fd==31&&bytes<=4096&&at+bytes<=sizeof source);
 if(short_read&&at)return bytes-1;
 memcpy(dst,source+at,bytes);at+=bytes;return bytes;
}
#include "desktop/wallpaper.inc"
int main(void){
 K32Io request={.operation=K32_IO_OPEN,.name=KG_WALL_FILE};
 assert(gui_state_request(&request));
 request.flags=1;assert(!gui_state_request(&request));
 request.flags=0;request.operation=K32_IO_BEGIN;assert(!gui_state_request(&request));
 strcpy(request.name,KG_LAYOUT_FILE);assert(gui_state_request(&request));
 request.operation=K32_IO_OPEN;strcpy(request.name,"WALL2.BMP");assert(!gui_state_request(&request));
 memset(request.name,'X',sizeof request.name);assert(!gui_state_request(&request));
 for(unsigned i=0;i<KG_BITMAP_PIXELS;i++)pixels[i]=(u16)i;
 size=kg_bmp_encode(pixels,KG_BITMAP_WIDTH,KG_BITMAP_HEIGHT,source,sizeof source);
 assert(size==sizeof source);
 load_wallpaper();assert(!opens);
 preferences.wallpaper=KG_WALL_BMP;load_wallpaper();
 assert(live==1&&at==size&&wall_info.width==KG_BITMAP_WIDTH&&wall_info.height==KG_BITMAP_HEIGHT);
 assert(!memcmp(wall_pixels,pixels,sizeof pixels));
 preferences.theme=KG_THEME_CONTRAST;load_wallpaper();assert(!wall_pixels&&!live&&opens==1);
 preferences.theme=KG_THEME_CLASSIC;
 for(fail_alloc=1;fail_alloc<=2;fail_alloc++){load_wallpaper();assert(!live&&!wall_pixels);}
 fail_alloc=0;short_read=1;load_wallpaper();assert(!live&&!wall_pixels&&at==4096);
 short_read=0;fail_close=1;load_wallpaper();assert(!live&&!wall_pixels);
 fail_close=0;source[0]=0;load_wallpaper();assert(!live&&!wall_pixels);
 size=KG_BITMAP_FILE_BYTES+1;load_wallpaper();assert(!live&&!wall_pixels&&!at);
 size=0;load_wallpaper();assert(!live&&!wall_pixels&&opens==closes);
 return 0;
}
