#include "widgets.h"
#include "text.h"
static unsigned limit(unsigned top,unsigned total,unsigned rows){unsigned max=total>rows?total-rows:0;return top>max?max:top;}
int kw_inside(KwRect r,int x,int y){return x>=r.x&&y>=r.y&&x-r.x<r.w&&y-r.y<r.h;}
/* Reusable for a row, column or nested grid. Share the rounding remainder
 * between cells so both edges line up after an odd-pixel resize. */
KwRect kw_cell(KwRect r,unsigned cols,unsigned rows,unsigned index){
 if(!cols||!rows||index/cols>=rows||r.w<0||r.h<0||
    cols>(unsigned)(r.w+4)/5||rows>(unsigned)(r.h+4)/5)return (KwRect){0};
 unsigned x=index%cols,y=index/cols,w=r.w+4,h=r.h+4;
 unsigned left=x*w/cols,top=y*h/rows;
 return (KwRect){r.x+(int)left,r.y+(int)top,(x+1)*w/cols-left-4,(y+1)*h/rows-top-4};
}
static int index_of(const KwPanel *p,unsigned id){
 for(unsigned i=0;i<p->count;i++)if(p->items[i].id==id)return (int)i;
 return -1;
}
int kw_add(KwPanel *p,KwRect r,unsigned id,const char *label,unsigned role,int disabled){
 if(!id||id>0x7fffffffu||p->count>=KW_PANEL_LIMIT||index_of(p,id)>=0||
    r.x<0||r.y<0||r.w<12||r.h<(label?18:1))return p->error=-22;
 p->items[p->count++]=(KwItem){r,label,id,role,!!disabled,!label};
 return 0;
}
int kw_choice(KwPanel *p,KwRect r,unsigned id,const char *label,unsigned kind,int selected,int disabled){
 if(!label||(kind!=KW_CHECKBOX&&kind!=KW_TAB&&kind!=KW_RADIO&&kind!=KW_SWITCH)||(kind!=KW_TAB&&r.w<36))return p->error=-22;
 return kw_add(p,r,id,label,kind+!!selected,disabled);
}
static int advance(KwPanel *p,int from,int reverse){
 for(unsigned step=0;step<p->count;step++){
  if(reverse)from=from<=0?(int)p->count-1:from-1;
  else from=from+1==(int)p->count?0:from+1;
  if(!p->items[from].disabled){p->focus=p->items[from].id;return KW_MOVED;}
 }
 p->focus=0;return 0;
}
void kw_resolve(KwPanel *p){
 int i=index_of(p,p->focus);
 if(p->focus&&(i<0||p->items[i].disabled))advance(p,i,0);
}
/* Return a control ID, KW_MOVED for navigation, or zero for app input.
 * The compositor supplies mouse IDs. A stale or disabled target is inert. */
int kw_panel_event(KwPanel *p,const KgEvent *e){
 int mouse=e->type==KG_MOUSE&&(e->key&1);
 if(p->error||(!mouse&&e->type!=KG_KEY))return 0;
 if(mouse&&!e->control){
  for(unsigned j=0;j<p->count;j++){
   KwItem *item=&p->items[j];
   if(item->field&&!item->disabled&&kw_inside(item->bounds,e->x,e->y)){p->focus=item->id;break;}
  }
  return 0;
 }
 int i=index_of(p,mouse?e->control:p->focus);
 if(!mouse&&e->key==9)return advance(p,i,e->control&KG_MOD_SHIFT);
 if(i<0||p->items[i].disabled||p->items[i].field)return 0;
 unsigned group=p->items[i].role&~1u;
 if(!mouse&&(group==KW_TAB||group==KW_RADIO)&&(e->key==258||e->key==259)){
  int step=e->key==258?-1:1;
  for(i+=step;i>=0&&(unsigned)i<p->count&&(p->items[i].role&~1u)==group;i+=step){
   if(!p->items[i].disabled)return (int)(p->focus=p->items[i].id);
  }
  return KW_MOVED;
 }
 if(mouse)p->focus=e->control;
 return mouse||e->key==13||e->key==' '?(int)p->focus:0;
}
int kw_slider_event(KwSlider *s,KwPanel *p,unsigned id,const KgEvent *e){
 int i=index_of(p,id);
 if(i<0||p->error||p->items[i].disabled||!p->items[i].field||!s->last||s->last>65535||
    e->type==KG_RESIZE||(e->type==KG_FOCUS&&!e->key)){
  s->dragging=0;return 0;
 }
 if(e->type==KG_KEY&&p->focus==id){
  s->dragging=0;
  switch(e->key){
   case 258:if(s->value)s->value--;break;
   case 259:if(s->value<s->last)s->value++;break;
   case 260:s->value=0;break;
   case 261:s->value=s->last;break;
   default:return 0;
  }
  return 1;
 }
 if(e->type!=KG_MOUSE&&e->type!=KG_POINTER)return 0;
 if(!(e->key&1)){s->dragging=0;return 0;}
 KwRect r=p->items[i].bounds;
 if(e->type==KG_MOUSE)s->dragging=!e->control&&kw_inside(r,e->x,e->y);
 if(!s->dragging||r.w<=12)return 0;
 p->focus=id;
 int offset=e->x-r.x-6,travel=r.w-12;
 s->value=offset<=0?0:offset>=travel?s->last:((unsigned)offset*s->last+travel/2)/travel;
 return 1;
}

