#include "policy.h"

Rect child_bounds(const GuiWindow *root,Rect relative,int width,int height){
 if(!root->open||root->hidden)return (Rect){0};
 int w=relative.w+2*CHILD_BORDER,h=relative.h+CHILD_TITLE+CHILD_BORDER;
 int x=limit(root->r.x+relative.x,8,width-w-8);
 int y=limit(root->r.y+relative.y,40,height-h-40);
 return (Rect){x,y,w,h};
}

/* Overflow leaves the caller's previous visible region intact for overdraw. */
unsigned visible_fragments(const Rect *parts,unsigned count,Rect cover,Rect *next){
 unsigned used=0;
 for(unsigned k=0;k<count;k++){
  Rect fragments[4];
  unsigned n=scene_subtract(parts[k],cover,fragments);
  if(n>VISIBLE_PARTS-used)return VISIBLE_PARTS+1;
  for(unsigned f=0;f<n;f++)next[used++]=fragments[f];
 }
 return used;
}
