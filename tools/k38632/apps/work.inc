/* Work operations use the same owner and transaction checks as Files. */
static int same(const char *a,const char *b){return !k32_strcmp(a,b);}
static char *word(char **rest){
 char *p=*rest;while(*p==' ')p++;
 char *s=p;
 while(*p&&*p!=' ')p++;
 if(*p)*p++=0;
 while(*p==' ')p++;
 *rest=p;return s;
}
static int interrupt(void){
 refresh_jobs(0);
 return k32_poll_key()==3?-130:0;
}
static int copy_file(const char *from,const char *to){
 unsigned left;
 int h=k32_fs_read(from,0,&left);if(h<0)return h;
 K32Fs r=k32_fs_request(K32_FS_CREATE,to,0);
 int e=k32_fs(&r);
 if(e){k32_io_close(h);return e;}
 K32Io tx=k32_io_name(K32_IO_WRITE,0);tx.token=r.token;
 while(left&&!(e=interrupt())){
  int n=k32_io_read(h,bulk,left>sizeof bulk?sizeof bulk:left);
  if(n<=0){e=n?n:-5;break;}
  int w=k32_io_write(&tx,bulk,(unsigned)n);
  if(w!=n){e=w<0?w:-28;break;}
  left-=n;
 }
 int closed=k32_io_close(h);if(!e)e=closed;
 if(!e)e=k32_io_commit(&tx);
 if(e<0)k32_io_abort(&tx,e!=-130);
 return e;
}
static int change_dir(const char *arg){
 if(!*arg){k32_printf("WORK\\%s\r\n",cwd);return 0;}
 if(same(arg,"."))return 0;
 char next[K32_FS_PATH]={0};
 if(same(arg,"..")){
  if(!*cwd)return -22;
  unsigned n=k32_strlen(cwd);
  while(n&&cwd[n-1]!='\\')n--;
  if(n)k32_memcpy(next,cwd,n-1);
 }else if(!same(arg,"\\")&&path(next,arg))return -22;
 K32Fs r=k32_fs_request(K32_FS_LIST,next,0);
 int e=k32_fs(&r);if(!e)k32_memcpy(cwd,next,sizeof cwd);
 return e;
}
static int emit(Pipeline *p,const char *s,unsigned n){
 if(!n)return 0;
 if(p->output[0])return kp_append(&spool,&p->buffer,(const unsigned char *)s,n);
 return k32_stream_write(s,n)==(int)n?0:-5;
}
static int list_dir(Pipeline *p,const char *pattern){
 unsigned cursor=0;
 do{
  K32Fs r=k32_fs_request(cursor?K32_FS_NEXT:K32_FS_LIST,cwd,0);
  r.token=cursor;
  int e=k32_fs(&r);if(e)return e;
  cursor=r.token;if(!cursor)break;
  if(!*pattern||kp_match(pattern,r.entry.name)){
   char line[48];
   int n=k32_snprintf(line,sizeof line,"%s %s%u\r\n",r.entry.name,r.entry.attributes&16?"<DIR> ":"",r.entry.bytes);
   if(n<0||(unsigned)n>=sizeof line)return -7;
   if((e=emit(p,line,n)))return e;
  }
  if((e=interrupt()))return e;
 }while(cursor);
 return 0;
}
static int contains(const char *text,const char *match){
 for(;*text;text++){
  unsigned i=0;while(match[i]&&match[i]==text[i])i++;
  if(!match[i])return 1;
 }
 return 0;
}
/* Keep the sort bounded. Compare unsigned bytes, normalize output to CRLF. */
static int filter(Pipeline *p,const char *file,const char *match){
 char full[K32_FS_PATH];if(path(full,file))return -22;
 unsigned size;
 int h=k32_fs_read(full,0,&size);if(h<0)return h;
 char *data=size<=32768?k32_malloc(size+1):0;
 int e=data?0:size>32768?-27:-12;
 for(unsigned at=0;!e&&at<size;){
  unsigned n=size-at;
  int got=k32_io_read(h,data+at,n>4096?4096:n);
  if(got<=0){e=got?got:-5;break;}
  at+=got;e=interrupt();
 }
 int closed=k32_io_close(h);if(!e)e=closed;
 if(e){if(data)k32_free_memory(data);return e;}
 data[size]=0;
 unsigned count=0;
 unsigned short offsets[1024];
 for(unsigned i=0;i<size;){
  unsigned start=i;
  while(i<size&&data[i]&&data[i]!='\r'&&data[i]!='\n')i++;
  if(i<size){
   if(!data[i]){e=-22;break;}
   if(data[i]=='\r'&&data[i+1]=='\n')data[i++]=0;
   data[i++]=0;
  }
  if(match&&!contains(data+start,match))continue;
  if(count==1024){e=-7;break;}
  unsigned j=count++;
  if(!match)while(j&&k32_strcmp(data+offsets[j-1],data+start)>0){offsets[j]=offsets[j-1];j--;}
  offsets[j]=start;
  if(!(count%32)&&(e=interrupt()))break;
 }
 for(unsigned i=0;!e&&i<count;i++){
  char *line=data+offsets[i];
  e=emit(p,line,k32_strlen(line));if(!e)e=emit(p,"\r\n",2);
 }
 k32_free_memory(data);return e;
}
static int work_command(const char *line,int *handled){
 *handled=0;
 int jp=0;
 for(const unsigned char *s=(const unsigned char *)line;*s;s++)if(*s>127)jp=1;
 int e=kp_shell_parse(line,&plan);if(e)return e;
 char *args=plan.command[0],*cmd=word(&args);
 int echo=jp&&same(cmd,"ECHO"),find=same(cmd,"FIND"),sort=same(cmd,"SORT"),dir=same(cmd,"DIR");
 int cd=same(cmd,"CD"),copy=same(cmd,"COPY"),move=same(cmd,"MOVE"),remove=same(cmd,"DEL"),mkdir=same(cmd,"MKDIR");
 if(!(echo||find||sort||dir||cd||copy||move||remove||mkdir))return 0;
 *handled=1;
 if(plan.count!=1||plan.diagnostic[0])return -22;
 char *text=args,*a=echo?args:word(&args),*b=echo?args:word(&args);
 if(!echo&&*args)return -22;
 if(echo||find||sort||dir){
  if((dir||echo)&&plan.input[0])return -22;
  if((sort||dir)&&*b)return -22;
  const char *file=find?b:a;
  if((find&&!*a)||((find||sort)&&!!*file==!!plan.input[0]))return -22;
  Pipeline p={0};
  e=prepare_output(&p);
  if(!e){
   if(echo){e=emit(&p,text,k32_strlen(text));if(!e)e=emit(&p,"\r\n",2);}
   else if(dir)e=list_dir(&p,a);
   else e=filter(&p,*file?file:plan.input,find?a:0);
  }
  return release(&p,e);
 }
 if(plan.input[0]||plan.output[0]||!!*b!=(copy||move))return -22;
 if(cd)return change_dir(a);
 char from[K32_FS_PATH],to[K32_FS_PATH]={0};
 if(path(from,a)||(*b&&path(to,b)))return -22;
 if(copy)return copy_file(from,to);
 /* Refuse to trash a whole directory through a file command. */
 if(remove){
  int h=k32_fs_read(from,0,0);if(h<0)return h;
  if((e=k32_io_close(h)))return e;
 }
 K32Fs r=k32_fs_request(move?K32_FS_MOVE:mkdir?K32_FS_MKDIR:K32_FS_TRASH,from,to);
 return k32_fs(&r);
}
