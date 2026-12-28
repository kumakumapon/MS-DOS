/* The decoder scratch planes are idle during a stroke. Use them as a
 * bounded FIFO of coordinates. Mark on enqueue so each pixel enters once. */
static unsigned tool;
static void flood(unsigned x,unsigned y){
 unsigned w=image.width,n=0;
 u16 from=pixels[y*w+x];
 if(from==0xf81f)return;
 #define PUSH(a,b) do {unsigned xx=(a),yy=(b);if(pixels[yy*w+xx]==from){pixels[yy*w+xx]=0xf81f;candidate[n]=xx;load_backup[n++]=yy;}}while(0)
 PUSH(x,y);
 for(unsigned i=0;i<n;i++){
  x=candidate[i];y=load_backup[i];
  if(x)PUSH(x-1,y);
  if(y)PUSH(x,y-1);
  if(x+1<w)PUSH(x+1,y);
  if(y+1<image.height)PUSH(x,y+1);
 }
 #undef PUSH
}
static void stamp(unsigned x,unsigned y){
 static const u16 letters[]={
  0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf,
  0x2bed,0x6bae,0x3923,0x6b6e,0x79a7,0x79a4,0x396b,0x5bed,0x7497,0x124a,
  0x5bad,0x4927,0x5fed,0x5f7d,0x2b6a,0x6ba4,0x2b7b,0x6bad,0x388e,0x7492,
  0x5b6f,0x5b6a,0x5bfd,0x5aad,0x5a92,0x72a7};
 char text[64];int n=kg_clip_get(text,sizeof text);
 for(int i=0;i<n&&x+3<=image.width&&y+5<=image.height;i++,x+=4){
  unsigned c=(unsigned char)text[i];
  if(c>='a'&&c<='z')c-=32;
  if(c>='0'&&c<='9')c-='0';
  else if(c>='A'&&c<='Z')c=c-'A'+10;
  else continue;
  for(unsigned j=0;j<15;j++)if(letters[c]&(1u<<(14-j)))pixels[(y+j/3)*image.width+x+j%3]=0xf81f;
 }
}
static void stroke(int x,int y){
 if(!painting){backup();lastx=x;lasty=y;painting=1;}
 if(tool>=3){
  if(painting==1){if(tool==3)flood(x,y);else stamp(x,y);painting=2;}
  return;
 }
 if(tool)copy(pixels,undo_pixels,image.width*image.height);
 #define LINE(a,b,c,d) kg_bitmap_line(pixels,image.width,image.height,a,b,c,d,0xf81f)
 if(tool==2){
  LINE(lastx,lasty,x,lasty);LINE(x,lasty,x,y);
  LINE(x,y,lastx,y);LINE(lastx,y,lastx,lasty);
 }else LINE(lastx,lasty,x,y);
 #undef LINE
 if(!tool){lastx=x;lasty=y;}
}
