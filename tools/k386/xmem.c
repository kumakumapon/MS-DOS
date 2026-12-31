/* Original K386 extension: trusted XMS handles never enter guest registers. */
#include "xmem.h"
KXMemory k386_xmem __attribute__((aligned(4)))={.signature={'K','3','8','6','X','M','S','1'},
    .version=KX_VERSION,.size=sizeof(KXMemory)};
unsigned xmem_used(unsigned id,k16 owner,unsigned *count){
    unsigned kb=0;*count=0;
    for(unsigned i=0;i<KX_BLOCKS;i++){KXBlock *b=&k386_xmem.blocks[id][i];
        if(b->handle&&(!owner||b->owner==owner)){kb+=b->bytes/1024;(*count)++;}}
    return kb;
}
static KXBlock *find(unsigned id,k16 owner,k16 token){
    for(unsigned i=0;i<KX_BLOCKS;i++){KXBlock *b=&k386_xmem.blocks[id][i];
        if(b->handle&&b->owner==owner&&b->token==token&&token)return b;}
    return 0;
}
/* Keep the published 16-byte diagnostic layout. For EMS, reserved holds
 * bit 15, KiB padding (bits 14:13) and the first pinned 4 KiB page (12:0).
 * For XMS it is the guest lock count. Only driver-validated pages enter PTEs. */
