#include <assert.h>
#include <string.h>
#include "charger.h"
static unsigned char ram[2][KV_BACKING_BYTES];
static unsigned reads,writes;
static int read_mem(void *context,unsigned at,void *p,unsigned n){unsigned id=*(unsigned *)context;if(at>KV_BACKING_BYTES||n>KV_BACKING_BYTES-at)return 0;reads++;memcpy(p,ram[id]+at,n);return 1;}
static int write_mem(void *context,unsigned at,const void *p,unsigned n){unsigned id=*(unsigned *)context;if(at>KV_BACKING_BYTES||n>KV_BACKING_BYTES-at)return 0;writes++;memcpy(ram[id]+at,p,n);return 1;}
static void cursor(KvVideo *v,unsigned at,const KvMemory *io){assert(kv_out(v,0xa2,0x49,io)>=0);assert(!kv_out(v,0xa0,at&255,io));assert(!kv_out(v,0xa0,at>>8,io));assert(kv_out(v,0xa0,0,io)>=0);}
static void charger(KvVideo *v,const KvMemory *io){
 memset(ram,0,sizeof ram);ram[0][0xa8000]=0x5a;
 kv_reset(v);
 K386Frame f={.cs=0x1000,.eip=0x100,.es=0xa800,.ds=0xb000,.ss=0xb800,.eax=0xaabb55aa,
              .edi=0xdeaf0000,.ecx=0xface0002};
 KvPacket p={.operation=8,.port=0xa8000};
 unsigned char *code=ram[0]+0x10100;
 /* The guest's 'r' probe. Verify both REP register writeback and TDW/RMW
  * under CPU page 1 while page 0 and the second owner stay unchanged. */
 assert(kv_out(v,0xa6,1,io)&KV_CHANGED);
 unsigned char old=ram[0][0xa8000];
 memcpy(code,"\xf3\xab",2);
 assert(kv_store(v,&p,&f,io)==-38);
 assert(!kv_out(v,0x7c,0x80,io));
 for(unsigned i=0;i<4;i++)assert(!kv_out(v,0x7e,i&1?0:255,io));
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&p.width==2);
 memcpy(code,"\x26\xa1\0\0",4);
 assert(!kv_store(v,&p,&f,io)&&f.eax==0xaabbffff);
 ram[0][KV_PAGE_BASE]^=0x20;
 assert(!kv_store(v,&p,&f,io)&&f.eax==0xaabbffdf);
 memcpy(code,"\x26\x8a\x77\x01",4);f.ebx=0;f.edx=0x12345678;p.port++;
 assert(!kv_store(v,&p,&f,io)&&f.edx==0x1234ff78&&p.width==4);p.port--;
 ram[0][KV_PAGE_BASE]^=0x20;f.eax=0xaabb55aa;
 assert(f.edi==0xdeaf0004&&f.ecx==0xface0000&&f.eax==0xaabb55aa);
 assert(!kv_out(v,0x7c,0xc0,io));
 for(unsigned i=0;i<4;i++)assert(!kv_out(v,0x7e,i==1||i==2?255:0,io));
 memcpy(code,"\x26\xc7\x06\0\0\x0f\x0f",7);
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&p.width==7);
 unsigned char expected[4]={240,15,255,0};
 for(unsigned i=0;i<4;i++){
  unsigned at=kv_page_plane(v,i,0);
  assert(ram[0][at]==expected[i]&&ram[0][at+1]==expected[i]);
  assert(ram[0][at+2]==(i&1?0:255)&&ram[0][at+3]==ram[0][at+2]);
  assert(!ram[1][at]);
 }
 assert(ram[0][0xa8000]==old&&kv_page_plane(v,0,1)==0xa8000);

 /* Plane inhibition, index reset, BP + DI - 2 defaults to SS; mask in AH. */
 assert(!kv_out(v,0x7c,0xce,io));assert(!kv_out(v,0x7e,255,io));
 f.ebp=2;memcpy(code,"\x88\x63\xfe",3);p.port=0xb8004;
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&p.width==3);
 assert(ram[0][KV_PAGE_BASE+4]==0x55&&!ram[0][KV_PAGE_BASE+5]);
 assert(!ram[0][kv_page_plane(v,2,0)+4]);
 /* Reverse odd REP across a chunk boundary, preserving high halves. */
 assert(!kv_out(v,0x7c,0x8e,io));assert(!kv_out(v,0x7e,0x67,io));
 memcpy(code,"\xf3\xaa",2);f.eflags=1024;f.edi=0xabcd0400;f.ecx=0x12340401;p.port=0xa8400;
 unsigned before=writes;
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&f.edi==0xabcdffff&&f.ecx==0x12340000);
 assert(writes-before==2&&!ram[0][KV_PAGE_BASE+1025]);
 for(unsigned i=0;i<1025;i++)assert(ram[0][KV_PAGE_BASE+i]==0x67);

 /* Reject mismatched CR2, segment or plane wrap, invalid C7 /1, dword
  * prefixes, truncated instructions and REP that exceeds the window. */
 before=writes;f.edi=0;f.ecx=2;p.port=0xa8000;
 assert(kv_store(v,&p,&f,io)==-22&&f.edi==0&&f.ecx==2);
 f.eflags=0;f.ecx=32769;
 assert(kv_store(v,&p,&f,io)==-22);
 f.ecx=2;p.port=0xb0000;assert(kv_store(v,&p,&f,io)==-22);
 p.port=0xc0000;assert(kv_store(v,&p,&f,io)==-38);
 memcpy(code,"\x26\xa3\xff\x7f",4);p.port=0xaffff;
 assert(kv_store(v,&p,&f,io)==-22);
 memcpy(code,"\xc7\x0e\0\0\x51\x34",6);p.port=0xb0000;
 assert(kv_store(v,&p,&f,io)==-38);
 memcpy(code,"\x66\xab",2);assert(kv_store(v,&p,&f,io)==-38);
 f.eip=65535;ram[0][0x1ffff]=0xa3;assert(kv_store(v,&p,&f,io)==-22);
 f.cs=0xa000;f.eip=0;assert(kv_store(v,&p,&f,io)==-22);
 assert(writes==before);

 /* The guest's 'e' probe uses full word OUT DX,AX. Neither a word IN nor
  * a dword OUT may reach a register, including when the EGC is enabled. */
 f.cs=0x1000;f.eip=0x100;p.port=0xa8000;
 KvPacket w={.width=0xef,.port=0x4a4,.value=0x56780c0f};
 assert(!kv_decode(&w)&&w.value==0x0c0f&&w.operation==7&&w.width==1);
 assert(kv_word_out(v,w.port,w.value,io)==-38);
 assert(!kv_out(v,0x6a,7,io)&&!kv_out(v,0x6a,5,io)&&!kv_out(v,0x6a,6,io));
 assert(kv_out(v,0x6a,4,io)==-38&&v->egc_enabled);
 assert(!kv_word_out(v,w.port,w.value,io));
 w.width=0xed;assert(kv_decode(&w)==-38);w.width=0xef66;assert(kv_decode(&w)==-38);
 w.width=0xef;w.port++;assert(kv_decode(&w)==-38);
 assert(!kv_out(v,0x7c,0x80,io));memcpy(code,"\x26\xa3\0\0",4);
 f.eax=0xaaaa;assert(!kv_word_out(v,0x4a8,0xff,io));
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&p.width==4);
 f.eax=0x5555;assert(!kv_word_out(v,0x4a8,0xff00,io));
 assert(kv_store(v,&p,&f,io)==KV_CHANGED);
 for(unsigned i=0;i<4;i++){
  unsigned at=kv_page_plane(v,i,0);
  assert(ram[0][at]==0x55&&ram[0][at+1]==0xaa);
 }

 /* A byte on the odd lane uses the high mask, fg/bg constants and the
  * active-low plane register. The mask is latched under colour selection. */
 assert(!kv_out(v,0x4a9,0x0f,io)&&v->egc[4]==0x0f00);
 assert(!kv_word_out(v,0x4a0,0xfffe,io));
 assert(!kv_word_out(v,0x4a2,0x4000,io));
 assert(!kv_word_out(v,0x4a6,1,io)&&!kv_word_out(v,0x4a4,0x1000,io));
 assert(!kv_word_out(v,0x4a8,0,io)&&v->egc[4]==0x0f00);
 memcpy(code,"\xa2\x01\0",3);p.port=0xb0001;
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&ram[0][KV_PAGE_BASE+1]==0xaf);
 assert(ram[0][kv_page_plane(v,1,0)+1]==0xaa);
 assert(!kv_word_out(v,0x4a2,0x2000,io));
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&ram[0][KV_PAGE_BASE+1]==0xa0);
 /* Every truth table, independently evaluated bit by bit. */
 assert(!kv_word_out(v,0x4a2,0,io)&&!kv_word_out(v,0x4a8,0xffff,io));
 assert(!kv_word_out(v,0x4a2,0x4000,io));
 memcpy(code,"\x89\x0f",2);p.port=0xb0000;f.ebx=0;f.ecx=0xf0f0;
 for(unsigned table=0;table<256;table++){
  assert(!kv_word_out(v,0x4a4,0x0c00|table,io));
  for(unsigned pat=0;pat<=1;pat++){
   assert(!kv_word_out(v,0x4a6,pat,io));ram[0][KV_PAGE_BASE]=0xcc;
   assert(kv_store(v,&p,&f,io)==KV_CHANGED&&p.width==2);
   unsigned want=0;
   for(unsigned bit=0;bit<8;bit++)want|=((table>>((bit&6)|pat))&1)<<bit;
   assert(ram[0][KV_PAGE_BASE]==want);
  }
 }
 before=writes;
 assert(!kv_word_out(v,0x4a4,0x08f0,io)&&kv_store(v,&p,&f,io)==-38);
 assert(!kv_word_out(v,0x4a4,0,io)&&!kv_word_out(v,0x4ac,1,io));
 assert(kv_store(v,&p,&f,io)==-38&&writes==before);
 memcpy(code,"\x26\xa5",2);
 f.edi=2;f.esi=0;p.port=0xa8002;f.eflags=0;
 v->egc[6]=0x40;v->egc[7]=3;v->egc[2]=0x08f0;v->egc[4]=65535;v->egc[0]=0;
 ram[0][KV_PAGE_BASE]=0x50;ram[0][KV_PAGE_BASE+2]=0x13;
 assert(kv_store(v,&p,&f,io)==KV_CHANGED&&f.edi==4&&f.esi==2);
 assert(ram[0][KV_PAGE_BASE+2]==0x15);
 v->egc[6]=0xcc;v->egc[7]=7;
 ram[0][KV_PAGE_BASE+1]=0x0a;ram[0][KV_PAGE_BASE+2]=0xb0;
 ram[0][KV_PAGE_BASE+3]=0x10;ram[0][KV_PAGE_BASE+4]=0x05;
 f.esi=0;f.edi=2;
 assert(kv_store(v,&p,&f,io)==KV_CHANGED);
 assert(ram[0][KV_PAGE_BASE+3]==0x1a&&ram[0][KV_PAGE_BASE+4]==0xb5);
 f.edi=32766;f.esi=0;p.port=0xafffe;before=writes;
 assert(kv_store(v,&p,&f,io)<0&&writes==before);
 p.port=0xa8002;
 f.esi=32767;f.edi=2;before=writes;
 assert(kv_store(v,&p,&f,io)<0&&writes==before);
 kv_reset(v);assert(!v->egc_enabled&&!v->egc_unlock&&!v->grcg&&v->egc[4]==65535);
}
int main(void){
 unsigned ids[]={0,1};KvMemory io[2]={{ids,read_mem,write_mem},{ids+1,read_mem,write_mem}};KvVideo v[2];
 for(unsigned id=0;id<2;id++)kv_reset(v+id);
 assert(v[0].meta.columns==80&&v[0].meta.rows==25&&v[0].meta.width==640&&v[0].meta.height==400);
 for(unsigned id=0;id<2;id++){
  assert(!kv_out(v+id,0xa1,0x21,io+id));assert(!kv_out(v+id,0xa3,0x56,io+id));
  for(unsigned half=0;half<2;half++)for(unsigned y=0;y<16;y++){
   unsigned value=id*93+half*37+y;
   assert(!kv_out(v+id,0xa5,y+(half?0:32),io+id));assert(kv_out(v+id,0xa9,value,io+id)==KV_CHANGED);
   unsigned got;assert(!kv_in(v+id,0xa9,0,&got,io+id)&&got==value);
   assert(ram[id][KV_FONT_BASE+half*16+y]==value);
  }
  assert(v[id].meta.valid[0]==1&&v[id].meta.font_writes==32);
 }
 assert(memcmp(ram[0]+KV_FONT_BASE,ram[1]+KV_FONT_BASE,32));
 assert(kv_out(v,0x68,1,io)&KV_CHANGED);assert(v[0].meta.flags&KV_SEMI);assert(kv_out(v,0x68,0,io)>=0&&!(v[0].meta.flags&KV_SEMI));
 assert(kv_semigraph(1,0,0)&&kv_semigraph(1,3,3)&&!kv_semigraph(1,4,0)&&!kv_semigraph(1,0,4));
 assert(kv_semigraph(128,7,15)&&!kv_semigraph(128,0,15));
 assert(!kv_semigraph(255,8,0)&&!kv_semigraph(255,0,16));
 assert(kv_out(v,0x6a,1,io)>=0);assert(kv_out(v,0xa8,7,io)>=0);assert(kv_out(v,0xaa,3,io)>=0);assert(kv_out(v,0xac,1,io)>=0);assert(kv_out(v,0xae,14,io)>=0);assert(v[0].meta.palette[7][0]==1&&v[0].meta.palette[7][1]==3&&v[0].meta.palette[7][2]==14);
 assert(kv_out(v,0x6a,0,io)>=0);assert(kv_out(v,0xa8,0x32,io)>=0);assert(v[0].meta.palette[3][0]==15&&v[0].meta.palette[3][2]==15&&v[0].meta.palette[7][0]==15&&v[0].meta.palette[7][2]==0);
 assert(kv_out(v,0xa2,13,io)&KV_MODE_CHANGED);assert(v[0].meta.flags&KV_GRAPH);
 cursor(v,0,io);assert(!kv_out(v,0xa2,0x20,io));assert(!kv_out(v,0xa0,0xa5,io));assert(kv_out(v,0xa0,0x5a,io)==KV_CHANGED);assert(ram[0][0xa8000]==0xa5&&ram[0][0xa8001]==0x5a&&ram[1][0xa8000]==0);
 cursor(v,0,io);assert(!kv_out(v,0xa2,0xa0,io));unsigned got;assert(!kv_in(v,0xa2,0,&got,io)&&got==0xa5);assert(!kv_in(v,0xa2,0,&got,io)&&got==0x5a);
 assert(!kv_in(v,0xa0,0,&got,io)&&(got&32));assert(!kv_in(v,0xa0,1024,&got,io)&&!(got&32));
 cursor(v,0x4000,io);assert(!kv_out(v,0xa2,0x20,io));assert(!kv_out(v,0xa0,0xff,io));assert(kv_out(v,0xa0,0x80,io)>=0&&ram[0][0xb0000]==0xff&&ram[0][0xb0001]==0x80);
 /* A whole-plane fill uses bounded 1 KiB memory operations. */
 cursor(v,0x8000,io);assert(!kv_out(v,0xa2,0x4c,io));unsigned char fig[11]={2,255,63};for(unsigned i=0;i<11;i++)assert(kv_out(v,0xa0,fig[i],io)>=0);
 assert(!kv_out(v,0xa2,0x20,io));assert(!kv_out(v,0xa0,0x96,io));writes=reads=0;assert(kv_out(v,0xa0,0x69,io)>=0);assert(writes==32&&reads==0);for(unsigned i=0;i<32768;i++)assert(ram[0][0xb8000+i]==(i&1?0x69:0x96));
 unsigned before=writes;assert(kv_out(v,2,0xff,io)==-38&&writes==before);assert(kv_out(v,0x6a,5,io)==-38&&writes==before);assert(kv_out(v,0xa9,256,io)==-22&&writes==before);
 for(unsigned region=1;region<=7;region++){unsigned address,limit=region==1?KV_FONT_BYTES:region<6?32768:8192;assert(!kv_region(region,limit-1,1,&address));assert(address<KV_BACKING_BYTES);assert(kv_region(region,limit,1,&address)==-22);assert(kv_region(region,0,961,&address)==-22);}

 /* Independent complete pages, CPU access and displayed page are separate. */
 assert(kv_out(v,0xa6,1,io)&KV_MODE_CHANGED);assert(kv_page_plane(v,0,0)==KV_PAGE_BASE&&kv_page_plane(v,0,1)==0xa8000);
 cursor(v,0,io);assert(!kv_out(v,0xa2,0x20,io));assert(!kv_out(v,0xa0,0x12,io));assert(kv_out(v,0xa0,0x34,io)>=0);assert(ram[0][KV_PAGE_BASE]==0x12&&ram[0][0xa8000]==0xa5&&ram[1][KV_PAGE_BASE]==0);
 assert(kv_out(v,0xa4,1,io)&KV_MODE_CHANGED);assert(kv_page_plane(v,3,1)==0xc0000);assert(!kv_in(v,0xa4,0,&got,io)&&got==1);
 unsigned ax=0x0a03;assert(kv_bios(v,&ax,0,0,io)&KV_MODE_CHANGED);assert(v->meta.columns==40&&v->meta.rows==20);ax=0x0b00;assert(!kv_bios(v,&ax,0,0,io)&&(ax&255)==3);
 ax=0x1600;assert(kv_bios(v,&ax,0,0xe12a,io)==KV_CHANGED);for(unsigned i=0;i<4096;i++){assert(ram[0][0xa0000+i*2]==42&&ram[0][0xa2000+i*2]==0xe1);}ax=0x0d00;assert(kv_bios(v,&ax,0,0,io)&KV_CHANGED);ax=0x0c00;assert(kv_bios(v,&ax,0,0,io)&KV_CHANGED);assert(ram[0][0xa0000]==42);
 ax=0x4500;
 unsigned char line[]={7,0,0,0,0,0,0,0,7,0,1,0,3,0,16,0,0xe0};
 memcpy(ram[0]+0x1200,line,sizeof line);
 assert(kv_bios(v,&ax,0xf000,0x01200000,io)==KV_CHANGED);
 unsigned row=kv_page_plane(v,0,0)+80;
 assert((ram[0][row]&1)&&(ram[0][row+1]&192)==192);
 assert(kv_bios(v,&ax,0xf000,0x0120fff1,io)<0);
 ax=0x4300;memcpy(ram[0]+0x1204,"\x67\x45\x23\x01",4);
 assert(kv_bios(v,&ax,0,0x1200,io)==KV_CHANGED);
 assert(v->digital[0]==4&&v->digital[3]==0x37);
 assert(kv_bios(v,&ax,0,0x9fff9,io)<0);
 ax=0x1300;assert(kv_bios(v,&ax,0,242,io)&KV_CURSOR_CHANGED);assert(v->meta.text_cursor==121);assert(kv_bios(v,&ax,0,8192,io)==-22);ax=0x4200;assert(kv_bios(v,&ax,0xd000,0,io)&KV_MODE_CHANGED);assert(v->meta.height==400&&(v->meta.flags&KV_DISPLAY_PAGE));assert(kv_bios(v,&ax,0,0,io)==-38);
 for(unsigned op=0xe4;op<=0xef;op++){if(op>=0xe8&&op<=0xeb)continue;KvPacket p={.width=op|(0xa0u<<8),.port=0xa2,.value=0x12345678};assert(!kv_decode(&p));assert(p.width==(op<0xe8?2:1)&&p.value==0x78&&p.operation==((op&2)?1u:0u)+((op&1)?6u:0u));}
 KvPacket bad={.width=0xef66,.port=0xa2,.value=0x12345678},before_packet=bad;assert(kv_decode(&bad)==-38&&!memcmp(&bad,&before_packet,sizeof bad));bad=(KvPacket){.width=0xef,.port=2};assert(kv_decode(&bad)==-38);
 kv_reset(v);assert(!(v->meta.flags&(KV_ACCESS_PAGE|KV_DISPLAY_PAGE)));
 /* Complete plane storage is unique; text, nested DOS state and private
    * glyphs stay outside both pages. CPU PTEs agree with broker addresses. */
 unsigned char seen[KV_BACKING_BYTES];memset(seen,0,sizeof seen);
 for(unsigned page=0;page<2;page++)for(unsigned plane=0;plane<4;plane++)for(unsigned off=0;off<32768;off++){
  v->meta.flags=page?KV_ACCESS_PAGE:0;unsigned at=kv_page_plane(v,plane,0)+off;
  assert(at<KV_BACKING_BYTES&&!seen[at]);seen[at]=1;
  assert(at<0xa4000||at>=0xa5000);assert(at<KV_FONT_BASE||at>=KV_FONT_BASE+KV_FONT_BYTES);
  assert(at==kv_vram_page(kv_plane(plane)/4096+off/4096,page)*4096+off%4096);
 }
 charger(v,io);
 return 0;
}
