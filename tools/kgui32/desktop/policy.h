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
/* Slot numbers and task counts range from 0 to 256. */
static inline unsigned task_digits(char *out,unsigned n){
 unsigned i=0;
 if(n>=100)out[i++]='0'+n/100;
 if(n>=10)out[i++]='0'+n/10%10;
 out[i++]='0'+n%10;out[i]=0;return i;
}
static inline void task_ratio(char *out,unsigned used,unsigned total){
 unsigned n=task_digits(out,used);out[n]='/';task_digits(out+n+1,total);
}
static inline int task_active(const Scene *s,int slot){
 return s->active==slot+2||(s->active>=2&&s->task[s->active-2].task_group==(unsigned)slot+1);
}
enum { VISIBLE_PARTS=16, CHILD_BORDER=4, CHILD_TITLE=30 };
unsigned visible_fragments(const Rect *,unsigned,Rect,Rect *);
Rect child_bounds(const GuiWindow *,Rect,int,int);
#endif
