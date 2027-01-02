#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "process.h"
/* XMS simulator with allocations poisoned between owners, checked transfer
 * bounds and deterministic allocation/copy failures. */
static unsigned char ram[3*KP_PAGES][4096];
static unsigned limits[3*KP_PAGES],live,fail_alloc,fail_move,fail_free;
unsigned kp_alloc(unsigned kib){
 if(fail_alloc)return 0;
 assert(kib&&kib<=4);
 for(unsigned i=0;i<3*KP_PAGES;i++)if(!limits[i]){
  limits[i]=kib*1024;memset(ram[i],0x55,sizeof ram[i]);live++;return i+1;
 }
 assert(0);return 0;
}
int kp_free(unsigned handle){
 assert(handle&&handle<=3*KP_PAGES&&limits[handle-1]&&live);
 if(fail_free)return 0;
 live--;limits[handle-1]=0;return 1;
}
int kp_transfer(unsigned handle,unsigned offset,void *data,unsigned n,int write){
 assert(handle&&handle<=3*KP_PAGES&&limits[handle-1]);
 assert(n&&!(n&1)&&offset+n<=limits[handle-1]);
 if(fail_move)return 0;
 if(write)memcpy(ram[handle-1]+offset,data,n);
 else memcpy(data,ram[handle-1]+offset,n);
 return 1;
}
static KpState s;static KpIdentity slots[256];static unsigned slot_count=4,generation[256],launches,cancels;static int failed,cancel_failures;
static int inspect(void *unused,unsigned n,KpIdentity *out){(void)unused;*out=slots[n];return 1;}
static int launch(void *unused,const char *command,unsigned streams,KpIdentity *out){(void)unused;(void)streams;assert(command[0]);launches++;if(failed)return failed;for(unsigned i=0;i<slot_count;i++)if(!slots[i].state){slots[i]=(KpIdentity){i,++generation[i],0x600000+i*0x400000,123+generation[i],KP_RUNNING,0,0};*out=slots[i];return 0;}return -11;}
static int cancel(void *unused,unsigned n){(void)unused;assert(slots[n].state);if(cancel_failures){cancel_failures--;return -5;}slots[n].state=0;cancels++;return 0;}
static KpHost host={0,launch,inspect,cancel};
static K32Io request(unsigned op){return (K32Io){.version=1,.size=sizeof(K32Io),.operation=op};}
static unsigned attach(unsigned i){slots[i]=(KpIdentity){i,++generation[i],0x600000+i*0x400000,123+generation[i],KP_RUNNING,0,0};int t=kp_attach(&s,&slots[i]);assert(t>0);return (unsigned)t;}
static unsigned spawn(unsigned parent,unsigned read,unsigned write){unsigned char command[]="KTOOL32.EXE wait";K32Io r=request(KP_SPAWN);r.data=1;r.bytes=sizeof command;r.flags=(read?1:0)|(write?2:0);r.offset=read;r.exists=write;int e=kp_request(&s,parent,&r,command);if(e)fprintf(stderr,"spawn parent=%u error=%d launches=%u\n",parent,e,launches);assert(!e);return r.token;}
static int call(unsigned owner,unsigned op,unsigned value,unsigned char *data,unsigned n){K32Io r=request(op);r.token=value;r.bytes=n;return kp_request(&s,owner,&r,data);}
static void reset(void){
 memset(slots,0,sizeof slots);kp_pump(&s,&host);assert(!live);
 s=(KpState){0};
}
static void pressure(void){
 reset();
 slots[0]=(KpIdentity){.state=KP_RUNNING};fail_alloc=1;
 assert(kp_attach(&s,slots)==-12&&!live);
 fail_alloc=0;unsigned parent=attach(0);
 K32Io r=request(KP_INFO);
 assert(!kp_request(&s,parent,&r,0)&&r.flags==KP_FDS&&r.exists==KP_PROCESSES);
 unsigned child=spawn(parent,0,0);kp_pump(&s,&host);assert(live==1);
 KpStatus status={.slot=1,.generation=slots[1].generation};
 assert(call(child,KP_RECEIVE,0,0,64)==-11);
 kp_status(&s,&status);
 assert(status.token==child&&status.parent==parent&&!status.parent_slot&&status.wait==KP_RECEIVE);
 status.generation++;kp_status(&s,&status);assert(!status.token);
 status.generation--;
 unsigned char byte=7;
 fail_alloc=1;
 assert(call(parent,KP_SEND,child,&byte,1)==-12);
 r=request(KP_PIPE);assert(kp_request(&s,parent,&r,0)==-12&&live==1);
 fail_alloc=0;fail_move=1;
 assert(call(parent,KP_SEND,child,&byte,1)==-5&&live==1);
 fail_move=0;assert(!call(parent,KP_SEND,child,&byte,1)&&live==2);
 fail_move=1;assert(call(child,KP_RECEIVE,0,&byte,1)==-5);
 kp_status(&s,&status);assert(status.messages==1);
 fail_move=0;byte=0;
 assert(call(child,KP_RECEIVE,0,&byte,1)==1&&byte==7&&live==1);
 r=request(KP_PIPE);assert(!kp_request(&s,parent,&r,0)&&live==2);
 unsigned rd=r.token,wr=r.offset;
 fail_move=1;assert(call(parent,KP_WRITE,wr,&byte,1)==-5);
 assert(call(parent,KP_READ,rd,&byte,1)==-11);
 unsigned char valid[]="KTOOL32.EXE wait";
 r=request(KP_SPAWN);r.flags=1;r.offset=rd;r.bytes=sizeof valid;
 assert(kp_request(&s,parent,&r,valid)==-5);
 fail_move=0;assert(call(parent,KP_WRITE,wr,&byte,1)==1);
 fail_move=1;assert(call(parent,KP_READ,rd,&byte,1)==-5);
 fail_move=0;assert(call(parent,KP_READ,rd,&byte,1)==1&&byte==7);
 status=(KpStatus){.generation=slots[0].generation};
 kp_status(&s,&status);assert(status.bytes==2&&status.parent_slot==256);
 assert(!call(parent,KP_CLOSE,rd,0,0));
 fail_free=1;assert(!call(parent,KP_CLOSE,wr,0,0)&&live==2);
 fail_free=0;kp_pump(&s,&host);assert(live==1);r=request(KP_PIPE);assert(!kp_request(&s,parent,&r,0)&&live==2);
 assert(!call(parent,KP_CLOSE,r.token,0,0)&&!call(parent,KP_CLOSE,r.offset,0,0)&&live==1);
 /* Growth fails without displacing seven existing roots and their child. */
 for(unsigned i=2;i<8;i++)attach(i);
 fail_alloc=1;
 r=request(KP_SPAWN);r.bytes=sizeof valid;
 assert(kp_request(&s,parent,&r,valid)==-12&&live==1);
 fail_alloc=0;
 assert(!kp_request(&s,parent,&r,valid)&&live==2);
 fail_move=1;kp_pump(&s,&host);fail_move=0;
 unsigned bad=r.token;
 r=request(KP_WAIT);r.token=bad;
 assert(!kp_request(&s,parent,&r,0)&&r.hash==KP_START_FAILED&&r.length==5&&live==1);
 assert(call(parent,KP_WAIT,child,0,0)==-11);
 reset();
}
static void fault_ownership(void){
 reset();slot_count=4;
 unsigned parent=attach(0),other=attach(3),child=spawn(parent,0,0);
 kp_pump(&s,&host);
 slots[1].state=slots[3].state=KP_FAULTED;
 slots[1].code=slots[3].code=142;slots[1].fault=slots[3].fault=14;
 cancel_failures=1;kp_pump(&s,&host);
 /* Failed child retirement is retried. The faulted independent root
  * remains available for the desktop's recovery actions. */
 assert(slots[3].state==KP_FAULTED&&slots[1].state==KP_FAULTED);
 assert(call(other,KP_INFO,0,0,0)==-116&&call(parent,KP_WAIT,child,0,0)==-11);
 kp_pump(&s,&host);
 K32Io r=request(KP_WAIT);r.token=child;
 assert(!kp_request(&s,parent,&r,0)&&r.hash==KP_FAULT&&r.length==142);
 assert(!slots[1].state&&slots[3].state==KP_FAULTED);
 slot_count=2;
 child=spawn(parent,0,0);kp_pump(&s,&host);
 assert(kp_attach(&s,&slots[1])==(int)child&&slots[3].state==KP_FAULTED);
 reset();
}
static void expanded(void){
 reset();slot_count=KP_PROCESSES;
 unsigned parent=attach(255),other=attach(15);
 KpIdentity invalid={.slot=256,.state=KP_RUNNING};
 assert(kp_attach(&s,&invalid)==-116);
 invalid=slots[255];invalid.generation++;
 assert(kp_attach(&s,&invalid)==-16);
 K32Io r=request(KP_INFO);
 assert(!kp_request(&s,parent,&r,0)&&r.length==255&&r.hash==slots[255].generation);
 unsigned extra=attach(0);for(unsigned i=1;i<5;i++)attach(i);
 unsigned char cmd[]="KTOOL32.EXE wait";
 r=request(KP_SPAWN);r.flags=KP_EXPAND|8;r.bytes=sizeof cmd;
 assert(kp_request(&s,parent,&r,cmd)==-22);
 r.flags=KP_EXPAND|1;r.offset=1;
 assert(kp_request(&s,parent,&r,cmd)==-9);
 r.flags=KP_EXPAND;
 assert(!kp_request(&s,parent,&r,cmd));
 unsigned child=r.token;
 failed=KP_NEED_SLOT;kp_pump(&s,&host);
 assert(call(parent,KP_WAIT,child,0,0)==-11&&!slots[5].state);
 failed=0;kp_pump(&s,&host);
 assert(kp_attach(&s,&slots[5])==(int)child);
 unsigned sibling=spawn(parent,0,0);kp_pump(&s,&host);
 assert(kp_attach(&s,&slots[6])==(int)sibling);

 /* Independent queues share payload storage, never message order or access. */
 unsigned char msg[64]={0};
 assert(call(other,KP_SEND,child,msg,1)==-1);
 for(unsigned i=0;i<KP_MESSAGES;i++){
  msg[0]=i;assert(!call(parent,KP_SEND,child,msg,sizeof msg));
  msg[0]=100+i;assert(!call(parent,KP_SEND,sibling,msg,1));
 }
 assert(!call(other,KP_ALLOW_PEER,parent,0,0)&&!call(extra,KP_ALLOW_PEER,parent,0,0));
 for(unsigned i=0;i<KP_MESSAGES;i++){
  assert(!call(parent,KP_SEND,other,msg,1));
  assert(!call(parent,KP_SEND,extra,msg,1));
 }
 assert(call(child,KP_SEND,parent,msg,1)==-11);
 for(unsigned i=0;i<KP_MESSAGES;i++){
  assert(call(other,KP_RECEIVE,0,msg,1)==1);
  assert(call(extra,KP_RECEIVE,0,msg,1)==1);
 }
 assert(call(child,KP_RECEIVE,0,msg,63)==-28);
 for(unsigned i=0;i<KP_MESSAGES;i++){
  r=request(KP_RECEIVE);r.bytes=sizeof msg;
  assert(kp_request(&s,child,&r,msg)==64&&r.token==parent&&msg[0]==i);
  assert(!call(child,KP_SEND,parent,msg,1));
 }
 assert(!call(parent,KP_CANCEL,sibling,0,0));kp_pump(&s,&host);
 for(unsigned i=0;i<KP_MESSAGES;i++)assert(!call(parent,KP_SEND,child,msg,1));
 /* Fill every bank across four owners. A single owner cannot
  * displace any of the other owners' capabilities. */
 unsigned owners[]={parent,child,other,extra},endpoints[4][KP_FDS];
 for(unsigned j=0;j<4;j++){
  for(unsigned i=0;i<KP_FDS;i+=2){
   r=request(KP_PIPE);assert(!kp_request(&s,owners[j],&r,0));
   endpoints[j][i]=r.token;endpoints[j][i+1]=r.offset;
   msg[0]=j*KP_FDS+i;
   assert(call(owners[j],KP_WRITE,r.offset,msg,1)==1);
  }
  r=request(KP_PIPE);assert(kp_request(&s,owners[j],&r,0)==-24);
 }
 for(unsigned j=0;j<4;j++){
  for(unsigned i=0;i<KP_FDS;i+=2)
   assert(call(owners[j],KP_READ,endpoints[j][i],msg,1)==1&&msg[0]==j*KP_FDS+i);
  if(j>=2)for(unsigned i=0;i<KP_FDS;i++)assert(!call(owners[j],KP_CLOSE,endpoints[j][i],0,0));
 }
 unsigned grandchild=spawn(child,0,0);kp_pump(&s,&host);
 assert(kp_attach(&s,&slots[6])==(int)grandchild);
 slots[255].state=0;kp_pump(&s,&host);
 assert(!slots[5].state&&!slots[6].state&&slots[15].state);
 for(unsigned i=0;i<KP_POOL;i++)assert(!s.pool[i].sender);
 for(unsigned i=0;i<KP_PIPES;i++)assert(!s.pipe[i].used);

 /* Exhaust the shared table at thirty children, then reuse it after the
  * original root exits. Only the final record is reserved. */
 reset();
 for(unsigned cycle=0;cycle<128;cycle++){
  parent=attach(0);
  for(unsigned i=0;i<KP_PROCESSES-2;i++){
   unsigned t=spawn(parent,0,0);kp_pump(&s,&host);
   assert((unsigned)kp_attach(&s,&slots[i+1])==t);
  }
  r=request(KP_SPAWN);r.bytes=sizeof cmd;
  assert(kp_request(&s,parent,&r,cmd)==-11);
  assert(live==KP_PAGES);attach(255);
  slots[255].state=slots[0].state=0;
  kp_pump(&s,&host);
  for(unsigned i=0;i<KP_PROCESSES;i++)assert(!s.task[i].token);
  assert(!live);
 }
}
int main(void){
 unsigned parent=attach(0),other=attach(3);K32Io r=request(KP_INFO);assert(!kp_request(&s,parent,&r,0)&&r.token==parent&&!r.offset);
 unsigned child=spawn(parent,0,0);assert(call(parent,KP_WAIT,child,0,0)==-11);assert(call(other,KP_CANCEL,child,0,0)==-10);kp_pump(&s,&host);assert(launches==1);
 unsigned cp=kp_attach(&s,&slots[1]);assert(cp==child);unsigned char msg[256]="hello";
 assert(!call(parent,KP_SEND,child,msg,6));r=request(KP_RECEIVE);r.bytes=3;assert(kp_request(&s,child,&r,msg)==-28);r.bytes=64;assert(kp_request(&s,child,&r,msg)==6&&r.token==parent&&!memcmp(msg,"hello",6));
 assert(call(other,KP_SEND,child,msg,6)==-1);for(unsigned i=0;i<KP_MESSAGES;i++)assert(!call(child,KP_SEND,parent,msg,6));assert(call(child,KP_SEND,parent,msg,6)==-11);
 slots[1].state=0;slots[1].code=37;kp_pump(&s,&host);r=request(KP_WAIT);r.token=child;assert(!kp_request(&s,parent,&r,0)&&r.length==37&&r.hash==KP_EXIT);assert(call(parent,KP_WAIT,child,0,0)==-10);
 child=spawn(parent,0,0);assert(!call(parent,KP_CANCEL,child,0,0));kp_pump(&s,&host);assert(launches==1);r=request(KP_WAIT);r.token=child;assert(!kp_request(&s,parent,&r,0)&&r.length==130&&r.hash==KP_CANCELLED);
 failed=-8;child=spawn(parent,0,0);kp_pump(&s,&host);r=request(KP_WAIT);r.token=child;assert(!kp_request(&s,parent,&r,0)&&r.length==8&&r.hash==KP_START_FAILED);failed=0;
 r=request(KP_PIPE);assert(!kp_request(&s,parent,&r,0));unsigned rd=r.token,wr=r.offset;
 child=spawn(parent,rd,wr);kp_pump(&s,&host);assert(kp_attach(&s,&slots[1])==(int)child);
 assert(call(other,KP_WRITE,wr,msg,1)==-9);for(unsigned i=0;i<256;i++)msg[i]=i;
 assert(call(parent,KP_WRITE,wr,msg,256)==256);assert(call(parent,KP_WRITE,wr,msg,256)==256);assert(call(parent,KP_WRITE,wr,msg,1)==-11);
 assert(call(child,KP_READ,0,msg,200)==200);for(unsigned i=0;i<200;i++)assert(msg[i]==i);assert(call(parent,KP_WRITE,wr,msg,200)==200);
 assert(!call(parent,KP_CLOSE,wr,0,0));unsigned childout=0;for(unsigned i=0;i<KP_PROCESSES;i++)if(s.task[i].token==child)childout=s.task[i].out;assert(childout);assert(!call(child,KP_CLOSE,childout,0,0));
 unsigned total=0;int n;while((n=call(child,KP_READ,0,msg,256))>0)total+=n;assert(n==0&&total==512);assert(!call(parent,KP_CLOSE,rd,0,0));
 assert(!call(parent,KP_CANCEL,child,0,0));kp_pump(&s,&host);assert(cancels==1);r=request(KP_WAIT);r.token=child;assert(!kp_request(&s,parent,&r,0)&&r.hash==KP_CANCELLED);for(unsigned i=0;i<KP_PIPES;i++)assert(!s.pipe[i].used);
 r=request(KP_PIPE);assert(!kp_request(&s,parent,&r,0));rd=r.token;wr=r.offset;assert(!call(parent,KP_CLOSE,rd,0,0));assert(call(parent,KP_WRITE,wr,msg,1)==-32);assert(!call(parent,KP_CLOSE,wr,0,0));assert(call(parent,KP_CLOSE,wr,0,0)==-9);
 child=spawn(parent,0,0);kp_pump(&s,&host);slots[1].state=0;kp_pump(&s,&host);unsigned newroot=attach(1);assert(newroot!=child);assert(!call(parent,KP_CANCEL,child,0,0));kp_pump(&s,&host);assert(slots[1].state&&cancels==1);r=request(KP_WAIT);r.token=child;assert(!kp_request(&s,parent,&r,0));
 /* Parent exit cancels its live descendants, but never a recycled slot. */
 child=spawn(parent,0,0);kp_pump(&s,&host);assert(slots[2].state);slots[0].state=0;kp_pump(&s,&host);assert(!slots[2].state&&slots[1].state&&slots[3].state&&cancels==2);for(unsigned i=0;i<KP_PROCESSES;i++)assert(s.task[i].parent!=parent);
 /* Reservation exhaustion and invalid spawn leave caller and live slots intact. */
 parent=newroot;child=spawn(parent,0,0);kp_pump(&s,&host);assert(slots[0].state);slots[0].generation++;slots[0].epoch++;kp_pump(&s,&host);r=request(KP_WAIT);r.token=child;assert(!kp_request(&s,parent,&r,0)&&r.length==116&&r.hash==KP_REPLACED&&slots[0].state&&cancels==2);
 for(unsigned i=0;i<KP_PROCESSES-3;i++)(void)spawn(parent,0,0);
 r=request(KP_SPAWN);unsigned char valid[]="KTOOL32.EXE wait";r.bytes=sizeof valid;assert(kp_request(&s,parent,&r,valid)==-11);assert(attach(2)>0);r=request(KP_SPAWN);unsigned char bad[]="../CON.EXE";r.bytes=sizeof bad;assert(kp_request(&s,parent,&r,bad)==-22);s.serial=0x7fffffffu;r=request(KP_PIPE);assert(kp_request(&s,parent,&r,msg)==-75);
 reset();cancels=0;parent=attach(0);other=attach(3);r=request(KP_PIPE);assert(!kp_request(&s,parent,&r,0));rd=r.token;wr=r.offset;child=spawn(parent,rd,wr);kp_pump(&s,&host);
 slots[0].state=KP_RECLAIMING;slots[0].fault=23;slots[0].code=151;cancel_failures=1;kp_pump(&s,&host);assert(slots[0].state==KP_RECLAIMING&&!slots[1].state&&slots[3].state&&cancels==1);assert(s.task[0].token==parent&&s.pipe[0].used==2);kp_pump(&s,&host);assert(!s.task[0].token&&cancels==2&&slots[3].state);for(unsigned i=0;i<KP_PIPES;i++)assert(!s.pipe[i].used);
 /* Independent roots must opt in, and recycling a slot cannot renew access. */
 reset();parent=attach(0);other=attach(1);
 assert(call(other,KP_SEND,parent,msg,1)==-1);
 assert(!call(parent,KP_ALLOW_PEER,other,0,0));
 assert(!call(other,KP_SEND,parent,msg,1));
 assert(call(parent,KP_SEND,other,msg,1)==-1);
 assert(call(other,KP_CANCEL,parent,0,0)==-10);
 r=request(KP_RECEIVE);r.bytes=1;
 assert(kp_request(&s,parent,&r,msg)==1&&r.token==other);
 slots[1].state=0;kp_pump(&s,&host);unsigned replacement=attach(1);
 assert(replacement!=other&&call(replacement,KP_SEND,parent,msg,1)==-1);
 assert(call(parent,KP_ALLOW_PEER,other,0,0)==-116);
 assert(!call(parent,KP_ALLOW_PEER,replacement,0,0));
 assert(!call(replacement,KP_SEND,parent,msg,1));
 assert(!call(parent,KP_ALLOW_PEER,0,0,0));
 assert(call(replacement,KP_SEND,parent,msg,1)==-1);
 reset();parent=attach(0);other=attach(3);
 r=request(KP_PIPE);assert(!kp_request(&s,parent,&r,0));rd=r.token;wr=r.offset;
 r=request(KP_SPAWN);r.flags=KP_STDERR;r.hash=wr;r.bytes=sizeof valid;
 assert(kp_request(&s,other,&r,valid)==-9);
 assert(!kp_request(&s,parent,&r,valid));child=r.token;
 kp_pump(&s,&host);
 assert(call(child,KP_WRITE,0,msg,1)==-38);
 r=request(KP_WRITE);r.flags=KP_STDERR;r.bytes=1;msg[0]='E';
 assert(kp_request(&s,child,&r,msg)==1);
 msg[0]=0;assert(call(parent,KP_READ,rd,msg,1)==1&&msg[0]=='E');
 assert(!call(parent,KP_CLOSE,wr,0,0));
 slots[1].state=0;kp_pump(&s,&host);
 assert(!call(parent,KP_READ,rd,msg,1));
 assert(!call(parent,KP_CLOSE,rd,0,0));
 pressure();fault_ownership();expanded();
 puts("process lifecycle, owned messages, pipe backpressure/EOF/EPIPE, generation isolation and reclamation PASS");
}
