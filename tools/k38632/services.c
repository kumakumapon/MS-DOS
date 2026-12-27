/* Pure bounded policy, shared by the real-mode broker and host tests. */
#include "services.h"
int k32_arguments(const u8 *tail,unsigned n,K32Args *out){
 K32Args a={0};unsigned i=0;if(n>126)return 1;
 while(i<n){
  while(i<n&&tail[i]==' ')i++;
  if(i==n)break;
  if(a.argc==8)return 1;
  unsigned at=0;int quote=0;
  while(i<n&&(quote||tail[i]!=' ')){
   u8 c=tail[i++];if(c=='"'){quote=!quote;continue;}
   if(c<32||c>126||at==63)return 1;
   a.arg[a.argc][at++]=(char)c;
  }
  if(quote)return 1;
  a.argc++;
 }
 if(a.argc&&a.arg[0][0]=='/'&&(a.arg[0][1]=='T'||a.arg[0][1]=='t')&&!a.arg[0][2]){
  a.budget=64;for(unsigned j=1;j<a.argc;j++)for(unsigned k=0;k<64;k++)a.arg[j-1][k]=a.arg[j][k];a.argc--;
 }
 if(!a.argc||!a.arg[0][0])return 1;
 *out=a;return 0;
}
static int same(const char *s,const char *b){unsigned i=0;for(;s[i]&&s[i]==b[i];i++);return !s[i]&&!b[i];}
int k32_filename(const char *in,unsigned n,char out[16]){
 char base[9]={0};unsigned b=0,e=0;int dot=0;
 if(!n||n>12)return 0;
 out[0]='A';out[1]=':';out[2]='\\';
 for(unsigned i=0;i<n;i++){
  u8 c=(u8)in[i];if(c>='a'&&c<='z')c-=32;
  if(c=='.'){if(dot||!b||i+1==n)return 0;dot=1;}
  else {
   if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='$'))return 0;
   if(!dot){if(b==8)return 0;base[b++]=(char)c;}else if(++e>3)return 0;
  }
  out[i+3]=(char)c;
 }
 out[n+3]=0;
 if(same(base,"CON")||same(base,"PRN")||same(base,"AUX")||same(base,"NUL")||same(base,"CLOCK$"))return 0;
 if((base[0]=='C'&&base[1]=='O'&&base[2]=='M')||(base[0]=='L'&&base[1]=='P'&&base[2]=='T'))if(base[3]>='1'&&base[3]<='9'&&!base[4])return 0;
 return 1;
}
/* These reserved names identify package owners even when the user typed
 * a long drive-qualified path, or used a different case in the shell. */
const char *k32_package_name(const char *path){
 const char *name=path;
 for(;*path;path++)if(*path==':'||*path=='\\'||*path=='/')name=path+1;
 /* The caller copies this result before the next serialized lookup. */
 static char canonical[16];
 if(!k32_filename(name,path-name,canonical))return 0;
 if(path-name==12&&canonical[3]=='K'&&canonical[4]=='X'&&same(canonical+11,".EXE")){
  for(unsigned i=5;i<11;i++){
   unsigned c=canonical[i];
   if(!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9'))return 0;
  }
  return canonical+3;
 }
 if(same(canonical+3,"KGTIMER.EXE"))return "KGTIMER.EXE";
 if(same(canonical+3,"KGNOTES.EXE"))return "KGNOTES.EXE";
 return 0;
}
void k32_heap_init(K32Heap *h,u32 base,u32 limit){*h=(K32Heap){.base=base,.limit=limit};}
int k32_heap_find(K32Heap *h,u32 bytes,unsigned *slot,u32 *address,u32 *pages){
 if(!bytes||bytes>0x400000)return -22;
 unsigned free=K32_ALLOCS;for(unsigned i=0;i<K32_ALLOCS;i++)if(!h->block[i].pages){free=i;break;}
 if(free==K32_ALLOCS)return -12;
 /* Walk holes in address order, independent of allocation record order.
  * Preserve the larger contiguous ranges for images and growing tables. */
 u32 count=(bytes+4095)/4096,at=h->base,best=0,space=~0u;
 while(at<h->limit){
  u32 next=h->limit,end=h->limit;
  for(unsigned i=0;i<K32_ALLOCS;i++)if(h->block[i].pages){
   u32 first=K32_BASE+((u32)h->block[i].first<<12);
   if(first>=at&&first<next){
    next=first;end=first+((u32)h->block[i].pages<<12);
   }
  }
  u32 gap=(next-at)/4096;
  if(gap>=count&&gap<space){best=at;space=gap;if(gap==count)break;}
  at=end;
 }
 if(space==~0u)return -12;
 *slot=free;*address=best;*pages=count;return 0;
}
int k32_heap_release(K32Heap *h,u32 address,unsigned *slot){
 for(unsigned i=0;i<K32_ALLOCS;i++)if(h->block[i].pages&&K32_BASE+((u32)h->block[i].first<<12)==address){*slot=i;return 0;}
 return -22;
}
int k32_user_range(const u32 *map,u32 at,u32 n,int write){
 if(!n)return 1;
 if(at<K32_BASE||at>=0xc00000||n>0xc00000-at)return 0;
 unsigned first=(at-K32_BASE)/4096,last=(at+n-1-K32_BASE)/4096,flags=write?7:5;
 for(unsigned i=first;i<=last;i++)if((map[i]&flags)!=flags)return 0;
 return 1;
}

/* Private compact permissions; real PTE addresses are derived from their page
 * index. This metadata is never a user ABI and cannot encode aliases. */
/* Packed window layout. A task with a heap budget keeps its virtual layout but
 * owns no XMS for the unreachable hole [loader_hole,loader_hole_end) between
 * the end of its heap and its stack; window offsets above it move down by the
 * hole length. An empty hole (both zero) is the original identity layout. */
u32 loader_hole K32_STATE,loader_hole_end K32_STATE;
/* Window offset to XMS-block-relative offset for [at,at+n). Fails when the
 * span leaves the window or touches the hole. */
__attribute__((noinline,optimize("omit-frame-pointer"))) int loader_span(u32 at,u32 n,u32 *physical){
 u32 end=at+n;
 if(end>0x400000||end<at||(end>loader_hole&&at<loader_hole_end))return 0;
 *physical=at>=loader_hole_end?at-loader_hole_end+loader_hole:at;return 1;
}
u32 loader_physical(u32 at){u32 p=0;loader_span(at,1,&p);return p;}
int k32_user_access(const u8 *map,u32 at,u32 n,int write){
 if(!n)return 1;
 if(at<K32_BASE||at>=0xc00000||n>0xc00000-at)return 0;
 unsigned first=(at-K32_BASE)/4096,last=(at+n-1-K32_BASE)/4096,flags=write?7:5;
 for(unsigned i=first;i<=last;i++)if((map[i]&flags)!=flags)return 0;
 return 1;
}
