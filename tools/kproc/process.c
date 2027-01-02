#include "process.h"
#include "../k386/extended.h"
static void copy(void *to,const void *from,unsigned n){unsigned char *d=to;const unsigned char *s=from;for(unsigned i=0;i<n;i++)d[i]=s[i];}
static unsigned token(KpState *s){return s->serial==0x7fffffffu?0:++s->serial;}
static KpProcess *find(KpState *s,unsigned value){for(unsigned i=0;i<KP_PROCESSES;i++)if(value&&s->task[i].token==value)return &s->task[i];return 0;}
static int acquire(KpPage *page,unsigned kib){
 if(!page->handle)page->handle=kp_alloc(kib);
 if(!page->handle)return -12;
 page->used++;
 return 0;
}
static void trim(KpPage *page){
 if(!page->used&&page->handle&&kp_free(page->handle))page->handle=0;
}
static void release(KpPage *page){
 /* Retain a failed free in the directory. The next allocation in this
  * bank can reuse it, or the next host pump can retry the free. */
 page->used--;
 trim(page);
}
static void reap(KpState *s,KpProcess *p){
 release(&s->processes[(p-s->task)/8]);
 *p=(KpProcess){0};
}
static KpFd *fd(KpState *s,KpProcess *p,unsigned value){
 for(unsigned i=0;i<KP_ENDPOINTS;i++){
  KpFd *f=&s->fd[i];
  if(value&&f->token==value&&f->owner==p-s->task)return f;
 }
 return 0;
}
static KpFd *new_fd(KpState *s,KpProcess *p,unsigned t,unsigned pipe,unsigned write){
 KpFd *free=0;unsigned count=0;
 for(unsigned i=0;i<KP_ENDPOINTS;i++){
  KpFd *f=&s->fd[i];
  if(!f->token)free=f;
  else if(f->owner==p-s->task)count++;
 }
 if(!free||count>=KP_FDS)return 0;
 *free=(KpFd){.token=t,.pipe=pipe,.write=write,.owner=p-s->task};
 s->pipe[pipe].used++;
 return free;
}
static void drop_fd(KpState *s,KpFd *f){
 KpPipe *pipe=s->pipe+f->pipe;
 if(!--pipe->used){
  release(&s->pipes[f->pipe/8]);
  *pipe=(KpPipe){0};
 }
 *f=(KpFd){0};
}
static void streams_close(KpState *s,KpProcess *p){
 for(unsigned i=0;i<KP_ENDPOINTS;i++)if(s->fd[i].token&&s->fd[i].owner==p-s->task)drop_fd(s,s->fd+i);
 p->in=p->out=0;
}
static void release_message(KpState *s,KpProcess *p){
 unsigned i=p->message[p->head];
 s->pool[i].sender=0;
 release(&s->messages[i/16]);
 p->head=(p->head+1)%KP_MESSAGES;p->count--;
}
static void complete(KpState *s,KpProcess *p,unsigned code,unsigned reason){
 p->state=KP_DONE;p->code=code;p->reason=reason;p->wait=0;
 while(p->count)release_message(s,p);
 p->peer=0;streams_close(s,p);
}
void kp_status(KpState *s,KpStatus *status){
 for(unsigned i=0;i<KP_PROCESSES;i++){
  KpProcess *p=&s->task[i];
  if(!p->token||p->slot!=status->slot||p->generation!=status->generation)continue;
  KpProcess *parent=find(s,p->parent);
  *status=(KpStatus){p->slot,p->generation,p->token,p->parent,parent?parent->slot:K386_SLOT_LIMIT,
    p->wait,p->bytes,p->count,p->code,p->reason};
  return;
 }
 status->token=0;
}
/* The final record is available to an independent root, even with many
 * uncollected child results. Root identities do not depend on slot numbers. */
