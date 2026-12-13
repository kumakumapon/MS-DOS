#include "widgets.h"
static int layout(KwPanel *p,KwRect r,const KwNode *node,const KuPair *labels,unsigned n,unsigned depth){
 if(node->id){
  const char *label=node->label?ku_lookup(labels,n,node->label):0;
  if(node->role>=KW_CHECKBOX)
   return kw_choice(p,r,node->id,label,node->role&~1u,node->role&1,node->disabled);
  return kw_add(p,r,node->id,label,node->role,node->disabled);
 }
 unsigned cols=node->columns,count=node->count;
 int pad=node->padding;
 if(depth==6||!cols||!count||count>KW_PANEL_LIMIT||!node->children||cols>count)return p->error=-22;
 r=(KwRect){r.x+pad,r.y+pad,r.w-2*pad,r.h-2*pad};
 for(unsigned i=0;i<count;i++){
  KwRect cell=kw_cell(r,cols,(count+cols-1)/cols,i);
  if(layout(p,cell,node->children+i,labels,n,depth+1))return p->error;
 }
 return 0;
}
int kw_layout(KwPanel *p,KwRect r,const KwNode *tree,const KuPair *labels,unsigned n){
 kw_reset(p);
 if(!tree||(!labels&&n))return p->error=-22;
 return layout(p,r,tree,labels,n,0);
}