enum { EMS=0x8000, PAGE_MASK=0x1fff };
static unsigned padding(KXBlock *b){return ((b->reserved>>13)&3)*1024;}
static int pin_ems(KXBlock *b){
    k32 raw;
    if(!xmem_pin(b->handle,&raw))return 0;
    b->reserved=1; /* unwind even if the driver returned an invalid address */
    if((raw&1023)||raw<0x100000||raw>0x2000000-b->bytes-3072)return 0;
    unsigned skip=(-raw)&4095;
    b->reserved=EMS|(skip<<3)|((raw+skip)>>12);
    return 1;
}
static int drop(unsigned id,KXBlock *b){
    if(b->reserved){
        if(!xmem_unpin(b->handle))return 8;
        if(b->reserved&EMS){
            k16 *slots=xmem_frame(id);
            unsigned first=b->reserved&PAGE_MASK;
            for(unsigned i=0;i<4;i++)
                if(slots[i]>=first&&slots[i]<first+(b->bytes>>12))slots[i]=0;
            /* If the subsequent free fails, never re-map unpinned storage. */
            b->owner=0;
        }
        b->reserved=0;
    }
    if(!xmem_free(b->handle))return 8;
    if(k386_xmem.pending[id]==b->token)k386_xmem.pending[id]=0;
    *b=(KXBlock){0};return 0;
}
void xmem_release(unsigned id,k16 owner){
    for(unsigned i=0;i<KX_BLOCKS;i++){KXBlock *b=&k386_xmem.blocks[id][i];
        if(b->handle&&(!owner||b->owner==owner)){
            if(k386_xmem.pending[id]==b->token)k386_xmem.pending[id]=0;
            if(drop(id,b))b->owner=0; /* revoke authority even if the driver cannot free */
        }}
}
int xmem_service(unsigned id,k16 owner,K386Frame *f,k8 *buffer){
    unsigned op=f->ebx&65535,error=0,count;
    KXBlock *b=find(id,owner,f->edx&65535);
    /* The guest EMS entry tags size/free/move so tokens cannot be confused. */
    unsigned ems=op==KX_MAP||op==0x100+KX_SIZE||
                 (op>=0x100+KX_FREE&&op<=0x100+KX_WRITE);
    if(b&&!!(b->reserved&EMS)!=ems)b=0;
    if(ems)op&=~0x100u;
    f->eflags&=~1u;
    if(op==KX_QUERY){f->eax=0x389d;f->ebx=KX_VERSION;f->ecx=KX_QUOTA_KB;f->edx=KX_CHUNK;return 0;}
    if(op==KX_USAGE){f->ecx=xmem_used(id,0,&count);f->edx=count;f->esi=xmem_used(id,owner,&count);f->edi=count;}
    else if(op==KX_EMS_USAGE){
        f->edi=0;
        for(unsigned i=0;i<KX_BLOCKS;i++){
            KXBlock *entry=&k386_xmem.blocks[id][i];
            if(entry->owner==owner&&(entry->reserved&EMS))f->edi++;
        }
    }
    else if(op==KX_ALLOC||op==KX_EMS_ALLOC){
        if(k386_xmem.pending[id])b=find(id,owner,k386_xmem.pending[id]);
        else{
            unsigned kb=f->ecx,used=xmem_used(id,0,&count);
            if(!kb||kb>KX_QUOTA_KB||(op==KX_EMS_ALLOC&&(kb&15)))error=87;
            else if(kb>KX_QUOTA_KB-used||count==KX_BLOCKS||k386_xmem.serial==65535)error=8;
            else{
                for(unsigned i=0;i<KX_BLOCKS;i++)if(!k386_xmem.blocks[id][i].handle){b=&k386_xmem.blocks[id][i];break;}
                k16 handle=0;
                if(!xmem_new(kb+(op==KX_EMS_ALLOC?3:0),&handle))error=8;
                else{
                    *b=(KXBlock){(k32)kb*1024,0,owner,handle,++k386_xmem.serial,0};
                    if(op==KX_EMS_ALLOC&&!pin_ems(b)){
                        if(drop(id,b))b->owner=0;
                        error=8;
                    }else k386_xmem.pending[id]=b->token;
                }
            }
        }
        if(!error){
            if(!b)error=6;
            else{
                for(unsigned i=0;i<K386_TRANSFER;i++)buffer[i]=0;
                unsigned budget=KX_ZERO_SLICE;
                while(b->initialized<b->bytes&&budget){unsigned n=b->bytes-b->initialized;if(n>K386_TRANSFER)n=K386_TRANSFER;
                    if(!xmem_write(b->handle,padding(b)+b->initialized,buffer,n)){
                        k386_xmem.pending[id]=0;if(drop(id,b))b->owner=0;error=8;break;
                    }
                    b->initialized+=n;budget-=n;}
                if(!error&&b->initialized<b->bytes)return 1;
                if(!error){f->edx=b->token;k386_xmem.pending[id]=0;}
            }
        }
    }else if(op==KX_MAP){
        if(f->edi>=4)error=0x8b;
        else if(f->ecx==65535)xmem_frame(id)[f->edi]=0;
        else if(!b||!(b->reserved&EMS)||b->initialized!=b->bytes)error=0x83;
        else if(f->ecx>=b->bytes>>14)error=0x8a;
        else xmem_frame(id)[f->edi]=(b->reserved&PAGE_MASK)+f->ecx*4;
    }else if(op==KX_LOCK||op==KX_UNLOCK){
        if(!b||(b->reserved&EMS)||b->initialized!=b->bytes)error=0xa2;
        else if(op==KX_LOCK){
            k32 raw;
            if(b->reserved==255||(!b->reserved&&!xmem_pin(b->handle,&raw)))error=0xac;
            else{
                /* Stable, non-overlapping guest addresses, never host DMA addresses. */
                b->reserved++;
                f->edx=16+(b-k386_xmem.blocks[id])*(KX_QUOTA_KB/64);
                f->ecx=0;
            }
        }else if(!b->reserved||(b->reserved==1&&!xmem_unpin(b->handle)))error=0xaa;
        else b->reserved--;
    }else if(op==KX_FREE)error=!b?6:(!(b->reserved&EMS)&&b->reserved)?0xab:drop(id,b);
    else if(op==KX_SIZE||op==KX_XMS_INFO){
        if(!b||b->initialized!=b->bytes)error=6;
        else{f->ecx=b->bytes/1024;if(op==KX_XMS_INFO)f->edx=b->reserved;}
    }
    else if(op==KX_READ||op==KX_WRITE){
        k32 n=f->ecx,off=f->edi&65535,at=(f->es&65535)*16+off;
        if(!b||b->initialized!=b->bytes)error=6;
        else if(n>KX_CHUNK||off+n>0x10000||at>=0xa0000||n>0xa0000-at||f->esi>b->bytes||n>b->bytes-f->esi)error=87;
        else for(unsigned done=0;done<n&&!error;){unsigned chunk=n-done;if(chunk>K386_TRANSFER)chunk=K386_TRANSFER;
            if(op==KX_READ){if(!xmem_read(b->handle,padding(b)+f->esi+done,buffer,chunk)||!xmem_guest(id,at+done,buffer,chunk,1))error=8;}
            else if(!xmem_guest(id,at+done,buffer,chunk,0)||!xmem_write(b->handle,padding(b)+f->esi+done,buffer,chunk))error=8;
            done+=chunk;
        }
    }else error=1;
    f->eax=error;if(error)f->eflags|=1;return 0;
}
_Static_assert(sizeof(KXBlock)==16,"XMS diagnostic block layout");
_Static_assert(sizeof(KXMemory)==276,"XMS diagnostic layout");