void kw_table_layout(KwTable *t,KwRect r,unsigned line_height){
 KwList *l=&t->list;
 l->line_height=line_height?line_height:16;
 l->rows=r.h>0?(unsigned)r.h/l->line_height:0;
 /* Two text commands per row leave room for controls in a legacy frame. */
 if(l->rows>9){l->rows=9;l->line_height=r.h/9;}
 t->body=(KwRect){r.x,r.y,r.w-24,(int)(l->rows*l->line_height)};
 kw_reveal(l);
 t->scroll.r=(KwRect){r.x+r.w-20,r.y,20,(int)(l->rows*l->line_height)};
 t->scroll.total=l->count;t->scroll.rows=l->rows;t->scroll.top=l->top;
}
/* A zero column reapplies the current order after filtering/enumeration. */
void kw_table_sort(KwTable *t,unsigned *order,unsigned column,KwCompare cmp,const void *ctx){
 KwList *l=&t->list;
 if(column){
  t->descending=t->column==column?!t->descending:0;
  t->column=column;
 }
 if(!t->column||!l->count)return;
 unsigned selected=order[l->selected<l->count?l->selected:0];
 for(unsigned i=1;i<l->count;i++){
  unsigned row=order[i],j=i;
  while(j){
   int c=cmp(ctx,order[j-1],row,t->column);
   if(t->descending?c>=0:c<=0)break;
   order[j]=order[j-1];j--;
  }
  order[j]=row;
 }
 for(unsigned i=0;i<l->count;i++)if(order[i]==selected){l->selected=i;break;}
 t->scroll.dragging=0;kw_reveal(l);
}
int kw_table_event(KwTable *t,const KgEvent *e,int focused){
 KwList *l=&t->list;
 if(kw_scroll(&t->scroll,e)){
  l->top=t->scroll.top;
  if(l->selected<l->top||l->selected>=l->top+l->rows)l->selected=l->top;
  return 1;
 }
 if(!focused||!l->rows)return 0;
 return kw_list(l,t->body,e);
}
int kw_focus(KwFocus *f,const KgEvent *e){if(e->type!=KG_KEY||e->key!=9||!f->count)return 0;f->current=(f->current+((e->control&KG_MOD_SHIFT)?f->count-1:1))%f->count;return 1;}
int kw_insert(KwInput *v,const char *s,unsigned n){
 if(v->length>=KW_INPUT_BYTES||n>KW_INPUT_BYTES-1-v->length||!kt_valid(s,n,0))return 0;
 if(!n)return 0;
 for(unsigned i=v->length+1;i>v->cursor;i--)v->text[i+n-1]=v->text[i-1];
 for(unsigned i=0;i<n;i++)v->text[v->cursor+i]=s[i];
 v->cursor+=n;v->length+=n;return 2;
}
int kw_input(KwInput *v,const KgEvent *e){
 if(e->type!=KG_KEY)return 0;
 unsigned k=e->key;
 if(k==258){v->cursor=kt_prev(v->text,v->length,v->cursor);return 1;}
 if(k==259){v->cursor=kt_next(v->text,v->length,v->cursor);return 1;}
 if(k==260){v->cursor=0;return 1;}
 if(k==261){v->cursor=v->length;return 1;}
 if(k==8||k==264){
  unsigned end=v->cursor;
  if(k==8){if(!v->cursor)return 0;v->cursor=kt_prev(v->text,v->length,v->cursor);}
  else if(v->cursor==v->length)return 0;
  else end=kt_next(v->text,v->length,v->cursor);
  unsigned n=end-v->cursor;for(unsigned i=v->cursor;i+n<=v->length;i++)v->text[i]=v->text[i+n];
  v->length-=n;return 2;
 }
 if(k>255)return 0;
 char c=k;return kw_insert(v,&c,1);
}
void kw_reveal(KwList *l){
 if(!l->rows)l->rows=1;
 if(!l->count)l->selected=0;else if(l->selected>=l->count)l->selected=l->count-1;
 if(l->top>l->selected)l->top=l->selected;
 if(l->selected>=l->top+l->rows)l->top=l->selected-l->rows+1;
 l->top=limit(l->top,l->count,l->rows);
}
/* Grid rows reserve one line_height per item, including incomplete rows. */
int kw_list_index(const KwList *list,KwRect area,const KgEvent *e,unsigned columns){
 if(!list->line_height||!kw_inside(area,e->x,e->y)||(columns!=1&&columns!=2))return -1;
 unsigned row=(e->y-area.y)/list->line_height;
 if(columns==2)row=(row&~1u)+(e->x>=area.x+area.w/2);
 if(row>=list->rows||list->top>=list->count||row>=list->count-list->top)return -1;
 return list->top+row;
}
/* A context gesture on empty space must never act on a previous selection. */
int kw_context_row(KwList *list,KwRect area,const KgEvent *e){
 if(e->type==KG_KEY)return e->key==25&&list->selected<list->count;
 int index=kw_list_index(list,area,e,1);
 if(e->type!=KG_CONTEXT||index<0)return 0;
 list->selected=index;return 1;
}
int kw_list(KwList *l,KwRect r,const KgEvent *e){
 if(e->type==KG_MOUSE&&(e->key&1)&&kw_inside(r,e->x,e->y)){
  unsigned i=l->top+(e->y-r.y)/(l->line_height?l->line_height:16);if(i>=l->count)return 0;l->selected=i;return 1;
 }
 if(e->type!=KG_KEY)return 0;
 unsigned n=l->selected,k=e->key;
 if(k==256){if(n)n--;}else if(k==257){if(n+1<l->count)n++;}
 else if(k==260)n=0;else if(k==261)n=l->count?l->count-1:0;
 else if(k==262)n=n>l->rows?n-l->rows:0;
 else if(k==263)n=l->count&&n+l->rows<l->count?n+l->rows:l->count?l->count-1:0;
 else return 0;
 l->selected=n;kw_reveal(l);return 1;
}
/* Scroll position uses total-minus-visible, so the final page reaches EOF. */
int kw_scroll(KwScroll *s,const KgEvent *e){
 if(e->type==KG_WHEEL&&e->y>=s->r.y&&e->y<s->r.y+s->r.h){
  int next=(int)s->top+(int)e->key*3;
  s->top=limit(next<0?0:(unsigned)next,s->total,s->rows);
  return 1;
 }
 if(s->r.h<48||s->r.w<12||!s->rows){s->dragging=0;return 0;}
 if(e->type==KG_FOCUS&&!e->key){int changed=s->dragging;s->dragging=0;return changed;}
 if(e->type==KG_RESIZE){int changed=s->dragging;s->dragging=0;return changed;}
 if(e->type!=KG_MOUSE&&e->type!=KG_POINTER)return 0;
 if(!(e->key&1)){int changed=s->dragging;s->dragging=0;return changed;}
 int track=s->r.h-32,thumb=s->total>s->rows?(int)((unsigned)track*s->rows/s->total):track;
 if(thumb<12)thumb=12;
 if(thumb>track)thumb=track;
 unsigned max=s->total>s->rows?s->total-s->rows:0;
 int travel=track-thumb,pos=max?(int)(s->top*(unsigned)travel/max):0;
 if(s->dragging){
  int n=e->y-s->r.y-16-s->offset;if(n<0)n=0;if(n>travel)n=travel;
  s->top=travel?(unsigned)n*max/(unsigned)travel:0;return 1;
 }
 if(e->type!=KG_MOUSE||!kw_inside(s->r,e->x,e->y))return 0;
 int y=e->y-s->r.y;
 if(y<16){if(s->top)s->top--;}
 else if(y>=s->r.h-16)s->top++;
 else if(y>=16+pos&&y<16+pos+thumb){s->dragging=1;s->offset=y-16-pos;}
 else if(y<16+pos)s->top=s->top>s->rows?s->top-s->rows:0;
 else s->top+=s->rows;
 s->top=limit(s->top,s->total,s->rows);return 1;
}
int kw_button(unsigned id,const KgEvent *e){return e->type==KG_MOUSE&&(e->key&1)&&e->control==id;}
int kw_progress_cancel(const KgEvent *e,unsigned button){
 return kw_button(button,e)||(e->type==KG_KEY&&e->key==27);
}
int kw_dialog(const KgEvent *e){return (e->type==KG_KEY&&(e->key==13||e->key==27))||kw_button(900,e);}
