#include "menu.h"
void km_layout(KmMenu *m,unsigned height){
 m->rows=height>88?(height-88)/(m->large?KM_LARGE_ROW_HEIGHT:KM_ROW_HEIGHT):1;
 if(!m->rows)m->rows=1;
 if(m->rows>8)m->rows=8;
}
int km_event(KmMenu *m,KgEvent *e,unsigned height){
 if(!m->items||!m->count||m->count>KM_MAX)return 0;
 km_layout(m,height);
 if(e->type==KG_QUIT){m->open=0;return 0;}
 if(e->type==KG_FOCUS&&!e->key){m->open=0;return 0;}
 if(e->type==KG_CONTEXT&&m->enabled){m->open=1;m->selected=m->keyboard=0;return 1;}
 if(e->type==KG_KEY&&(e->key==KG_MENU_KEY||e->key==280)){m->open=!m->open;m->selected=0;m->keyboard=e->key==280;return 1;}
 if(!m->open)return 0;
 unsigned id=e->type==KG_MOUSE&&(e->key&1)?e->control:0;
 if(e->type==KG_MOUSE&&(e->key&1))m->keyboard=0;
 if(id==KM_BACK||(e->type==KG_KEY&&e->key==27)){m->open=0;return 1;}
 if(!m->enabled)return 1;
 unsigned page=m->selected/m->rows,first=page*m->rows,chosen=KM_MAX;
 if(id==KM_PREV){m->selected=page?first-m->rows:0;return 1;}
 if(id==KM_NEXT){if(first+m->rows<m->count)m->selected=first+m->rows;return 1;}
 if(id>=KM_ITEM+m->offset&&id<KM_ITEM+m->offset+m->count){
  unsigned index=id-KM_ITEM-m->offset;
  if(index>=first&&index<first+m->rows)chosen=index;
 }
 if(e->type==KG_KEY){
  unsigned k=e->key;
  if(k==13||k==9||k==256||k==257||k==262||k==263)m->keyboard=1;
  if(k==256||k==257||k==9){
   unsigned step=k==256||(k==9&&(e->control&KG_MOD_SHIFT))?m->count-1:1;
   for(unsigned i=0;i<m->count;i++){
    m->selected=(m->selected+step)%m->count;
    if(!(m->disabled&(1u<<m->selected)))break;
   }
  }
  if(k==262)m->selected=m->selected>m->rows?m->selected-m->rows:0;
  if(k==263)m->selected=m->selected+m->rows<m->count?m->selected+m->rows:m->count-1;
  if(k==13)chosen=m->selected;
 }
 if(chosen<m->count&&!(m->disabled&(1u<<chosen))){const KmItem *i=&m->items[chosen];unsigned seconds=e->seconds;
  *e=(KgEvent){.type=i->type,.key=i->key,.control=i->control,.x=-1,.y=-1,.seconds=seconds};m->open=0;return 2;
 }
 return 1;
}
/* Keep application command IDs stable across tabs and pages. */
KmMenu km_page(const KmMenu *m){
 KmMenu page=*m;
 if(m->section){
  const KmSection *s=m->bar+m->section-1;
  page.offset=s->first;page.count=s->count;
  page.items+=s->first;
  page.disabled>>=s->first;page.checked>>=s->first;
 }
 return page;
}
int km_bar_event(KmMenu *m,KgEvent *e,unsigned height){
 if(!m->open||e->type==KG_CONTEXT)m->section=0;
 if(m->open&&m->enabled){
  unsigned tab=3;
  if(e->type==KG_MOUSE&&(e->key&1))tab=e->control-KM_SECTION;
  if(e->type==KG_KEY&&(e->key==258||e->key==259))
   tab=(m->section+(e->key==258?2:1))%3;
  if(tab<3){
   m->section=tab;m->selected=0;m->keyboard=e->type==KG_KEY;return 1;
  }
 }
 KmMenu page=km_page(m);
 int result=km_event(&page,e,height);
 m->open=page.open;m->selected=page.selected;m->keyboard=page.keyboard;
 return result;
}
