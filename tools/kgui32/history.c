#include "shell-ui.h"
static char upper(char c){return c>='a'&&c<='z'?c-32:c;}
const ShellDocument *shell_document(const Scene *s,int item){
 unsigned id=item-DOCUMENT_ITEM;
 return id<s->history.document_count?&s->history.documents[id]:0;
}
int shell_pinned(const Scene *s,int action){
 const ShellDocument *doc=shell_document(s,action);
 if(doc)return doc->pinned;
  unsigned i=action-ACT_CALCULATOR;
 if(registry_at(i)){
  PackageEntry *p=registry_external(i-SHELL_APP_LIMIT);
  return p?p->pinned:!!(s->app_pins&(1u<<i));
 }
 return 0;
}
void shell_record_launch(Scene *s,int action){
 ShellHistory *history=&s->history;
 unsigned i=action-ACT_CALCULATOR;
 if(registry_at(i)){
  unsigned at=0;
  while(at<history->recent_apps&&history->app_recent[at]!=i)at++;
  if(!at&&history->recent_apps)return;
  if(at==SHELL_MRU)at--;
  else if(at==history->recent_apps)history->recent_apps++;
  for(;at;at--)history->app_recent[at]=history->app_recent[at-1];
  history->app_recent[0]=i;s->history_dirty=1;
  return;
 }
}
static int same_document(const ShellDocument *a,const ShellDocument *b){
 if(a->bitmap!=b->bitmap||a->volume!=b->volume)return 0;
 for(unsigned i=0;i<KG_RECENT_PATH;i++){
  if(upper(a->path[i])!=upper(b->path[i]))return 0;
  if(!a->path[i])return 1;
 }
 return 0;
}
int shell_valid_document(const ShellDocument *d){
 if(d->bitmap>2||d->volume>26||d->pinned>1)return 0;
 unsigned stem=0,ext=0,depth=1,dot=0;
 for(unsigned i=0;i<KG_RECENT_PATH;i++){
  unsigned ch=d->path[i];
  if(!ch)return stem&&ext==3&&
    upper(d->path[i-3])=="TBC"[d->bitmap]&&upper(d->path[i-2])=="XMS"[d->bitmap]&&
    upper(d->path[i-1])=="TPV"[d->bitmap];
  if(ch=='\\'){
   if(!stem||(dot&&!ext)||++depth>3)return 0;
   stem=ext=dot=0;continue;
  }
  if(ch=='.'){if(!stem||dot)return 0;dot=1;continue;}
  ch=upper(ch);
  if(!(ch>='A'&&ch<='Z')&&!(ch>='0'&&ch<='9')&&ch!='_'&&ch!='-'&&ch!='$')return 0;
  if(dot?++ext>3:++stem>8)return 0;
 }
 return 0;
}
int shell_history_valid(const ShellHistory *h){
 if(h->version!=1||h->recent_apps>SHELL_MRU||h->document_count>SHELL_DOC_LIMIT)return 0;
 unsigned pins=0;
 for(unsigned i=0;i<h->recent_apps;i++){
  unsigned app=h->app_recent[i];if(app>=registry_limit())return 0;
  for(unsigned j=0;j<i;j++)if(app==h->app_recent[j])return 0;
 }
 for(unsigned i=0;i<h->document_count;i++){
  const ShellDocument *doc=&h->documents[i];
  if(doc->volume||!shell_valid_document(doc))return 0;
  pins+=doc->pinned;
  for(unsigned j=0;j<i;j++)if(same_document(&h->documents[j],doc))return 0;
 }
 return pins<=SHELL_PIN_LIMIT;
}
/* A removed optional slot must not hide the other apps or documents. */
int shell_restore_history(Scene *s,const ShellHistory *saved){
 if(!shell_history_valid(saved))return 0;
 s->history=*saved;
 unsigned count=0;
 for(unsigned i=0;i<saved->recent_apps;i++)
  if(registry_at(saved->app_recent[i]))s->history.app_recent[count++]=saved->app_recent[i];
 s->history.recent_apps=count;
 return 1;
}
int shell_accept_document(Scene *s,const ShellDocument *doc){
 if(!shell_valid_document(doc))return 0;
 ShellHistory *h=&s->history;
 ShellDocument next=*doc;
 unsigned at=0;while(at<h->document_count&&!same_document(&h->documents[at],doc))at++;
 if(at<h->document_count){if(!at)return 0;next.pinned=h->documents[at].pinned;}
 else if(at<SHELL_DOC_LIMIT)h->document_count++;
 else {do{at--;}while(h->documents[at].pinned);}
 for(;at;at--)h->documents[at]=h->documents[at-1];
 h->documents[0]=next;
 if(!doc->volume)s->history_dirty=1;
 if(s->shell_page==SHELL_RECENT)scene_damage(s,shell_panel(s));
 return 1;
}
int shell_follow_move(Scene *s,const char *source,const char *target){
 ShellHistory *h=&s->history;
 unsigned prefix=0,destination=0,changed=0;
 while(prefix<KG_RECENT_PATH&&source[prefix])prefix++;
 while(destination<KG_RECENT_PATH&&target[destination])destination++;
 if(!prefix||!destination||prefix==KG_RECENT_PATH||destination==KG_RECENT_PATH)return 0;
 for(unsigned i=0;i<h->document_count;i++){
  ShellDocument *doc=&h->documents[i],moved=*doc;
  if(doc->volume)continue;
  unsigned n=0;
  while(n<prefix&&upper(doc->path[n])==upper(source[n]))n++;
  if(n!=prefix||(doc->path[n]&&doc->path[n]!='\\'))continue;
  unsigned at=0;
  for(;at<destination;at++)moved.path[at]=target[at];
  while(at<KG_RECENT_PATH-1&&doc->path[n])moved.path[at++]=doc->path[n++];
  moved.path[at]=0;changed=1;
  if(doc->path[n]||!shell_valid_document(&moved)){doc->path[0]=0;continue;}
  for(unsigned j=0;j<h->document_count;j++)if(j!=i&&same_document(&moved,&h->documents[j])){
   moved.pinned|=h->documents[j].pinned;h->documents[j].path[0]=0;
  }
  *doc=moved;
 }
 if(changed){
  unsigned count=0;
  for(unsigned i=0;i<h->document_count;i++)if(h->documents[i].path[0])h->documents[count++]=h->documents[i];
  h->document_count=count;s->history_dirty=1;
  if(s->shell_page==SHELL_RECENT){s->shell_selected=s->shell_top=0;scene_damage(s,shell_panel(s));}
 }
 return changed;
}
