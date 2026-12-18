#include <assert.h>
#include "../k386/resources.h"
static int pick(unsigned mask){
 k8 r[K386_RESOURCE_SLOTS]={0};for(unsigned i=0;i<4;i++)r[i]=(mask>>i)&1;
 return resource_pick(r);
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
 resource_slots=K386_RESOURCE_SLOTS;
 for(unsigned i=0;i<resource_slots;i++){
  k8 ready[K386_RESOURCE_SLOTS]={0};ready[i]=1;
  resource_begin(i);assert(resource_pick(ready)==(int)i);
  for(unsigned j=0;j<i;j++)assert(resource_usage(j)->generation!=resource_usage(i)->generation);
 }
 k8 all[K386_RESOURCE_SLOTS];unsigned samples[K386_RESOURCE_SLOTS]={0};
 for(unsigned i=0;i<resource_slots;i++){all[i]=1;resource_priority(i,K386_NORMAL);}
 for(unsigned i=0;i<resource_slots*10;i++)samples[resource_pick(all)]++;
 for(unsigned i=0;i<resource_slots;i++)assert(samples[i]==10);
 k8 pair[K386_RESOURCE_SLOTS]={0};pair[0]=pair[32]=1;
 resource_priority(32,K386_HIGH);resource_priority(0,K386_LOW);
 resource_charge(32,K386_ARTIC_SECOND/100);assert(resource_pick(pair)==0);
 pair[0]=0;resource_charge(32,K386_ARTIC_SECOND/100);assert(resource_pick(pair)==32);
 k32 last=resource_usage(resource_slots-1)->generation;
 resource_begin(resource_slots-1);
 assert(resource_usage(resource_slots-1)->generation!=last);
 return 0;
}