static int empty(KpState *s,unsigned reserve){
 for(unsigned i=0;i<KP_PROCESSES;i++)if(!s->task[i].token){
  if(!reserve)return (int)i;
  reserve--;
 }
 return -11;
}
int kp_attach(KpState *s,const KpIdentity *id){
 if(id->state!=KP_RUNNING||id->slot>=K386_SLOT_LIMIT)return -116;
 for(unsigned i=0;i<KP_PROCESSES;i++){
  KpProcess *p=&s->task[i];if(p->state!=KP_RUNNING||p->slot!=id->slot)continue;
  if(p->generation==id->generation&&p->physical==id->physical&&p->epoch==id->epoch)return (int)p->token;
  /* A replaced slot requires a pump before its successor can attach. */
  return -16;
 }
 int i=empty(s,0);if(i<0)return i;
 unsigned t=token(s);if(!t)return -75;
 if(acquire(&s->processes[i/8],1))return -12;
 s->task[i]=(KpProcess){.token=t,.state=KP_RUNNING,.slot=id->slot,.generation=id->generation,.physical=id->physical,.epoch=id->epoch};return (int)t;
}
static int executable(const unsigned char *s,unsigned n){
 if(!n||n>127||s[n-1])return -22;
 unsigned length=0,dot=0;
 for(unsigned i=0;i+1<n;i++){unsigned c=s[i];if(c<32||c>126||!c)return -22;if(!i&&c==' ')return -22;if(!dot&&c=='.'){if(!i||i>8)return -22;dot=i;}if(c==' '&&!length)length=i;}
 if(!length)length=n-1;
 if(!dot||length!=dot+4||s[dot+1]!='E'||s[dot+2]!='X'||s[dot+3]!='E')return -22;
 for(unsigned i=0;i<dot;i++){unsigned c=s[i];if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return -22;}
 if((dot==3&&((s[0]=='C'&&s[1]=='O'&&s[2]=='N')||(s[0]=='A'&&s[1]=='U'&&s[2]=='X')||(s[0]=='P'&&s[1]=='R'&&s[2]=='N')||(s[0]=='N'&&s[1]=='U'&&s[2]=='L')))||(dot==4&&((s[0]=='C'&&s[1]=='O'&&s[2]=='M')||(s[0]=='L'&&s[1]=='P'&&s[2]=='T'))&&s[3]>='1'&&s[3]<='9'))return -13;
 return 0;
}
static int inherit(KpState *s,KpProcess *parent,KpProcess *child,unsigned source,unsigned write){
 KpFd *f=fd(s,parent,source);if(!f||f->write!=write)return -9;
 unsigned t=token(s);if(!t)return -75;
 if(!new_fd(s,child,t,f->pipe,write))return -24;
 if(write)child->out=t;else child->in=t;return 0;
}
static int dispatch(KpState *s,KpProcess *p,K32Io *r,unsigned char *data){
 if(r->version!=1||r->size!=sizeof *r||r->reserved||r->operation<KP_INFO||r->operation>KP_ALLOW_PEER)return -22;
 if(r->operation!=KP_SPAWN&&r->flags&&
    !(r->operation==KP_WRITE&&r->flags==KP_STDERR&&!r->token))return -22;
 switch(r->operation){
 case KP_INFO:r->token=p->token;r->offset=p->parent;r->length=p->slot;r->hash=p->generation;r->exists=KP_PROCESSES;r->flags=KP_FDS;return 0;
 case KP_SPAWN:{
  if(r->flags&~(3u|KP_EXPAND|KP_STDERR))return -22;
  int e=executable(data,r->bytes);if(e)return e;int at=empty(s,1);if(at<0)return at;
  unsigned t=token(s);if(!t)return -75;
  KpPage *page=&s->processes[at/8];
  if(acquire(page,1))return -12;
  KpProcess *c=&s->task[at];*c=(KpProcess){.token=t,.parent=p->token,.state=KP_QUEUED,.slot=K386_SLOT_LIMIT,.expand=r->flags&KP_EXPAND};
  if(r->flags&1){e=inherit(s,p,c,r->offset,0);if(e)goto fail;}
  if(r->flags&2){e=inherit(s,p,c,r->exists,1);if(e)goto fail;}
  if(r->flags&KP_STDERR){
   unsigned out=c->out;
   e=inherit(s,p,c,r->hash,1);if(e)goto fail;
   fd(s,c,c->out)->diagnostic=1;c->out=out;
  }
  char command[128]={0};copy(command,data,r->bytes);
  if(!kp_transfer(page->handle,128*(at%8),command,128,1)){e=-5;goto fail;}
  r->token=t;return 0;
  fail:streams_close(s,c);reap(s,c);return e;
 }
 case KP_WAIT:case KP_CANCEL:{
  KpProcess *c=find(s,r->token);if(!c||c->parent!=p->token)return -10;
  if(r->operation==KP_CANCEL){if(c->state!=KP_DONE)c->cancel=1;return 0;}
  if(c->state!=KP_DONE)return -11;
  r->length=c->code;r->hash=c->reason;reap(s,c);return 0;
 }
 case KP_ALLOW_PEER:{
  if(r->bytes||r->data)return -22;
  KpProcess *peer=find(s,r->token);
  if(r->token&&(!peer||peer->state!=KP_RUNNING||peer==p))return -116;
  p->peer=r->token;
  return 0;
 }
 case KP_SEND:{
  if(!r->bytes||r->bytes>KP_MESSAGE_BYTES)return -22;
  KpProcess *c=find(s,r->token);if(!c||c->state==KP_DONE)return -116;
  if(c->parent!=p->token&&p->parent!=c->token&&c->peer!=p->token)return -1;
  if(c->count==KP_MESSAGES)return -11;
  unsigned i=0;while(i<KP_POOL&&s->pool[i].sender)i++;
  if(i==KP_POOL)return -11;
  KpPage *page=&s->messages[i/16];
  if(acquire(page,1))return -12;
  unsigned char buf[KP_MESSAGE_BYTES]={0};copy(buf,data,r->bytes);
  if(!kp_transfer(page->handle,(i%16)*sizeof buf,buf,sizeof buf,1)){release(page);return -5;}
  s->pool[i]=(KpMessage){p->token,r->bytes};
  c->message[(c->head+c->count)%KP_MESSAGES]=i;c->count++;return 0;
 }
 case KP_RECEIVE:{
  if(r->bytes>KP_MESSAGE_BYTES)return -22;
  if(!p->count)return -11;
  unsigned i=p->message[p->head];KpMessage *m=&s->pool[i];
  if(r->bytes<m->bytes)return -28;
  unsigned char buf[KP_MESSAGE_BYTES];
  if(!kp_transfer(s->messages[i/16].handle,(i%16)*sizeof buf,buf,sizeof buf,0))return -5;
  copy(data,buf,m->bytes);r->token=m->sender;
  unsigned n=m->bytes;release_message(s,p);return (int)n;
 }
 case KP_PIPE:{
  unsigned i=0;for(;i<KP_PIPES&&s->pipe[i].used;i++);if(i==KP_PIPES)return -24;
  unsigned read=token(s),write=token(s);if(!read||!write)return -75;
  if(acquire(&s->pipes[i/8],4))return -12;
  KpFd *a=new_fd(s,p,read,i,0);
  if(!a){release(&s->pipes[i/8]);return -24;}
  if(!new_fd(s,p,write,i,1)){drop_fd(s,a);return -24;}
  r->token=read;r->offset=write;return 0;
 }
 case KP_CLOSE:{
  KpFd *f=fd(s,p,r->token);if(!f)return -9;
  if(p->in==f->token)p->in=0;
  if(p->out==f->token)p->out=0;
  drop_fd(s,f);return 0;
 }
 case KP_READ:case KP_WRITE:{
  unsigned write=r->operation==KP_WRITE,value=r->token?r->token:write?p->out:p->in;
  if(r->flags==KP_STDERR){
   value=0;
   for(unsigned i=0;i<KP_ENDPOINTS;i++)
    if(s->fd[i].owner==p-s->task&&s->fd[i].diagnostic)value=s->fd[i].token;
  }
  if(!value)return -38;
  KpFd *f=fd(s,p,value);if(!f||f->write!=write)return -9;if(r->bytes>256)return -22;
  KpPipe *pipe=&s->pipe[f->pipe];unsigned peers=0;
  for(unsigned j=0;j<KP_ENDPOINTS;j++){KpFd *other=&s->fd[j];peers+=other->token&&other->pipe==f->pipe&&other->write!=write;}
  if(!r->bytes)return 0;
  if(write&&!peers)return -32;
  unsigned n=write?KP_PIPE_BYTES-pipe->count:pipe->count;if(n>r->bytes)n=r->bytes;if(!n)return !write&&!peers?0:-11;
  unsigned char ring[KP_PIPE_BYTES]={0};
  unsigned handle=s->pipes[f->pipe/8].handle,at=(f->pipe%8)*KP_PIPE_BYTES;
  if(pipe->count&&!kp_transfer(handle,at,ring,sizeof ring,0))return -5;
  for(unsigned i=0;i<n;i++){
   if(write)ring[(pipe->head+pipe->count+i)%KP_PIPE_BYTES]=data[i];
   else data[i]=ring[(pipe->head+i)%KP_PIPE_BYTES];
  }
  if(write){
   if(!kp_transfer(handle,at,ring,sizeof ring,1))return -5;
   pipe->count+=n;
  }else{pipe->head=(pipe->head+n)%KP_PIPE_BYTES;pipe->count-=n;}
  if(n<=~p->bytes)p->bytes+=n;
  return (int)n;
 }
 default:return -38;
 }
}
int kp_request(KpState *s,unsigned caller,K32Io *r,unsigned char *data){
 KpProcess *p=find(s,caller);if(!p||p->state!=KP_RUNNING)return -116;
 int result=dispatch(s,p,r,data);
 if(r->operation!=KP_INFO)p->wait=result==-11?r->operation:0;
 return result;
}
void kp_pump(KpState *s,const KpHost *host){
 for(unsigned i=0;i<KP_PAGES;i++){
  trim(s->processes+i);trim(s->messages+i);trim(s->pipes+i);
 }
 for(unsigned i=0;i<KP_PROCESSES;i++){
  KpProcess *p=&s->task[i];if(p->state!=KP_RUNNING)continue;KpIdentity id={0};
  if(!host->inspect(host->context,p->slot,&id)||id.generation!=p->generation||id.physical!=p->physical||id.epoch!=p->epoch)complete(s,p,116,KP_REPLACED);
  else if(id.state==KP_RECLAIMING){p->cancel=1;if(!host->cancel(host->context,p->slot))complete(s,p,id.code,id.fault?KP_FAULT:KP_CANCELLED);}
  else if(id.state==KP_FAULTED&&p->parent){
   /* The host has already dropped the failed child's backing. Retire
    * this exact generation so even a two-slot host can spawn again.
    * Preserve the fault, including the original exit code, for WAIT. */
   if(!host->cancel(host->context,p->slot))complete(s,p,id.code,KP_FAULT);
  }
  else if(id.state!=KP_RUNNING)complete(s,p,id.code,id.fault?KP_FAULT:id.state==KP_DONE?KP_CANCELLED:KP_EXIT);
 }
 /* Orphans cannot retain endpoints or kill a later generation in their slot. */
 for(unsigned pass=0;pass<KP_PROCESSES;pass++){
  int changed=0;
  for(unsigned i=0;i<KP_PROCESSES;i++){
   KpProcess *p=&s->task[i];if(!p->token||!p->parent)continue;
   KpProcess *parent=find(s,p->parent);
   if(!p->cancel&&(!parent||parent->state==KP_DONE||parent->cancel)){p->cancel=1;changed=1;}
   if(!p->cancel||p->state==KP_DONE)continue;
   if(p->state==KP_RUNNING){
    KpIdentity id={0};
    if(host->inspect(host->context,p->slot,&id)&&id.generation==p->generation&&id.physical==p->physical&&id.epoch==p->epoch){
     if(id.state==KP_RECLAIMING||id.state==KP_FAULTED)continue;
     if(id.state==KP_RUNNING&&host->cancel(host->context,p->slot))continue;
    }
   }
   complete(s,p,130,KP_CANCELLED);changed=1;
  }
  if(!changed)break;
 }
 for(unsigned i=0;i<KP_PROCESSES;i++){KpProcess *p=&s->task[i];if(p->state==KP_DONE&&(!p->parent||!find(s,p->parent)||(find(s,p->parent)->state==KP_DONE||find(s,p->parent)->cancel)))reap(s,p);}
 /* At most one DOS launch per pump. Never recurse through the host syscall. */
 for(unsigned i=0;i<KP_PROCESSES;i++)if(s->task[i].state==KP_QUEUED){
  KpProcess *p=&s->task[i];KpIdentity id={0};char command[128];
  int e=!kp_transfer(s->processes[i/8].handle,(i%8)*128,command,128,0)?-5:
   host->launch(host->context,command,(p->in?1u:0u)|(p->out?2u:0u)|p->expand,&id);
  if(e==KP_NEED_SLOT)break; /* GUI allocates matching host and client pages outside the callback. */
  if(e)complete(s,p,(unsigned)-e,KP_START_FAILED);
  else{p->state=KP_RUNNING;p->slot=id.slot;p->generation=id.generation;p->physical=id.physical;p->epoch=id.epoch;}break;
 }
}
