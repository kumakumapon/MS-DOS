#ifndef KGUI32_DESKTOP_POLICY_H
#define KGUI32_DESKTOP_POLICY_H
#include "../scene.h"
static inline int point_in(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x-r.x<r.w&&y-r.y<r.h;}
static inline int limit(int n,int low,int high){return n<low?low:n>high?high:n;}
static inline Rect intersect(Rect a,Rect b){
 int x=a.x>b.x?a.x:b.x,y=a.y>b.y?a.y:b.y;
 int right=a.x+a.w<b.x+b.w?a.x+a.w:b.x+b.w;
 int bottom=a.y+a.h<b.y+b.h?a.y+a.h:b.y+b.h;
 return (Rect){x,y,right>x?right-x:0,bottom>y?bottom-y:0};
}
static inline void two_digits(char *out,unsigned n){out[0]='0'+n/10%10;out[1]='0'+n%10;}
static inline int task_active(int active,int slot,unsigned group){
 return active==slot+2||(active>=2&&(group&(1u<<(active-2))));
}
static inline int monitor_row(int y,int slot,int dynamic){
 return dynamic?y+54+slot*18:y+98+slot*24;
}
enum { VISIBLE_PARTS=16, CHILD_BORDER=4, CHILD_TITLE=30 };
unsigned visible_fragments(const Rect *,unsigned,Rect,Rect *);
Rect child_bounds(const GuiWindow *,Rect,int,int);
#endif
