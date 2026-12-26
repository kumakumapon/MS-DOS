#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "../k386/resources.h"
/* The host owns the storage with each extra view. Catch references before
 * allocation or after trim, and writes into the published ABI prefix. */
static K386ResourceSlot *bank[K386_RESOURCE_SLOTS];
static K386ResourceSlot *record(unsigned id,unsigned offset,unsigned bytes){
 assert(id>=4&&id<K386_RESOURCE_SLOTS&&bank[id]);
 assert(offset==sizeof(K32HostView)&&bytes==K386_RESOURCE_BYTES);
 return bank[id];
}
void host_task_read(unsigned id,unsigned offset,void *out,unsigned bytes){
 memcpy(out,record(id,offset,bytes),bytes);
}
void host_task_write(unsigned id,unsigned offset,const void *in,unsigned bytes){
 memcpy(record(id,offset,bytes),in,bytes);
}
static int pick(unsigned mask){
 k8 r[K386_RESOURCE_SLOTS]={0};for(unsigned i=0;i<4;i++)r[i]=(mask>>i)&1;
 return resource_pick(r);
}
static void append_owner(void){
 unsigned id=resource_slots;
 assert(id<K386_RESOURCE_SLOTS&&!bank[id]);
 bank[id]=malloc(K386_RESOURCE_BYTES);assert(bank[id]);
 memset(bank[id],0x55,K386_RESOURCE_BYTES);resource_reset(id);
 assert(!bank[id]->score&&bank[id]->usage.priority==K386_NORMAL&&!bank[id]->usage.generation);
 resource_slots++;
}
static void trim(unsigned keep){
 while(resource_slots>keep){unsigned i=--resource_slots;free(bank[i]);bank[i]=0;}
}
static void schedule_keys(void){
 unsigned focus;
 for(unsigned key=0;key<65536;key++){
  unsigned slices=key<=8?(key?key:1):0;
  assert(resource_slices(key,0,4,&focus)==slices&&focus==K386_SLOT_LIMIT);
  unsigned slot=(key>>4)&255,count=key&15;
  int hint=key>=0x8000&&key<=0x8fff&&count>=1&&count<=8;
  assert(resource_slices(key,1,256,&focus)==(hint?count:slices));
  assert(focus==(hint?slot:K386_SLOT_LIMIT));
  assert(resource_slices(key,1,40,&focus)==(hint&&slot<40?count:slices));
  assert(focus==(hint&&slot<40?slot:K386_SLOT_LIMIT));
 }
}
static void idle_wait(void){
 /* Timer-only waits ignore ordinary input and cross the ARTIC wrap. */
 K32Wait timer=host_wait_window(0xfffff0,32,2,1,0);
 assert(host_wait_pending(timer,0xffffff)&&host_wait_pending(timer,15));
 assert(!host_wait_pending(timer,16)&&!host_wait_pending(timer,17));
 assert(!host_wait_pending(host_wait_window(0,0,2,0,0),0));
 assert(!host_wait_pending(host_wait_window(0,32,2,0,1),1));
 assert(host_wait_pending(host_wait_window(0,32,3,0,0),1));
 assert(!host_wait_pending(host_wait_window(0,32,3,1,0),1));
 K32Wait keys=host_wait_window(0,0,1,0,0);
 assert(host_wait_pending(keys,0xffffff)&&host_wait_pending(keys,0));
 assert(!host_wait_pending(host_wait_window(0,0,1,1,0),0));
}
static void foreground(void){
 resource_init();
 for(unsigned i=0;i<4;i++)resource_begin(i);
 assert(!resource_priority(0,K386_LOW)&&!resource_priority(3,K386_HIGH));
 k8 ready[K386_RESOURCE_SLOTS]={1,1,1,1};
 for(unsigned focus=0;focus<4;focus++){
  unsigned hits[4]={0};
  unsigned normal=focus==1||focus==2;
  for(unsigned n=0;n<(9+normal)*1000;n++){
   int id=resource_pick_hint(ready,focus);
   assert(id>=0&&id<4);
   hits[id]++;
  }
  assert(hits[0]==1000&&hits[3]==4000);
  assert(hits[1]==2000+(focus==1)*1000&&hits[2]==2000+(focus==2)*1000);
 }
 /* Moving focus on each dispatch must not reset accumulated credit. */
 unsigned last[4]={0};
 for(unsigned n=1;n<=100000;n++){
  int id=resource_pick_hint(ready,(n/3)%4);
  assert(id>=0&&id<4);
  last[id]=n;
  for(unsigned i=0;i<4;i++)assert(n-last[i]<16);
  resource_charge(id,1);
 }
 for(unsigned i=0;i<4;i++)assert(resource_usage(i)->priority==(i==0?K386_LOW:i==3?K386_HIGH:K386_NORMAL));
 ready[0]=ready[3]=0;
 resource_charge(1,K386_ARTIC_SECOND/100);assert(resource_pick_hint(ready,1)==2);
 ready[2]=0;
 resource_charge(1,K386_ARTIC_SECOND/100);assert(resource_pick_hint(ready,1)==1);
 resource_begin(1);assert(!resource_budget(1,1));
 resource_charge(1,308);assert(resource_exhausted(1));
 ready[1]=0;ready[2]=1;
 for(unsigned n=0;n<1000;n++)assert(resource_pick_hint(ready,1)==2);
 assert(resource_exhausted(1)&&resource_usage(1)->runs==1);
}
static void endurance(void){
 /* A resident and a rotating group of peers must all get a turn. Trim the
  * group with the last owner over budget, then reuse its index next cycle. */
 assert(resource_slots==4);
 k32 start=k386_resources.sequence;
 resource_init();
 for(unsigned i=0;i<4;i++)resource_begin(i);
 k32 resident=resource_usage(0)->generation,previous[K386_RESOURCE_SLOTS]={0};
 k8 ready[K386_RESOURCE_SLOTS]={0};
 ready[0]=1;
 for(unsigned cycle=0;cycle<10000;cycle++){
  unsigned peers=1+cycle%8,last=3+peers;
  for(unsigned id=4;id<=last;id++){
   append_owner();
   assert(!resource_exhausted(id)&&!resource_usage(id)->runs);
   resource_begin(id);
   k32 generation=resource_usage(id)->generation;
   assert(generation&&generation!=resident&&generation!=previous[id]);
   previous[id]=generation;
   ready[id]=1;
  }
  for(unsigned n=0;n<1+peers;n++){
   int id=resource_pick(ready);
   assert(id>=0&&ready[id]);
   resource_charge(id,1);
  }
  for(unsigned id=4;id<=last;id++)assert(resource_usage(id)->runs==1);
  assert(!resource_budget(last,1));
  resource_charge(last,K386_ARTIC_SECOND/100);
  assert(resource_exhausted(last)&&!resource_exhausted(0));
  unsigned entry=k386_resources.next;
  resource_event(last,K386_EVENT_LIMIT,K386_REASON_LIMIT,NULL,0,0);
  const K386Event *event=&k386_resources.event[entry];
  assert(event->sequence==start+cycle+1&&event->session==last&&event->generation==previous[last]);
  trim(4);
  /* Removed entries may still be marked ready in the previous snapshot. */
  assert(resource_pick(ready)==0&&resource_usage(0)->generation==resident);
  assert(resource_usage(0)->runs==cycle+1);
 }
 assert(k386_resources.count==K386_EVENTS);
}
int main(void){
 resource_init();assert(resource_slots==2&&resource_priority(3,1)==87);
 resource_slots=4;unsigned hits[4]={0};
 for(unsigned i=0;i<4;i++){assert(!resource_priority(i,i==2?2:i&1?1:0));resource_begin(i);}
 for(unsigned n=0;n<900;n++){int id=pick(15);assert(id>=0&&id<4);hits[id]++;}
 assert(hits[0]==100&&hits[1]==200&&hits[2]==400&&hits[3]==200);
 for(unsigned n=0;n<100;n++)assert(pick(8)==3);
 assert(pick(0)==-1);assert(!resource_budget(2,1));resource_charge(2,308);assert(resource_exhausted(2)&&!resource_exhausted(3));
 k32 old[4];for(unsigned i=0;i<4;i++)old[i]=resource_usage(i)->generation;
 resource_begin(3);for(unsigned i=0;i<4;i++)assert(resource_usage(3)->generation!=old[i]);
 for(unsigned i=0;i<3;i++)assert(resource_usage(i)->generation==old[i]);
 K386Frame f={.cs=0x1b,.eip=0x801234};resource_event(3,K386_EVENT_FAULT,K386_REASON_FAULT,&f,0x10000,14);
 assert(k386_resources.event[0].session==3&&k386_resources.event[0].generation==resource_usage(3)->generation&&resource_usage(3)->last_fault==14);
 assert(resource_usage(0)==&k386_resources.usage[0]&&resource_usage(1)==&k386_resources.usage[1]&&sizeof(K386Resources)==1084);
 /* Every directory position can be selected independently. A recycled PID must never
  * collide with a surviving peer, including slots beyond the old 12. */
 assert(K386_RESOURCE_SLOTS>40);
 while(resource_slots<K386_RESOURCE_SLOTS)append_owner();
 for(unsigned i=0;i<resource_slots;i++){
  k8 ready[K386_RESOURCE_SLOTS]={0};ready[i]=1;
  resource_begin(i);assert(resource_pick(ready)==(int)i);
  k32 g=resource_usage(i)->generation;for(unsigned j=0;j<i;j++)assert(resource_usage(j)->generation!=g);
 }
 k8 all[K386_RESOURCE_SLOTS];unsigned samples[K386_RESOURCE_SLOTS]={0};
 for(unsigned i=0;i<resource_slots;i++){all[i]=1;resource_priority(i,K386_NORMAL);}
 for(unsigned i=0;i<resource_slots*10;i++)samples[resource_pick(all)]++;
 for(unsigned i=0;i<resource_slots;i++)assert(samples[i]==10);
 k8 focused[K386_RESOURCE_SLOTS]={1};focused[255]=1;
 unsigned boosted=0;
 for(unsigned i=0;i<100;i++)boosted+=resource_pick_hint(focused,255)==255;
 assert(boosted==60&&bank[255]->usage.priority==K386_NORMAL);
 k8 pair[K386_RESOURCE_SLOTS]={0};pair[0]=pair[32]=1;
 resource_priority(32,K386_HIGH);resource_priority(0,K386_LOW);
 resource_charge(32,K386_ARTIC_SECOND/100);assert(resource_pick(pair)==0);
 pair[0]=0;resource_charge(32,K386_ARTIC_SECOND/100);assert(resource_pick(pair)==32);
 k32 last=resource_usage(resource_slots-1)->generation;
 resource_begin(resource_slots-1);
 assert(resource_usage(resource_slots-1)->generation!=last);
 /* An owner above both the old 32-bit mask and the 40-entry table can
  * exhaust its budget and fault independently. Reuse clears all state. */
 assert(!resource_budget(40,1));resource_charge(40,308);
 assert(resource_exhausted(40)&&!resource_exhausted(39));
 resource_event(40,K386_EVENT_FAULT,K386_REASON_FAULT,&f,0x1234,14);
 assert(bank[40]->usage.last_fault==14&&bank[40]->usage.last_cr2==0x1234);
 k32 survivor=resource_usage(39)->generation;
 trim(40);
 assert(resource_priority(40,1)==87);
 assert(resource_pick(all)>=0);
 append_owner();
 assert(!resource_exhausted(40)&&!resource_usage(40)->last_fault);
 assert(resource_usage(39)->generation==survivor);
 trim(4);
 endurance();
 schedule_keys();
 idle_wait();
 foreground();
 return 0;
}
