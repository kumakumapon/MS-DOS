/* CPU stores trapped by read-only private VRAM PTEs. No emulated address
 * reaches a host port or an arbitrary XMS address. */
#include "charger.h"
#include "../k386/backing.h"

static unsigned reg16(const K386Frame *f,unsigned r){
 switch(r){
 case 0:return f->eax;
 case 1:return f->ecx;
 case 2:return f->edx;
 case 3:return f->ebx;
 case 4:return f->esp;
 case 5:return f->ebp;
 case 6:return f->esi;
 default:return f->edi;
 }
}

/* EGC truth table index is (CPU source << 2) | (destination << 1) | pattern.
 * Compute all bits of one byte or word at once. */
static unsigned raster(unsigned table,unsigned src,unsigned dst,unsigned pat){
 unsigned out=0;
 for(unsigned i=0;i<8;i++)if(table&(1u<<i))
  out|=(i&4?src:~src)&(i&2?dst:~dst)&(i&1?pat:~pat);
 return out;
}
static int paint(KvVideo *v,const KvMemory *io,unsigned off,unsigned bytes,unsigned size,unsigned cpu){
 unsigned egc=v->egc_enabled,select=v->egc[1]&0x6000,op=v->egc[2];
 unsigned inhibit=egc?v->egc[0]:v->grcg;
 if(egc){
  /* Aligned CPU transfer, CPU source ROP or constant foreground/background.
   * Refuse VRAM source latches, pattern loads and shifted transfers. */
  if((size==2&&(off&1))||v->egc[6]||v->egc[7]!=15)return -38;
  if(op&0x1800){
   if(select==0x6000||(op&0x300))return -38;
   if((op&0x1800)==0x0800){
    if(!(op&0x400))return -38;
    if(!select&&((op^(op>>1))&0x55))return -38;
   }else if((op&0x1800)!=0x1000||!select)return -38;
  }
 }
 for(unsigned plane=0;plane<4;plane++){
  if(inhibit&(1u<<plane))continue;
  unsigned address=kv_page_plane(v,plane,0)+off;
  unsigned pattern=egc?0u-((v->egc[select==0x4000?3:5]>>plane)&1):257u*v->tile[plane];
  unsigned char buf[1024];
  for(unsigned done=0;done<bytes;){
   unsigned n=bytes-done;
   if(n>sizeof buf)n=sizeof buf;
   if(!io->read(io->context,address+done,buf,n))return -5;
   for(unsigned i=0;i<n;i++){
    unsigned shift=size==2?(i&1)*8:0,src=cpu>>shift,dst=buf[i];
    unsigned data=pattern,mask=v->grcg&64?src:255;
    if(egc){
     mask=v->egc[4]>>(((off+i)&1)*8);
     if((op&0x1800)==0x0800)data=raster(op,src,dst,pattern);
     else if(!(op&0x1800))data=src;
    }
    buf[i]=(dst&~mask)|(data&mask);
   }
   /* XMS moves are even-sized. For an odd count, write the trailing byte
    * separately via the driver's neighbour-preserving byte transfer. */
   if(n>1&&!io->write(io->context,address+done,buf,n&~1u))return -5;
   if((n&1)&&!io->write(io->context,address+done+n-1,buf+n-1,1))return -5;
   done+=n;
  }
 }
 return KV_CHANGED;
}

int kv_store(KvVideo *v,KvPacket *p,K386Frame *f,const KvMemory *io){
 unsigned at=p->port,ip=f->eip&65535,pc=(f->cs&65535)*16+ip;
 if(!(v->grcg&128)||!((at>=0xa8000&&at<0xc0000)||(at>=0xe0000&&at<0xe8000)))return -38;
 if(pc>=K386_RAM)return -22;
 unsigned char code[8]={0};
 unsigned n=K386_RAM-pc;
 if(n>65536-ip)n=65536-ip;
 if(n>sizeof code)n=sizeof code;
 if(!io->read(io->context,pc,code,n))return -5;

 /* At most one segment override or REP. The largest encoding is a segment
  * prefix, C7, ModRM, a 16-bit displacement and a 16-bit immediate. */
 unsigned seg=f->ds,i=0,rep=0;
 switch(code[0]){
 case 0x26:seg=f->es;i++;break;
 case 0x2e:seg=f->cs;i++;break;
 case 0x36:seg=f->ss;i++;break;
 case 0x3e:i++;break;
 case 0x64:seg=f->fs;i++;break;
 case 0x65:seg=f->gs;i++;break;
 case 0xf3:rep=1;i++;break;
 }
 unsigned op=code[i++],size=1+(op&1),value=f->eax,offset=0;
 unsigned stos=(op&~1u)==0xaa;
 if(rep&&!stos)return -38;
 if(stos){
  seg=f->es;offset=f->edi;
 }else if((op&~1u)==0xa2){
  offset=code[i]+256u*code[i+1];i+=2;
 }else if((op&~1u)==0x88||(op&~1u)==0xc6){
  unsigned modrm=code[i++],mod=modrm>>6,reg=(modrm>>3)&7,rm=modrm&7;
  if(mod==3)return -38;
  if(rm<4)offset=(rm&2?f->ebp:f->ebx)+(rm&1?f->edi:f->esi);
  else offset=rm==4?f->esi:rm==5?f->edi:rm==6?(mod?f->ebp:0):f->ebx;
  if(i==2&&(rm==2||rm==3||(rm==6&&mod)))seg=f->ss;
  if(mod==2||(!mod&&rm==6)){offset+=code[i]+256u*code[i+1];i+=2;}
  if(mod==1)offset+=(signed char)code[i++];
  if(op>=0xc6){
   if(reg)return -38;
   value=code[i]+256u*code[i+1];i+=size;
  }else if(size==2)value=reg16(f,reg);
  else value=reg16(f,reg&3)>>(reg&4?8:0);
 }else return -38;
 /* Check the decoded address against CR2. Refuse segment wrap, clipped
  * instructions and cross-plane writes before touching any destination. */
 offset&=65535;
 if(i>n||(seg&65535)*16+offset!=at)return -22;
 unsigned bytes=(rep?f->ecx&65535:1)*size,off=at&32767,back=f->eflags&1024;
 if(!bytes)return -22;
 if(back){
  if(bytes-size>off||bytes-size>offset)return -22;
  off-=bytes-size;offset-=bytes-size;
 }
 if(bytes>32768-off||bytes>65536-offset)return -22;
 int result=paint(v,io,off,bytes,size,value);
 if(result>=0){
  if(stos)f->edi=(f->edi&~65535u)|((f->edi+(back?-bytes:bytes))&65535);
  if(rep)f->ecx&=~65535u;
  p->width=i;
 }
 return result;
}
