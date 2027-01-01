#include "xmem.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *store[64],guest[2][0xa0000],bounce[K386_TRANSFER];
static unsigned sizes[64],next=1,writes,fail_new,fail_write,fail_free;
static k16 slots[2][23],saved[2][4*KX_BLOCKS],pins[64];
static k32 address=0x110400;
k16 *xmem_saved(unsigned id){return saved[id];}
k16 *xmem_frame(unsigned id){assert(id<2);return slots[id];}
int xmem_pin(k16 h,k32 *a){assert(store[h]&&!pins[h]);if(!address)return 0;pins[h]=1;*a=address;return 1;}
int xmem_unpin(k16 h){assert(store[h]&&pins[h]);pins[h]=0;return 1;}
int xmem_new(k16 kb,k16 *h){if(fail_new)return 0;assert(next<64);*h=next++;sizes[*h]=kb*1024;store[*h]=malloc(sizes[*h]);assert(store[*h]);memset(store[*h],0xcd,sizes[*h]);return 1;}
int xmem_resize(k16 h,k16 kb){assert(store[h]&&kb*1024u<=sizes[h]);sizes[h]=kb*1024u;return 1;}
int xmem_free(k16 h){assert(h&&store[h]);assert(!pins[h]);if(fail_free)return 0;free(store[h]);store[h]=0;return 1;}
int xmem_read(k16 h,k32 at,void *out,unsigned n){assert(h&&store[h]&&at<=sizes[h]&&n<=sizes[h]-at);memcpy(out,store[h]+at,n);return 1;}
int xmem_write(k16 h,k32 at,const void *in,unsigned n){assert(h&&store[h]&&at<=sizes[h]&&n<=sizes[h]-at);if(fail_write)return 0;writes+=n;memcpy(store[h]+at,in,n);return 1;}
int xmem_guest(unsigned id,k32 at,void *buffer,unsigned n,int write){assert(id<2&&at<sizeof guest[id]&&n<=sizeof guest[id]-at);if(write)memcpy(guest[id]+at,buffer,n);else memcpy(buffer,guest[id]+at,n);return 1;}
static K386Frame frame(unsigned op,k16 token){K386Frame f={0};f.ebx=op;f.edx=token;f.es=0x2000;f.edi=5;return f;}
static unsigned run(unsigned id,k16 owner,K386Frame *f){int pending=xmem_service(id,owner,f,bounce);assert(!pending);assert((f->eax!=0)==((f->eflags&1)!=0));return f->eax;}
static k16 alloc(unsigned id,k16 owner,unsigned kb){K386Frame f=frame(KX_ALLOC,0);f.ecx=kb;unsigned slices=0;do{writes=0;slices++;}while(xmem_service(id,owner,&f,bounce)&&writes<=KX_ZERO_SLICE&&slices<600);assert(!f.eax&&!(f.eflags&1)&&f.edx);assert(writes<=KX_ZERO_SLICE);return f.edx;}
static unsigned active(void){unsigned n=0;for(unsigned i=1;i<next;i++)n+=store[i]!=0;return n;}
#include "profile.h"
static unsigned limit=8192;
unsigned xmem_quota(unsigned id){return id?8192:limit;}
int main(void){
    const unsigned char data[]="TEST.COM 1 8 0\r\ntest.com 2 4 3\nTEST.COM 0 9 1";
    K386Profile p=profile_read(data,sizeof data-1,"TEST.COM");
    assert(p.active&&p.priority==2&&p.mib==4&&p.mode==3);
    assert(!profile_read(data,sizeof data-1,"TEST.CO").active);
    limit=p.mib*1024;
    K386Frame check=frame(KX_ALLOC,0);check.ecx=4097;
    assert(run(0,0x8000,&check)==87);
    check=frame(KX_AVAILABLE,0);assert(!run(0,0x8000,&check)&&check.ecx==4096&&check.edx==4096);
    limit=8192;
    K386Frame f=frame(KX_QUERY,0);assert(!xmem_service(0,0x8000,&f,bounce)&&f.eax==0x389d&&f.ebx==KX_VERSION&&f.ecx==8192&&f.edx==4096);
    k16 a=alloc(0,0x8000,1024),b=alloc(1,0x8000,1024);assert(a!=b);
    limit=4096;
    check=frame(KX_AVAILABLE,0);assert(!run(0,0x8000,&check)&&check.ecx==3072);
    check=frame(KX_AVAILABLE,0);assert(!run(1,0x8000,&check)&&check.ecx==7168);
    check=frame(KX_EMS_ALLOC,0);check.ecx=3088;assert(run(0,0x8001,&check)==8);
    limit=8192;
    KXBlock *block=&k386_xmem.blocks[0][0];assert(block->bytes==1024*1024&&block->initialized==block->bytes);
    for(unsigned i=0;i<block->bytes;i++)assert(store[block->handle][i]==0);
    f=frame(KX_SIZE,a);assert(!run(0,0x8000,&f)&&f.ecx==1024);
    f=frame(KX_SIZE,a);assert(run(1,0x8000,&f)==6);
    f=frame(KX_SIZE,a);assert(run(0,0x8001,&f)==6);
    for(unsigned i=0;i<5;i++)guest[0][0x20005+i]=0x31+i;
    f=frame(KX_WRITE,a);f.esi=65535;f.ecx=5;assert(!run(0,0x8000,&f));
    memset(guest[0]+0x20005,0,5);f.ebx=KX_READ;assert(!run(0,0x8000,&f));for(unsigned i=0;i<5;i++)assert(guest[0][0x20005+i]==0x31+i);
    /* Public 4 KiB transfers cross the smaller resident scratch boundary. */
    for(unsigned i=0;i<KX_CHUNK;i++)guest[0][0x20005+i]=i*17;
    f=frame(KX_WRITE,a);f.ecx=KX_CHUNK;f.esi=65535;assert(!run(0,0x8000,&f));
    memset(guest[0]+0x20005,0,KX_CHUNK);f.ebx=KX_READ;assert(!run(0,0x8000,&f));
    for(unsigned i=0;i<KX_CHUNK;i++)assert(guest[0][0x20005+i]==(unsigned char)(i*17));
    f=frame(KX_READ,a);f.ecx=1;assert(run(1,0x8000,&f)==6);assert(run(0,0x7000,&f)==6);
    f=frame(KX_FREE,a);assert(run(1,0x8000,&f)==6&&run(0,0x7000,&f)==6);
    f=frame(KX_READ,a);f.ecx=1;f.esi=1024*1024;assert(run(0,0x8000,&f)==87);
    f.esi=0xffffffff;assert(run(0,0x8000,&f)==87);f.esi=0;f.ecx=4097;assert(run(0,0x8000,&f)==87);
    f.ecx=2;f.edi=65535;assert(run(0,0x8000,&f)==87);f.edi=0;f.es=0xa000;assert(run(0,0x8000,&f)==87);
    f.es=0x9fff;f.edi=15;assert(run(0,0x8000,&f)==87);f.ecx=1;assert(!run(0,0x8000,&f));
    f=frame(KX_READ,a);f.esi=1024*1024;assert(!run(0,0x8000,&f)); /* empty range at end */
    f=frame(KX_ALLOC,0);f.ecx=0;assert(run(0,0x8000,&f)==87);f.ecx=65537;assert(run(0,0x8000,&f)==87);
    f.ecx=8192;assert(run(0,0x8000,&f)==8); /* quota shared with parent */
    k16 child=alloc(0,0x7000,128);xmem_release(0,0x7000);f=frame(KX_READ,child);assert(run(0,0x7000,&f)==6);
    f=frame(KX_READ,a);f.ecx=1;assert(!run(0,0x8000,&f));
    fail_free=1;f=frame(KX_FREE,a);assert(run(0,0x8000,&f)==8&&active()==2);fail_free=0;assert(!run(0,0x8000,&f));assert(run(0,0x8000,&f)==6);
    k16 c=alloc(0,0x8000,1024);assert(c!=a);f=frame(KX_READ,a);assert(run(0,0x8000,&f)==6);
    xmem_release(0,0);xmem_release(1,0);assert(active()==0);
    for(unsigned i=0;i<KX_BLOCKS;i++)alloc(0,0x8000,1);
    f=frame(KX_ALLOC,0);f.ecx=1;assert(run(0,0x8000,&f)==8);xmem_release(0,0);
    k16 full=alloc(0,0x8000,8192);(void)full;unsigned count;assert(xmem_used(0,0,&count)==8192&&count==1);xmem_release(0,0);
    fail_new=1;f=frame(KX_ALLOC,0);f.ecx=1;assert(run(0,0x8000,&f)==8&&active()==0);fail_new=0;
    fail_write=1;assert(run(0,0x8000,&f)==8&&active()==0);fail_write=0;
    /* Cancel a not-yet-published allocation, as End/fault/replacement does. */
    f=frame(KX_ALLOC,0);f.ecx=1024;writes=0;assert(xmem_service(0,0x8000,&f,bounce)==1);assert(writes==KX_ZERO_SLICE&&k386_xmem.pending[0]);
    xmem_release(0,0);assert(!active()&&!k386_xmem.pending[0]);
    /* Failed automatic frees must not authorize a future process with the same PSP. */
    k16 orphan=alloc(0,0x8000,1);fail_free=1;xmem_release(0,0x8000);
    f=frame(KX_READ,orphan);f.ecx=1;assert(run(0,0x8000,&f)==6&&active()==1);
    fail_free=0;xmem_release(0,0);assert(!active());
    f=frame(KX_ALLOC,0);f.ecx=1024;assert(xmem_service(0,0x8000,&f,bounce));
    fail_free=fail_write=1;assert(run(0,0x8000,&f)==8&&!k386_xmem.pending[0]);
    fail_free=fail_write=0;f=frame(KX_ALLOC,0);f.ecx=1;assert(!run(0,0x8000,&f));
    xmem_release(0,0);assert(!active());
    /* Locks pin once, reject a foreign PSP and cannot wrap or leak on exit. */
    a=alloc(0,0x8000,32);f=frame(KX_LOCK,a);
    assert(run(0,0x7000,&f)==0xa2);
    for(unsigned i=0;i<255;i++){
        f=frame(KX_LOCK,a);assert(!run(0,0x8000,&f)&&f.edx==16&&!f.ecx);
    }
    f=frame(KX_LOCK,a);assert(run(0,0x8000,&f)==0xac);
    f=frame(KX_FREE,a);assert(run(0,0x8000,&f)==0xab);
    f=frame(KX_UNLOCK,a);assert(!run(0,0x8000,&f));
    f=frame(KX_XMS_INFO,a);assert(!run(0,0x8000,&f)&&f.edx==254);
    xmem_release(0,0x8000);assert(!active());
    f=frame(KX_EMS_ALLOC,0);f.ecx=17;assert(run(0,0x8000,&f)==87);
    f.ecx=16;address=0;assert(run(0,0x8000,&f)==8&&!active());
    address=0x2000000-16384;assert(run(0,0x8000,&f)==8&&!active());
    address=0x110400;f.ecx=32;assert(xmem_service(0,0x8000,&f,bounce)==1);
    assert(!run(0,0x8000,&f));a=f.edx;
    assert(store[block->handle][3071]==0xcd&&!store[block->handle][3072+32767]);
    f=frame(KX_LOCK,a);assert(run(0,0x8000,&f)==0xa2);
    f=frame(KX_MAP,a);f.edi=0;f.ecx=1;
    assert(run(0,0x7000,&f)==0x83&&run(1,0x8000,&f)==0x83);
    assert(!run(0,0x8000,&f)&&slots[0][0]==0x115);
    f.ecx=2;assert(run(0,0x8000,&f)==0x8a&&slots[0][0]==0x115);
    f.edi=4;assert(run(0,0x8000,&f)==0x8b);
    f.edi=3;f.ecx=0;assert(!run(0,0x8000,&f)&&slots[0][3]==0x111);
    f.ecx=65535;assert(!run(0,0x8000,&f)&&!slots[0][3]);
    f=frame(KX_SAVE,a);assert(!run(0,0x8000,&f)&&run(0,0x8000,&f)==0x8d);
    f=frame(KX_MULTI,a);f.ds=0x2000;f.ecx=2;
    k16 pairs[]={0,0,2,1};memcpy(guest[0]+0x20000,pairs,sizeof pairs);
    assert(run(0,0x8000,&f)==0x8a&&slots[0][0]==0x115);
    pairs[2]=1;memcpy(guest[0]+0x20000,pairs,sizeof pairs);
    assert(!run(0,0x8000,&f)&&slots[0][0]==0x111&&slots[0][1]==0x115);
    f.ebx=KX_SEGMENTS;pairs[1]=0xc400;pairs[3]=0xc401;
    memcpy(guest[0]+0x20000,pairs,sizeof pairs);
    assert(run(0,0x8000,&f)==0x8b&&slots[0][1]==0x115);
    pairs[3]=0xc000;memcpy(guest[0]+0x20000,pairs,sizeof pairs);
    assert(!run(0,0x8000,&f)&&slots[0][0]==0x115&&slots[0][1]==0x111);
    f=frame(KX_RESTORE,a);assert(!run(0,0x8000,&f)&&slots[0][0]==0x115&&!slots[0][1]);
    assert(run(0,0x8000,&f)==0x8e);
    f=frame(0x100|KX_FREE,a);assert(!run(0,0x8000,&f)&&!slots[0][0]&&!active());
    a=alloc(0,0x8000,1);store[block->handle][1]=42;
    f=frame(KX_RESIZE,a);f.ecx=8;fail_write=1;
    assert(run(0,0x8000,&f)==8&&store[block->handle][1]==42);fail_write=0;
    assert(!run(0,0x8000,&f)&&f.edx==a);
    block++;assert(store[block->handle][1]==42&&!store[block->handle][1024]);
    xmem_release(0,0);
    for(unsigned region=0;region<2;region++){
        f=frame(KX_HMA+region,4096);
        while(xmem_service(0,0x8000,&f,bounce)){}
        assert(!f.eax&&slots[0][4+region]==0x111);
        assert(run(0,0x8000,&f)==(region?0xb1:0x91));
        f=frame(KX_HMA_FREE+region,region?0xd000:0);
        assert(!run(0,0x8000,&f)&&!slots[0][4+region]&&!active());
    }
    f=frame(KX_UMB,1);while(xmem_service(0,0x8000,&f,bounce)){}
    assert(f.esi==0xd000&&f.ecx==256);
    f=frame(KX_UMB,257);assert(!run(0,0x8000,&f)&&f.esi==0xd100&&f.ecx==512);
    f=frame(KX_UMB_FREE,0xd200);assert(run(0,0x8000,&f)==0xb2);
    f=frame(KX_UMB_FREE,0xd000);assert(!run(0,0x8000,&f)&&active()==1);
    f=frame(KX_UMB,4096);assert(run(0,0x8000,&f)==0xb0&&f.ecx==13*256);
    f=frame(KX_UMB,128);assert(!run(0,0x8000,&f)&&f.esi==0xd000);
    xmem_release(0,0);assert(!active());
    a=alloc(0,0x8000,6000);f=frame(KX_RESIZE,a);f.ecx=7000;
    while(xmem_service(0,0x8000,&f,bounce)){}
    assert(!f.eax&&f.edx==a);
    f.ecx=128;assert(!run(0,0x8000,&f)&&xmem_used(0,0,&count)==128);
    xmem_release(0,0);
    k386_xmem.serial=65535;f=frame(KX_ALLOC,0);f.ecx=1;assert(run(0,0x8000,&f)==8);assert(active()==0);
    puts("XMS: isolation, zeroing, bounded progress, quotas, ranges, stale handles, nested ownership and failure cleanup passed");
}
