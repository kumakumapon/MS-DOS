/* Accounting lives in host-owned memory. The two original ABI records
 * stay resident while extended PM32 records follow their task views. */
#include "resources.h"
#ifdef K32_HOST
#include "../k38632/host.h"
#define RESOURCE_MAGIC {'K','3','2','S','Y','S','0','1'}
#else
#define RESOURCE_MAGIC {'K','3','8','6','S','Y','S','1'}
#endif
K386Resources k386_resources __attribute__((aligned(4)))={.signature=RESOURCE_MAGIC,.version=1,.size=sizeof(K386Resources)};
#ifdef K32_HOST
unsigned resource_slots=2;
static unsigned yield_owner;
static K386Usage extra_usage[2];
static int credits[4];
static K386ResourceSlot stage;
static int *credit(unsigned id){return id<4?&credits[id]:&stage.score;}
void resource_store(unsigned id){
    if(id>=4)host_task_write(id,sizeof(K32HostView),&stage,sizeof stage);
}
#else
static int score[K386_RESOURCE_SLOTS];
#endif
K386Usage *resource_usage(unsigned id){
#ifdef K32_HOST
 if(id>=4){host_task_read(id,sizeof(K32HostView),&stage,sizeof stage);return &stage.usage;}
 if(id>=2)return &extra_usage[id-2];
#endif
 return &k386_resources.usage[id];
}
static unsigned turn;
static k32 next_generation;
#ifdef K32_HOST
void resource_reset(unsigned id){
    if(id>=4)stage=(K386ResourceSlot){.usage.priority=K386_NORMAL};
    else{*resource_usage(id)=(K386Usage){.priority=K386_NORMAL};credits[id]=0;}
    resource_store(id);
}
#endif
void resource_init(void){
#ifdef K32_HOST
    for(unsigned id=0;id<4;id++)resource_reset(id);
#else
    for(unsigned id=0;id<K386_RESOURCE_SLOTS;id++){
        *resource_usage(id)=(K386Usage){.priority=K386_NORMAL};score[id]=0;
    }
#endif
    turn=0;next_generation=0;
#ifdef K32_HOST
    yield_owner=0;
#endif
}
#ifdef K32_HOST
/* Return zero on malformed keys. Existing clients use 0..8 without a hint. */
unsigned resource_slices(unsigned key,unsigned dynamic,unsigned capacity,unsigned *focus){
    *focus=K386_SLOT_LIMIT;
    if(key<=8)return key?key:1;
    unsigned id=(key>>4)&255,slices=key&15;
    if(!dynamic||(key&~0xfffu)!=K386_SCHEDULE_FOCUS||id>=capacity||!slices||slices>8)return 0;
    *focus=id;
    return slices;
}
/* Smooth weighted round robin. Blocked tasks never accumulate credits. */
int resource_pick_hint(const k8 *ready,unsigned focus){
    /* An overrun yields one dispatch when another owner is ready.
     * Never idle a single runnable owner or accumulate blocked credit. */
    int best=0;unsigned skip=0;
    if(yield_owner){
        for(unsigned i=0;i<resource_slots;i++)if(ready[i]&&i+1!=yield_owner){skip=yield_owner;break;}
        yield_owner=0;
    }
#else
int resource_pick(unsigned runnable){
#endif
    int chosen=-1,total=0;
    for(unsigned n=0;n<resource_slots;n++){
        unsigned id=(turn+n)%resource_slots;
#ifdef K32_HOST
        K386Usage *u=resource_usage(id);
        int *current=credit(id);
        if(!ready[id]||skip==id+1){
            if(*current){*current=0;resource_store(id);}
            continue;
        }
        unsigned weight=1u<<u->priority;
        /* Keep explicit low/high weights and all existing credits on a
         * focus change. Only the current normal task gets a 3:2 share. */
        if(id==focus&&u->priority==K386_NORMAL)weight++;
        total+=weight;*current+=weight;
        if(chosen<0||*current>best){chosen=id;best=*current;}
        resource_store(id);
#else
        if(!(runnable&(1u<<id))){score[id]=0;continue;}
        unsigned weight=1u<<resource_usage(id)->priority;
        total+=weight;score[id]+=weight;
        if(chosen<0||score[id]>score[chosen])chosen=id;
#endif
    }
    if(chosen>=0){
#ifdef K32_HOST
        resource_usage(chosen);*credit(chosen)=best-total;resource_store(chosen);
#else
        score[chosen]-=total;
#endif
        turn=(chosen+1)%resource_slots;
    }
    return chosen;
}
int resource_priority(unsigned id,unsigned priority){
    if(id>=resource_slots||priority>K386_HIGH)return 87;
    resource_usage(id)->priority=priority;
#ifdef K32_HOST
    resource_store(id);
    for(unsigned i=0;i<resource_slots;i++){
        resource_usage(i);*credit(i)=0;resource_store(i);
    }
#else
    for(unsigned i=0;i<K386_RESOURCE_SLOTS;i++)score[i]=0;
#endif
    return 0;
}
int resource_budget(unsigned id,unsigned milliseconds){
    if(id>=resource_slots||milliseconds>60000)return 87;
    resource_usage(id)->limit_ticks=(k32)milliseconds*3072/10;
#ifdef K32_HOST
    resource_store(id);
#endif
    return 0;
}
void resource_begin(unsigned id){
#ifdef K32_HOST
    if(yield_owner==id+1)yield_owner=0;
#endif
    K386Usage *u=resource_usage(id);
    k32 limit=u->limit_ticks;unsigned priority=u->priority;
    /* A per-program priority must not follow a slot into its next task. */
    if(u->reserved&K386_PROFILE_PRIORITY)priority=K386_NORMAL;
    int collision;
    do{if(++next_generation==0)next_generation=1;collision=0;
       for(unsigned i=0;i<resource_slots;i++)if(resource_usage(i)->generation==next_generation)collision=1;
    }while(collision);
#ifdef K32_HOST
    u=resource_usage(id);
#endif
    *u=(K386Usage){.generation=next_generation,.limit_ticks=limit,.priority=priority};
#ifdef K32_HOST
    *credit(id)=0;resource_store(id);
#else
    score[id]=0;
#endif
}
void resource_charge(unsigned id,k32 elapsed){
#ifdef K32_HOST
    yield_owner=elapsed>=K386_ARTIC_SECOND/100?id+1:0;
#endif
    K386Usage *u=resource_usage(id);
    if(elapsed>~(k32)0-u->cpu_ticks)u->cpu_ticks=~(k32)0;else u->cpu_ticks+=elapsed;
    if(u->runs!=~(k32)0)u->runs++;
#ifdef K32_HOST
    resource_store(id);
#endif
}
int resource_exhausted(unsigned id){K386Usage *u=resource_usage(id);return u->limit_ticks&&u->cpu_ticks>=u->limit_ticks;}
void resource_event(unsigned id,unsigned type,unsigned reason,const K386Frame *f,k32 cr2,unsigned fault){
    K386Resources *r=&k386_resources;K386Usage *u=resource_usage(id);
    if(++r->sequence==0)r->sequence=1;
    K386Event *e=&r->event[r->next];
    *e=(K386Event){.sequence=r->sequence,.generation=u->generation,.cpu_ticks=u->cpu_ticks,
        .eip=f?f->eip:0,.cr2=cr2,.session=id,.type=type,.reason=reason,.fault=fault,
        .psp=u->psp,.cs=f?f->cs:0};
    r->next=(r->next+1)%K386_EVENTS;if(r->count<K386_EVENTS)r->count++;
    if(reason){u->reason=reason;u->last_eip=e->eip;u->last_cr2=cr2;u->last_fault=fault;u->last_cs=e->cs;}
#ifdef K32_HOST
    if(reason)resource_store(id);
#endif
}
_Static_assert(sizeof(K386Usage)==60,"resource usage ABI");
_Static_assert(sizeof(K386Event)==32,"resource journal ABI");
_Static_assert(sizeof(K386Resources)==1084,"resource discovery ABI");
