/* Scan Work one entry per dispatch. Batch copying uses CREATE only. */
static struct {
 unsigned phase,dirs,dir,token,n,at,marked,batch,errors,skipped;
 char needle[24],folders[32][40],paths[FILE_LIMIT][40];
 unsigned char mark[FILE_LIMIT];
} find;
static int contains_bytes(const char *s,unsigned n){
 unsigned len=k32_len(find.needle);
 for(unsigned i=0;i+len<=n;i++){
  unsigned j=0;
  while(j<len){
   unsigned a=(unsigned char)s[i+j],b=(unsigned char)find.needle[j];
   if(a>='a'&&a<='z')a-=32;
   if(b>='a'&&b<='z')b-=32;
   if(a!=b)break;
   j++;
  }
  if(j==len)return 1;
 }
 return 0;
}
static int matches_file(char *path,K32DirEntry *d){
 if(contains_bytes(path,k32_len(path)))return 1;
 if(d->bytes>65536){find.skipped++;return 0;}
 unsigned bytes;
 int h=k32_fs_read(path,0,&bytes);
 if(h<0){find.skipped++;return 0;}
 unsigned left=bytes,tail=0;
 int hit=0;
 while(left&&bytes<=65536){
  unsigned max=sizeof block-tail,n=left<max?left:max;
  if(k32_io_read(h,block+tail,n)!=(int)n)break;
  left-=n;n+=tail;
  if(contains_bytes((char *)block,n)){hit=1;break;}
  tail=n<23?n:23;
  for(unsigned j=0;j<tail;j++)block[j]=block[n-tail+j];
 }
 if(k32_io_close(h)<0||(left&&!hit))find.skipped++;
 return hit;
}
static int find_step(void){
 if(find.phase==4){
  while(find.batch<find.n&&!find.mark[find.batch])find.batch++;
  if(find.batch==find.n){
   find.phase=3;kg_notify(find.errors?KG_NOTICE_COPY_FAILED:KG_NOTICE_COPIED);
   status=find.errors?"Skipped conflicts or errors":"Copied to Work/COLLECT";return 1;
  }
  const char *path=find.paths[find.batch],*base=path;
  for(const char *s=path;*s;s++)if(*s=='\\')base=s+1;
  char dest[40];
  if(!join(dest,"COLLECT",base)||!k32_strcmp(path,dest)||copy_start(path,dest,K32_FS_CREATE)){
   find.errors++;find.batch++;
  }
  return 1;
 }
 if(find.phase!=2)return 0;
 if(find.dir>=find.dirs||find.n>=FILE_LIMIT){
  if(find.n==FILE_LIMIT)find.skipped++;
  find.phase=3;status=find.skipped?"Partial results":"Space marks / C copies";return 1;
 }
 char *dir=find.folders[find.dir];
 K32Fs r=k32_fs_request(find.token?K32_FS_NEXT:K32_FS_LIST,dir,0);r.token=find.token;
 int e=k32_fs(&r);
 if(e||!r.token){find.skipped+=!!e;find.dir++;find.token=0;return 1;}
 find.token=r.token;
 char *path=find.paths[find.n];
 if(!join(path,dir,r.entry.name))find.skipped++;
 else if(r.entry.attributes&16){
  if(find.dirs<32)copy_text(find.folders[find.dirs++],path,40);
  else find.skipped++;
 }else if(matches_file(path,&r.entry))find.n++;
 return 1;
}
static int find_event(const KgEvent *e){
 unsigned k=e->type==KG_KEY?e->key:0;
 if(k==27||kw_button(954,e)){
  if(reader)finish_copy(-125,0);
  find.phase=0;status=0;refresh();return 1;
 }
 if(find.phase==1){
  unsigned n=k32_len(find.needle);
  if(k==8&&n)find.needle[n-1]=0;
  if(k>=32&&k<127&&n+1<sizeof find.needle){find.needle[n]=k;find.needle[n+1]=0;}
  if(k==13||kw_button(953,e)){
   find.dirs=1;find.folders[0][0]=0;find.phase=2;
   find.dir=find.token=find.n=find.at=find.marked=find.skipped=0;
   for(unsigned i=0;i<FILE_LIMIT;i++)find.mark[i]=0;
  }
 }else if(find.phase==3&&find.n){
  if((k==256||kw_button(950,e))&&find.at)find.at--;
  if((k==257||kw_button(951,e))&&find.at+1<find.n)find.at++;
  if(k==' '||kw_button(952,e)){find.mark[find.at]^=1;find.marked+=find.mark[find.at]?1:-1;}
  if(k==13||kw_button(955,e)){
   char *path=find.paths[find.at];unsigned len=0;
   for(unsigned i=0;path[i];i++)if(path[i]=='\\')len=i;
   copy_text(folder,path,40);folder[len]=0;find.phase=0;status=0;refresh();
  }else if((k=='c'||k=='C'||kw_button(953,e))&&find.marked){
   K32Fs r=k32_fs_request(K32_FS_MKDIR,"COLLECT","");
   k32_fs(&r); /* Existing folders are fine. Each destination must be new. */
   find.phase=4;find.batch=find.errors=0;
  }
 }
 return 1;
}
static void find_draw(void){
 char title[48];
 k32_snprintf(title,sizeof title,"Work / %u of %u / marked %u",find.n?find.at+1:0,find.n,find.marked);
 kg_text(8,8,title,0x174461);
 kg_text(8,34,find.phase==1?"Name or contents / Enter searches":find.phase==2?"Scanning Work":find.phase==4?"Copying to COLLECT":status,0x204865);
 kg_text(8,58,find.phase==1?find.needle:find.n?find.paths[find.at]:"-",0x145478);
 if(find.phase==3){
  kg_button(950,8,84,52,28,"Up");kg_button(951,64,84,56,28,"Down");
  kg_button(952,124,84,74,28,find.mark[find.at]?"Unmark":"Mark");
  kg_button(955,202,84,90,28,"Folder");
 }
 if(find.phase==1||find.phase==3)kg_button(953,8,118,150,30,find.phase==1?"Search":"Copy marked");
 kg_button(954,164,118,92,30,"Back");
}
