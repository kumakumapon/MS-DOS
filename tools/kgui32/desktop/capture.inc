/* Recompose the visible desktop without the hardware cursor. BMP scanlines
 * run bottom up. Keep the existing strip budget even for 800x600 RGB565. */
static u8 bmp_buffer[4096];
static void bmp32(unsigned at,u32 value){
 for(unsigned i=0;i<4;i++)bmp_buffer[at+i]=value>>(8*i);
}
static int bmp_write(K32Io *tx,unsigned n){
 int written=k32_io_write(tx,bmp_buffer,n);
 return written==(int)n?0:written<0?written:-28;
}
static int write_capture(K32Io *tx,Rect area){
 unsigned row=area.w*info.bpp,stride=(row+3)&~3u,offset=info.bpp==1?1078:66;
 for(unsigned i=0;i<offset;i++)bmp_buffer[i]=0;
 bmp_buffer[0]='B';bmp_buffer[1]='M';
 bmp32(2,offset+stride*area.h);bmp32(10,offset);bmp32(14,40);
 bmp32(18,area.w);bmp32(22,area.h);bmp_buffer[26]=1;bmp_buffer[28]=8*info.bpp;
 bmp32(34,stride*area.h);
 if(info.bpp==1){
  for(unsigned i=0;i<256;i++){
   unsigned n=i-16;
   unsigned c=i<16?info.colors[i]:i>=232?kg_desktop_palette[i-232]:
    ((n/36*51)<<16)|((n/6%6*51)<<8)|(n%6*51);
   bmp32(54+i*4,c&0xffffff);
  }
 }else{
  bmp32(30,3);bmp32(54,0xf800);bmp32(58,0x07e0);bmp32(62,0x001f);
 }
 int e=bmp_write(tx,offset);if(e)return e;
 collect_layers();
 unsigned used=0;
 for(int end=area.h;end>0;){
  int h=end>PAINT_ROWS?PAINT_ROWS:end;end-=h;
  clip=tile=(Rect){area.x,area.y+end,area.w,h};tile_pitch=row;
  compose();
  for(int y=h-1;y>=0;y--){
   if(used+stride>sizeof bmp_buffer){
    e=bmp_write(tx,used);if(e)return e;
    used=0;
   }
   kg_transport_copy(bmp_buffer+used,framebuffer+y*row,row);
   for(unsigned i=row;i<stride;i++)bmp_buffer[used+i]=0;
   used+=stride;
  }
 }
 return bmp_write(tx,used);
}
static int save_capture(Rect area){
 char name[]="SHOT000.BMP";
 for(unsigned i=1;i<=999;i++){
  name[4]='0'+i/100;name[5]='0'+i/10%10;name[6]='0'+i%10;
  K32Io tx=k32_io_name(K32_IO_STAT,name);
  int e=k32_io(&tx);if(e<0)return e;
  if(tx.exists)continue;
  e=k32_io_begin(name,&(K32Revision){0},&tx);
  if(e==-17||e==-117)continue;
  if(e<0)return e;
  e=write_capture(&tx,area);
  if(!e)e=k32_io_commit(&tx);
  if(e<0)k32_io_abort(&tx,0);
  else kg_transport_copy(capture_name,name,sizeof name);
  return e;
 }
 return -17;
}
