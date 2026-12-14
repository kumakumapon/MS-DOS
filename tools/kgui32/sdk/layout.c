#include "widgets.h"
static int leaf(KwPanel *p,KwRect r,const KwNode *node,const KuPair *labels,unsigned n){
  const char *label=node->label?ku_lookup(labels,n,node->label):0;
  if(node->role>=KW_CHECKBOX)
   return kw_choice(p,r,node->id,label,node->role&~1u,node->role&1,node->disabled);
  return kw_add(p,r,node->id,label,node->role,node->disabled);
}
static int layout(KwPanel *p,KwRect r,const KwNode *node,const KuPair *labels,unsigned n,unsigned depth){
 if(node->id)return leaf(p,r,node,labels,n);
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
int kw_append(KwPanel *p,KwRect r,const KwNode *tree,const KuPair *labels,unsigned n){
 if(p->error)return p->error;
 unsigned start=p->count;
 if(!tree||(!labels&&n))return p->error=-22;
 if(layout(p,r,tree,labels,n,0))p->count=start;
 return p->error;
}
int kw_layout(KwPanel *p,KwRect r,const KwNode *tree,const KuPair *labels,unsigned n){
 kw_reset(p);
 return kw_append(p,r,tree,labels,n);
}

/* A single grid of leaves needs no recursive walk on small FD clients. */
int kw_strip(KwPanel *p,KwRect r,const KwNode *grid,const KuPair *labels,unsigned n){
 if(p->error)return p->error;
 if(!grid||grid->id||grid->padding||!grid->columns||grid->columns>grid->count||
    grid->count>KW_PANEL_LIMIT||!grid->children||(!labels&&n))return p->error=-22;
 unsigned start=p->count,cols=grid->columns,rows=(grid->count+cols-1)/cols;
 for(unsigned i=0;i<grid->count;i++){
  if(!grid->children[i].id){p->count=start;return p->error=-22;}
  if(leaf(p,kw_cell(r,cols,rows,i),grid->children+i,labels,n)){
   p->count=start;break;
  }
 }
 return p->error;
}
