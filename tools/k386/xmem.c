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
            if(slots[5]==first)for(unsigned i=6;i<22;i++)slots[i]=0;
            /* Invalidate this handle's snapshot and scrub references in all
             * snapshots before a driver can recycle the physical pages. */
            k16 *saved=xmem_saved(id);
            saved[4*(b-k386_xmem.blocks[id])]=0;
            for(unsigned i=0;i<6+4*KX_BLOCKS;i++){
                k16 *item=i<6?slots+i:saved+(i-6);
                unsigned page=*item&PAGE_MASK;
                if(page>=first&&page<first+(b->bytes>>12))*item&=EMS;
            }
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
    unsigned segments=op==KX_SEGMENTS;
    if(segments)op=KX_MULTI;
    /* The guest EMS entry tags size/free/move so tokens cannot be confused. */
    unsigned ems=(op>=KX_SAVE&&op<=KX_MULTI)||op==KX_MAP||op==0x100+KX_SIZE||
                 (op>=0x100+KX_FREE&&op<=0x100+KX_WRITE);
    k16 *high=xmem_frame(id)+4;
    if(b&& (!!(b->reserved&EMS)!=ems || (ems&&
       ((b->reserved&PAGE_MASK)==high[0]||(b->reserved&PAGE_MASK)==high[1]))))b=0;
    if(ems)op&=~0x100u;
    f->eflags&=~1u;
    unsigned quota=xmem_quota(id);
    if(op==KX_AVAILABLE){f->ecx=quota-xmem_used(id,0,&count);f->edx=quota;f->eax=0;return 0;}
    if(op==KX_QUERY){f->eax=0x389d;f->ebx=KX_VERSION;f->ecx=quota;f->edx=KX_CHUNK;return 0;}
    unsigned region=op-KX_HMA;
    k16 *tags=high+2;
    unsigned pages=((f->edx&65535)+255)>>8,first=16;
    if(op==KX_A20){
        unsigned fn=f->ecx;
        if(fn<3||fn>7)error=1;
        else{if(fn!=7)high[18]=!(fn&1);f->ecx=!high[18];f->ebx=fn;}
        goto done;
    }
    if(region==1){
        unsigned run=0,best=0;
        for(unsigned i=0;i<16;i++){
            run=tags[i]?0:run+1;
            if(run>best)best=run;
            if(run==pages&&pages){first=i+1-pages;break;}
        }
        if(first==16){error=best?0xb0:0xb1;f->ecx=best*256;goto done;}
        if(high[1])goto assign_umb;
    }
    if(region==3){
        unsigned seg=f->edx&65535,start=(seg-0xd000)>>8;
        if(start>=16||(seg&255)||tags[start]!=start+1){error=0xb2;goto done;}
        unsigned other=0;
        for(unsigned i=0;i<16;i++)if(tags[i]&&tags[i]!=start+1)other++;
        if(other){
            for(unsigned i=start;i<16&&tags[i]==start+1;i++)tags[i]=0;
            goto done;
        }
    }
    if(region<2){
        if(high[region]){error=region?0xb1:0x91;goto done;}
        op=KX_EMS_ALLOC;f->ecx=64;
    }else if(region<4){
        unsigned page=high[region-2];
        error=region==2?0x93:0xb2;
        for(unsigned i=0;i<KX_BLOCKS&&page;i++){
            KXBlock *item=&k386_xmem.blocks[id][i];
            if(item->owner==owner&&(item->reserved&EMS)&&(item->reserved&PAGE_MASK)==page)
                error=drop(id,item);
        }
        goto done;
    }
    if(op==KX_USAGE){f->ecx=xmem_used(id,0,&count);f->edx=count;f->esi=xmem_used(id,owner,&count);f->edi=count;}
    else if(op==KX_EMS_USAGE){
        f->edi=0;
        for(unsigned i=0;i<KX_BLOCKS;i++){
            KXBlock *entry=&k386_xmem.blocks[id][i];
            if(entry->owner==owner&&(entry->reserved&EMS)&&(entry->reserved&PAGE_MASK)!=high[0]&&(entry->reserved&PAGE_MASK)!=high[1])f->edi++;
        }
    }
    else if(op==KX_RESIZE&&(!b||b->reserved))error=b?0xab:0xa2;
    else if(op==KX_RESIZE&&f->ecx&&f->ecx<=b->bytes/1024){
        if(f->ecx==b->bytes/1024||xmem_resize(b->handle,f->ecx))
            b->bytes=b->initialized=f->ecx*1024;
        else error=8;
    }
    else if(op==KX_ALLOC||op==KX_EMS_ALLOC||op==KX_RESIZE){
        KXBlock *old=op==KX_RESIZE?b:0;
        if(k386_xmem.pending[id])b=find(id,owner,k386_xmem.pending[id]);
        else{
            unsigned kb=f->ecx,used=xmem_used(id,0,&count);
            /* Growth may temporarily hold both blocks, but only the final
             * size counts against the VM's logical allocation limit. */
            if(old)used-=old->bytes/1024;
            if(!kb||kb>quota||(op==KX_EMS_ALLOC&&(kb&15)))error=87;
            else if(used>quota||kb>quota-used||count==KX_BLOCKS||k386_xmem.serial==65535)error=8;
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
                    /* Sizes are whole KiB. Retain the old token and contents until
                     * the replacement is completely copied and zero-extended. */
                    if((old&&b->initialized<old->bytes&&!xmem_read(old->handle,b->initialized,buffer,n))||
                       !xmem_write(b->handle,padding(b)+b->initialized,buffer,n)){
                        k386_xmem.pending[id]=0;if(drop(id,b))b->owner=0;error=8;break;
                    }
                    b->initialized+=n;budget-=n;
                    if(old&&b->initialized==old->bytes)for(unsigned i=0;i<K386_TRANSFER;i++)buffer[i]=0;}
                if(!error&&b->initialized<b->bytes)return 1;
                if(!error&&old){
                    k16 token=old->token;
                    if(drop(id,old)){if(drop(id,b))b->owner=0;k386_xmem.pending[id]=0;error=8;}
                    else b->token=token;
                }
                if(!error){
                    if(region<2)high[region]=b->reserved&PAGE_MASK;
                    else f->edx=b->token;
                    k386_xmem.pending[id]=0;
                }
            }
        }
    }else if(op>=KX_SAVE&&op<=KX_MULTI){
        k16 *slots=xmem_frame(id);
        if(!b||b->initialized!=b->bytes)error=0x83;
        else if(op==KX_MULTI){
            unsigned n=f->ecx,off=f->esi&65535,at=(f->ds&65535)*16+off;
            k16 *pairs=(k16 *)buffer;
            if(n>4||off+4*n>65536||at+4*n>0xa0000||!xmem_guest(id,at,buffer,4*n,0))error=0x8b;
            /* Validate the entire list before changing any slot. */
            for(unsigned i=0;i<n&&!error;i++){
                if(segments){
                    unsigned seg=pairs[2*i+1];
                    if(seg<0xc000||seg>=0xd000||(seg&1023)){error=0x8b;break;}
                    pairs[2*i+1]=(seg-0xc000)>>10;
                }
                if(pairs[2*i+1]>=4)error=0x8b;
                else if(pairs[2*i]!=65535&&pairs[2*i]>=b->bytes>>14)error=0x8a;
            }
            if(!error)for(unsigned i=0;i<n;i++)
                slots[pairs[2*i+1]]=pairs[2*i]==65535?0:(b->reserved&PAGE_MASK)+4*pairs[2*i];
        }else{
            k16 *saved=xmem_saved(id)+4*(b-k386_xmem.blocks[id]);
            if(op==KX_SAVE){
                if(saved[0]&EMS)error=0x8d;
                else{for(unsigned i=0;i<4;i++)saved[i]=slots[i];saved[0]|=EMS;}
            }else if(!(saved[0]&EMS))error=0x8e;
            else{for(unsigned i=0;i<4;i++)slots[i]=saved[i]&PAGE_MASK;saved[0]=0;}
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
    if(region==1&&!error){
assign_umb:
        for(unsigned i=first;i<first+pages;i++)tags[i]=first+1;
        f->esi=0xd000+first*256;f->ecx=pages*256;
    }
done:
    f->eax=error;if(error)f->eflags|=1;return 0;
}
_Static_assert(sizeof(KXBlock)==16,"XMS diagnostic block layout");
_Static_assert(sizeof(KXMemory)==276,"XMS diagnostic layout");
