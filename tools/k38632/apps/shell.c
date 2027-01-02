#include "process.h"
#include "fs.h"
#include "libc.h"
#include "../../kproc/shell.h"

volatile unsigned shell_stats[16] __attribute__((section(".data.stats")))={0x3248534b,1};
static KpSpool spool;
static KpShell plan;
static KpEnv env;
static int parse(const char *line){
 int e=kp_shell_parse(line,&plan);
 return e?e:kp_resolve(&env,&plan);
}
static KpJob *jobs;
static unsigned capacity;

/* A pipeline owns its own pending input, children, stream handles and
 * unpublished output. No live pointers into the reusable parser survive. */
typedef struct Pipeline {
 unsigned children[KP_SHELL_COMMANDS],count,done;
 unsigned source,length,position,chunk,at,writer,reader,eof,bytes;
 unsigned char pending[256];
 unsigned console,closed;
 unsigned err_read,err_write;
 char output[K32_FS_PATH],diagnostic[K32_FS_PATH];
 KpBuffer errors;
 K32Revision err_revision;
 K32Revision revision;
 KpBuffer buffer;
} Pipeline;
static unsigned char bulk[4096];
static void refresh_jobs(int notify);
static char cwd[K32_FS_PATH];
static int path(char *out,const char *name){
 if(*name=='\\')name++;
 else if(*cwd){
  unsigned n=k32_strlen(cwd);
  if(n+1>=K32_FS_PATH)return -22;
  k32_memcpy(out,cwd,n);out[n]='\\';
  if(n+1+k32_strlen(name)>=K32_FS_PATH)return -22;
  out+=n+1;
 }
 if(!*name||k32_strlen(name)>=K32_FS_PATH)return -22;
 while(*name){char c=*name++;*out++=c>='a'&&c<='z'?c-32:c;}
 *out=0;return 0;
}
static int spawn(const char *command,unsigned in,unsigned out,unsigned err){
 if(err){
  K32Io r=k32_process_request(KP_SPAWN);
  r.flags=KP_EXPAND|KP_STDERR|3;r.data=(unsigned)command;r.bytes=k32_strlen(command)+1;
  r.offset=in;r.exists=out;r.hash=err;
  int e=k32_process_call(&r);return e<0?e:(int)r.token;
 }
 int token=k32_spawn_expand(command,in,out);
 return token==-22?k32_spawn(command,in,out):token;
}
static int close_pipe(unsigned *token){
 if(!*token)return 0;
 int e=k32_pipe_close(*token);
 if(!e)*token=0;
 return e;
}
static void finish(unsigned *children,unsigned n){
 for(unsigned i=0;i<n;i++)if(children[i])k32_process_cancel(children[i]);
 for(unsigned i=0;i<n;i++)if(children[i])for(unsigned j=0;j<4096;j++){
  int e=k32_process_wait(children[i],0,0);
  if(e!=-11)break;
  k32_wait(K32_WAIT_TIME,16);
 }
}
static int publish(const char *output,K32Revision *revision,KpBuffer *buffer){
 K32Io tx;
 int e=k32_fs_begin_save(output,revision,&tx);
 if(e<0)return e;
 unsigned remaining=buffer->bytes;
 for(unsigned at=buffer->head;remaining;at=spool.next[at]){
  unsigned n=remaining>KP_SPOOL_PAGE?KP_SPOOL_PAGE:remaining;
  int wrote=k32_io_write(&tx,spool.data[at-1],n);
  if(wrote!=(int)n){e=wrote<0?wrote:-28;break;}
  remaining-=n;
 }
 if(!e)e=k32_io_commit(&tx);
 if(e<0){
  int closed=k32_io_abort(&tx,1);
  if(closed<0)return closed;
 }
 return e;
}
static int release(Pipeline *p,int error){
 int e=close_pipe(&p->writer);if(!error)error=e;
 e=close_pipe(&p->reader);if(!error)error=e;
 e=close_pipe(&p->err_write);if(!error)error=e;
 e=close_pipe(&p->err_read);if(!error)error=e;
 if(p->source){e=k32_io_close(p->source);if(!error)error=e;}
 if(error)finish(p->children,p->count);
 else if(p->output[0])error=publish(p->output,&p->revision,&p->buffer);
 if(!error&&p->diagnostic[0])error=publish(p->diagnostic,&p->err_revision,&p->errors);
 kp_discard(&spool,&p->errors);
 kp_discard(&spool,&p->buffer);
 return error;
}
static int prepare_output(Pipeline *p){
 int e=0;
 if(plan.output[0]){
  if(path(p->output,plan.output))return -22;
  if((e=k32_fs_revision(p->output,&p->revision)))return e;
 }
 /* Seed the private spool before starting children. Publish still checks
  * the original revision and happens only after all stages succeed. */
 if(plan.append&&p->revision.exists){
  unsigned left;
  int h=k32_fs_read(p->output,0,&left);
  if(h<0)return h;
  if(left!=p->revision.length)e=-11;
  while(!e&&left){
   unsigned n=left>sizeof bulk?sizeof bulk:left;
   int got=k32_io_read(h,bulk,n);
   if(got<=0){e=got?got:-5;break;}
   e=kp_append(&spool,&p->buffer,bulk,(unsigned)got);
   left-=(unsigned)got;
  }
  int closed=k32_io_close(h);
  if(e||closed)return e?e:closed;
 }
 return 0;
}
/* Parent keeps only the input writer and the final reader. Close each
 * transferred end immediately after the child has inherited its copy. */
static int launch(Pipeline *p,int background){
 p->count=plan.count;
 int e=prepare_output(p);if(e)return e;
 if(plan.diagnostic[0]){
  if(path(p->diagnostic,plan.diagnostic)||!k32_strcmp(p->output,p->diagnostic))return -22;
  if((e=k32_fs_revision(p->diagnostic,&p->err_revision)))return e;
  unsigned err[2];if((e=k32_pipe(err)))return e;
  p->err_read=err[0];p->err_write=err[1];
 }
 if(plan.input[0]){
  char input[K32_FS_PATH];if(path(input,plan.input))return -22;
  int h=k32_fs_read(input,0,&p->length);
  if(h<0)return h;
  p->source=(unsigned)h;
 }
 unsigned ends[2];
 e=k32_pipe(ends);if(e)return e;
 p->reader=ends[0];p->writer=ends[1];
 /* Background pipelines never consume keystrokes belonging to the prompt. */
 if(background&&!p->source&&(e=close_pipe(&p->writer)))return e;
 for(unsigned i=0;i<p->count;i++){
  e=k32_pipe(ends);if(e)return e;
  int child=spawn(plan.command[i],p->reader,ends[1],p->err_write);
  if(child>0)p->children[i]=(unsigned)child;
  int closed=close_pipe(&ends[1]);
  if(child<0||closed||(e=close_pipe(&p->reader))){
   close_pipe(&ends[0]);
   return child<0?child:closed?closed:e;
  }
  p->reader=ends[0];
 }
 return close_pipe(&p->err_write);
}
static int keyboard(Pipeline *p,int key){
 unsigned size=sizeof p->pending;
 if(!p->console&&!p->closed&&p->chunk<size){
  unsigned char byte;
  int n=k32_pipe_read(0,&byte,1);
  if(n==-38)p->console=1;
  else if(!n)p->closed=1;
  else if(n==1)p->pending[(p->at+p->chunk++)%size]=byte;
  else if(n!=-11)return n;
 }
 if(p->console&&key>=0&&(key&255)){
  unsigned c=key&255;
  if(c==4)p->closed=1;
  else if(!p->closed&&p->chunk+2<=size){
   p->pending[(p->at+p->chunk++)%size]=(unsigned char)c;
   if(c==13)p->pending[(p->at+p->chunk++)%size]=10;
  }
 }
 if(p->chunk){
  int n=k32_pipe_write(p->writer,p->pending+p->at,1);
  if(n>0){p->at=(p->at+1)%size;p->chunk--;}
  else if(n==-32)return close_pipe(&p->writer);
  else if(n!=-11)return n;
 }
 return p->closed&&!p->chunk?close_pipe(&p->writer):0;
}
static int feed(Pipeline *p,int background){
 unsigned char *buf=background?p->pending:bulk;
 unsigned cap=background?sizeof p->pending:sizeof bulk;
 if(p->at==p->chunk&&p->position<p->length){
  unsigned size=p->length-p->position;
  int n=k32_io_read(p->source,buf,size>cap?cap:size);
  if(n<=0)return n<0?n:-5;
  p->chunk=(unsigned)n;p->at=0;p->position+=(unsigned)n;
 }
 if(p->at<p->chunk){
  unsigned size=p->chunk-p->at;
  int n=k32_pipe_write(p->writer,buf+p->at,size>256?256:size);
  if(n==-32)return close_pipe(&p->writer);
  if(n>0)p->at+=(unsigned)n;
  else if(n!=-11)return n;
 }
 return p->position==p->length&&p->at==p->chunk?close_pipe(&p->writer):0;
}
/* One bounded turn per job. Zero means still running, one means success;
 * any negative result aborts the complete chain before publication. */
static int pump(Pipeline *p,int key,int background,unsigned *reason){
 if(p->writer){
  int e=p->source?feed(p,background):keyboard(p,key);
  if(e)return e;
 }
 if(p->err_read){
  unsigned char data[256];int n=k32_pipe_read(p->err_read,data,sizeof data);
  if(n>0){int e=kp_append(&spool,&p->errors,data,(unsigned)n);if(e)return e;}
  else if(!n){int e=close_pipe(&p->err_read);if(e)return e;}
  else if(n!=-11)return n;
 }
 if(!p->eof){
  unsigned char bytes[256];
  int n=k32_pipe_read(p->reader,bytes,sizeof bytes);
  if(n>0){
   if(p->output[0]){
    int e=kp_append(&spool,&p->buffer,bytes,(unsigned)n);
    if(e)return e;
   }else{
    int e=k32_stream_write(bytes,(unsigned)n);
    if(e!=n)return e<0?e:-5;
   }
   p->bytes+=(unsigned)n;
  }else if(!n)p->eof=1;
  else if(n!=-11)return n;
 }
 for(unsigned i=0;i<p->count;i++)if(p->children[i]){
  unsigned code,why;
  int e=k32_process_wait(p->children[i],&code,&why);
  if(!e){
   p->children[i]=0;p->done++;
   if(code||why){*reason=why;return code?-(int)code:-5;}
  }else if(e!=-11)return e;
 }
 return p->done==p->count&&p->eof&&!p->err_read;
}
static int execute(const char *line){
 shell_stats[4]=shell_stats[5]=shell_stats[6]=0;
 int e=parse(line);if(e)return e;
 Pipeline p={0};
 e=launch(&p,0);if(e)return release(&p,e);
 shell_stats[1]=2;shell_stats[2]=p.children[0];shell_stats[3]=p.children[1];
 for(;;){
  int key=k32_poll_key();
  if(key>=0){
   shell_stats[9]++;shell_stats[11]=(unsigned)key;
   if((key&255)==3){e=-130;break;}
  }
  unsigned reason;
  e=pump(&p,key,0,&reason);
  shell_stats[4]=p.bytes;shell_stats[5]=p.position;shell_stats[6]=p.done;
  if(e)break;
  refresh_jobs(0);
  k32_wait(K32_WAIT_TIME,1);
 }
 return release(&p,e<0?e:0);
}
static KpHistory history;
static K32Revision env_revision;
static int env_error;
#define ENV_FILE "KSHENV.TXT"
static int environment(int save){
 static char data[2048];
 unsigned size=0;
 if(save){
  if(env_error)return env_error;
  for(unsigned i=0;i<KP_VARS;i++)if(env.vars[i].name[0]){
   int n=k32_snprintf(data+size,sizeof data-size,"%s=%s\r\n",env.vars[i].name,env.vars[i].value);
   if(n<0||(unsigned)n>=sizeof data-size)return -7;
   size+=(unsigned)n;
  }
  int e=k32_io_save(ENV_FILE,data,size,&env_revision);
  if(e<0)return e;
 }else{
  int h=k32_io_open(ENV_FILE,0,&size);
  if(h==-2)return 0;
  if(h<0)return h;
  int got=size<sizeof data?k32_io_read(h,data,size):-7;
  int closed=k32_io_close(h);
  if(got<0)return got;
  if(closed||size!=(unsigned)got)return -5;
 }
 unsigned hash=2166136261u;
 for(unsigned i=0;i<size;i++)hash=(hash^(unsigned char)data[i])*16777619u;
 env_revision=(K32Revision){1,size,hash};
 if(save)return 0;
 /* Treat saved variables as data only. Reject the whole file on error. */
 KpEnv loaded={0};kp_set(&loaded,"PATH=TOOLS;APPS");
 data[size]=0;
 for(unsigned at=0;at<size;){
  unsigned start=at;
  while(at<size&&data[at]!='\n'&&data[at]!='\r'){
   if(!data[at])return -22;
   at++;
  }
  if(!kp_text((unsigned char *)data+start,at-start))return -22;
  data[at++]=0;
  if(data[start]&&kp_set(&loaded,data+start))return -22;
 }
 env=loaded;return 0;
}
static int builtin(const char *,const char *);
static int dispatch(const char *line,int script);
#include "work.inc"
/* Only one control prefix per line. No recursive dispatch or jumps. */
static int script_line(char *line,unsigned *status){
 unsigned count=1;
 int attempt=builtin(line,"try");
 if(attempt)word(&line);
 else if(builtin(line,"if")||builtin(line,"repeat")){
  int conditional=*line=='i';
  word(&line);
  char *kind=conditional?word(&line):0,*arg=word(&line);
  if(!*arg||!*line)return -22;
  if(conditional&&same(kind,"exist")){
   char file[K32_FS_PATH];if(path(file,arg))return -22;
   int h=k32_fs_read(file,0,0);
   if(h==-2)return 0;
   if(h<0)return h;
   int e=k32_io_close(h);if(e)return e;
  }else{
   unsigned n=0;
   while(*arg){
    if(*arg<'0'||*arg>'9'||n>6553)return -22;
    n=n*10+(*arg++-'0');
   }
   if(conditional){
    if(!same(kind,"errorlevel")||n>65535)return -22;
    if(*status<n)return 0;
   }else{
    if(!n||n>100)return -22;
    count=n;
   }
  }
 }
 if(!*line)return -22;
 while(count--){
  if(interrupt())return -130;
  int e=dispatch(line,1);
  *status=e<0?(unsigned)-e:(unsigned)e;
  if(e)return attempt&&e!=-130?0:e;
 }
 return 0;
}
static int script_file(const char *name,int optional){
 unsigned size;
 char file[K32_FS_PATH];if(path(file,name))return -22;
 int h=k32_fs_read(file,0,&size);
 if(optional&&h==-2)return 0;
 if(h<0)return h;
 static char data[4097];
 int e=size>=sizeof data?-7:0;
 for(unsigned i=0;!e&&i<size;){
  int got=k32_io_read(h,data+i,size-i);
  if(got<=0)e=got?got:-5;
  else i+=(unsigned)got;
 }
 int closed=k32_io_close(h);
 if(e||closed)return e?e:closed;
 data[size]=0;
 unsigned status=0;
 for(unsigned i=0,number=1;i<size;number++){
  unsigned start=i;
  while(i<size&&data[i]!='\r'&&data[i]!='\n'){
   if(i-start>=126)return -22;
   i++;
  }
  if(!kp_text((unsigned char *)data+start,i-start))return -22;
  if(i<size){
   if(data[i]=='\r'&&data[i+1]=='\n')data[i++]=0;
   data[i++]=0;
  }
  char *line=data+start;
  while(*line==' ')line++;
  if(!*line||builtin(line,"rem"))continue;
  e=script_line(line,&status);
  if(e){k32_printf("batch line %u\r\n",number);break;}
 }
 return e;
}
static int dispatch(const char *line,int script){
 char expanded[128];
 int e=kp_expand(&env,line,expanded);if(e)return e;
 line=expanded;
 while(*line==' ')line++;
 if(!k32_strcmp(line,"saveenv"))return environment(1);
 if(!k32_strcmp(line,"history")){
  for(unsigned i=history.count;i;i--)
   k32_printf("%s\r\n",history.lines[(history.next+KP_HISTORY-i)%KP_HISTORY]);
  return 0;
 }
 if(builtin(line,"set")||builtin(line,"path")){
  int path=*line=='p';
  line+=path?4:3;
  while(*line==' ')line++;
  if(!*line){
   for(unsigned i=0;i<(path?1:KP_VARS);i++)
    if(env.vars[i].name[0])k32_printf("%s=%s\r\n",env.vars[i].name,env.vars[i].value);
   return 0;
  }
  if(!path)return kp_set(&env,line);
  char assignment[134]="PATH=";
  k32_memcpy(assignment+5,line,k32_strlen(line)+1);
  return kp_set(&env,assignment);
 }
 if(builtin(line,"batch")){
  line+=5;while(*line==' ')line++;
  return script||!*line?-22:script_file(line,0);
 }
 int handled;e=work_command(line,&handled);
 return e||handled?e:execute(line);
}
static int run_line(const char *line){
 int e=dispatch(line,0);
 shell_stats[1]=1;shell_stats[7]=(unsigned)e;shell_stats[8]++;
 return e;
}
static void report_job(KpJob *job){
 job->pending=0;
 const char *label=job->service?"Service":"Job";
 if(job->done)k32_printf("%s %u exit %u, reason %u  %s (%u B)\r\n",label,job->token,job->code,job->reason,job->command,job->bytes);
 else{
  k32_printf("%s %u running  %s\r\n",label,job->token,job->command);
  Pipeline *p=job->pipeline;
  if(p)k32_printf("  %u/%u stages, read %u/%u B, wrote %u B\r\n",p->done,p->count,p->position,p->length,p->bytes);
 }
}
static void complete(KpJob *job,int error,unsigned reason){
 if(job->pipeline){
  job->bytes=job->pipeline->bytes;
  error=release(job->pipeline,error);
  k32_free_memory(job->pipeline);job->pipeline=0;
 }
 job->code=(unsigned)-error;job->reason=reason;job->done=job->pending=1;
 shell_stats[13]=job->code;shell_stats[14]=reason;shell_stats[15]++;
}
static void refresh_jobs(int notify){
 unsigned first=0;
 for(unsigned i=0;i<capacity;i++){
  KpJob *job=jobs+i;
  if(!job->token||job->done)continue;
  if(job->pipeline){
   unsigned reason=0;
   int e=pump(job->pipeline,-1,1,&reason);
   if(e)complete(job,e<0?e:0,reason);
  }else{
   unsigned code,why;
   int e=k32_process_wait(job->token,&code,&why);
   if(!e)complete(job,-(int)code,why);
   else if(e!=-11)complete(job,e,KP_REPLACED);
  }
  if(!job->done){if(!first)first=job->token;}
  else if(notify){k32_printf("\r\n");report_job(job);k32_printf("K32> ");}
 }
 shell_stats[12]=first;
}
static int reserve_job(void){
 int index=kp_job_slot(jobs,capacity);
 if(index>=0)return index;
 unsigned count=capacity?capacity*2:KP_JOB_INITIAL;
 if(count>0x400000/sizeof(KpJob))return -12;
 KpJob *more=k32_realloc(jobs,count*sizeof *jobs);
 if(!more)return -12;
 jobs=more;index=(int)capacity;
 k32_memset(jobs+capacity,0,(count-capacity)*sizeof *jobs);
 capacity=count;
 return index;
}
static int start_job(const char *command,unsigned service){
 char expanded[128];
 int e=kp_expand(&env,command,expanded);if(e)return e;
 command=expanded;
 e=parse(command);if(e)return e;
 refresh_jobs(0);
 int index=reserve_job();if(index<0)return index;
 KpJob job={.service=service};
 if(plan.count==1&&!plan.input[0]&&!plan.output[0]&&!plan.diagnostic[0]){
  int token=spawn(plan.command[0],0,0,0);
  if(token<0)return token;
  job.token=(unsigned)token;
 }else{
  Pipeline *p=k32_calloc(1,sizeof *p);
  if(!p)return -12;
  e=launch(p,1);
  if(e){e=release(p,e);k32_free_memory(p);return e;}
  job.token=p->children[0];job.pipeline=p;
 }
 /* Keep the first stage token as the chain's immutable identifier even
  * when it is reaped before the final reader sees EOF. */
 while(*command==' ')command++;
 unsigned n=k32_strlen(command);
 if(n>=sizeof job.command)n=sizeof job.command-1;
 k32_memcpy(job.command,command,n);
 jobs[index]=job;
 if(!shell_stats[12])shell_stats[12]=job.token;
 k32_printf("%s %u\r\n",service?"Service":"Background job",job.token);
 return 0;
}
static void list_jobs(unsigned services){
 refresh_jobs(0);unsigned found=0;
 for(unsigned i=0;i<capacity;i++)if(jobs[i].token&&(!services||jobs[i].service)){
  report_job(jobs+i);found++;
 }
 if(!found)k32_printf("No background job\r\n");
}
static int builtin(const char *line,const char *name){
 while(*name)if(*line++!=*name++)return 0;
 return !*line||*line==' ';
}
static void select_job(const char *arg,int mode,int service){
 int cancel=mode==1;
 refresh_jobs(0);
 int index=kp_job_target(jobs,capacity,arg);
 if(index<0|| (service&&!jobs[index].service)){
  if(index==-16)k32_printf("Specify a job token from jobs\r\n");
  else if(index==-22)k32_printf("Invalid job token\r\n");
  else k32_printf("No background job\r\n");
  return;
 }
 KpJob *job=jobs+index;
cancel_selected:
 if(cancel&&!job->done){
  if(job->pipeline){complete(job,-130,KP_CANCELLED);refresh_jobs(0);}
  else{
   int e=k32_process_cancel(job->token);
   if(e){k32_printf("cancel error %d\r\n",e);return;}
  }
 }
 /* Ctrl+C interrupts a wait without killing the selected background job. */
 while(!job->done){
  int key=cancel?-1:k32_poll_key();
  if(key>=0&&(key&255)==3){
   k32_printf("^C\r\n");
   if(mode!=2)return;
   cancel=1;goto cancel_selected;
  }
  k32_wait(K32_WAIT_TIME,16);
  refresh_jobs(0);
 }
 report_job(job);
 if(mode!=1){
  shell_stats[7]=0u-job->code;*job=(KpJob){0};
  for(unsigned i=0;i<capacity;i++)if(jobs[i].token)return;
  k32_free_memory(jobs);jobs=0;capacity=0;
 }
}
static void close_jobs(void){
 for(unsigned i=0;i<capacity;i++){
  KpJob *job=jobs+i;
  if(!job->token||job->done)continue;
  if(job->pipeline)complete(job,-130,KP_CANCELLED);
  else finish(&job->token,1);
 }
 k32_free_memory(jobs);
}
/* Wake periodically only when a background job needs a turn. Check an
 * inherited stdin first, just as k32_getchar does on the idle path. */
static int read_key(unsigned used){
 for(;;){
  unsigned char byte;
  int n=k32_pipe_read(0,&byte,1);
  if(n==1)return byte;
  if(n==-38){
   int key=k32_poll_key();
   if(key==0x3a00||key==0x3d00)return key;
   if(key>=0&&(key&255))return key&255;
   if(!shell_stats[12]){
    if(key<0&&key!=-11)return key;
    int e=k32_wait(K32_WAIT_KEY,0);if(e<0)return e;
    continue;
   }
   if(key<0&&key!=-11)return key;
  }else if(n!=-11)return n<0?n:-1;
  k32_wait(K32_WAIT_TIME|K32_WAIT_KEY,16);
  refresh_jobs(!used);
 }

}
static int batch(int argc,char **argv,char line[128]){
 unsigned used=0;
 for(int i=2;i<argc;i++){
  unsigned n=k32_strlen(argv[i]);
  if(used+n+(used?1:0)>=128)return 22;
  if(used)line[used++]=' ';
  k32_memcpy(line+used,argv[i],n);used+=n;
 }
 line[used]=0;
 int e=run_line(line);
 k32_printf("KSH32 status %d\r\n",e);
 return e<0?-e:e;
}
int main(int argc,char **argv){
 kp_set(&env,"PATH=TOOLS;APPS");
 if(!(k32_query()&K32_FEATURE_PROCESS))return 38;
 k32_printf("KSH32: protected processes, up to four pipes, Work <input >output\r\n");
 char line[128];
 if(argc>1&&!k32_strcmp(argv[1],"/C"))return batch(argc,argv,line);
 shell_stats[1]=0;
 if(argc<2||k32_strcmp(argv[1],"/D")){
  env_error=environment(0);
  if(env_error)k32_printf("KSHENV.TXT error %d\r\n",env_error);
  else{
   int e=script_file("KSHINIT.TXT",1);
   if(e)k32_printf("KSHINIT.TXT error %d\r\n",e);
  }
 }else env_error=-13;
 shell_stats[1]=1;
 for(;;){
  refresh_jobs(0);
  /* Completions while typing or running another command wait until the
   * next prompt so they cannot corrupt the current input line. */
  for(unsigned i=0;i<capacity;i++)if(jobs[i].pending)report_job(jobs+i);
  k32_printf("K32> ");
  unsigned used=0,cycle=0;
  char prefix[128];history.depth=0;shell_stats[10]=0;
  for(;;){
   int c=read_key(used);
   if(c<0){close_jobs();return 1;}
   shell_stats[9]++;shell_stats[11]=(unsigned)c;
   if(c!=9)cycle=0;
   line[used]=0;
   if(c==9||c==0x3a00||c==0x3d00){
    const char *replacement;
    if(c==9){
     if(!cycle)k32_memcpy(prefix,line,used+1);
     replacement=kp_completion(prefix,cycle++);
     if(cycle>1&&replacement==kp_completion(prefix,0))cycle=1;
    }else replacement=kp_recall(&history,line,c==0x3a00);
    if(replacement){
     unsigned n=k32_strlen(replacement),common=0;
     while(common<n&&common<used&&line[common]==replacement[common])common++;
     while(used>common){k32_write("\b \b",3);used--;}
     k32_memcpy(line,replacement,n+1);
     if(n>common)k32_write(line+common,n-common);
     used=n;shell_stats[10]=n;
    }
    continue;
   }
   if(c==3){used=0;line[0]=0;k32_write("^C\r\n",4);break;}
   if(c=='\r'||c=='\n'){line[used]=0;k32_write("\r\n",2);break;}
   if(c==8){if(used){used--;shell_stats[10]=used;k32_write("\b \b",3);}continue;}
   if(c>=32&&c<127&&used<126){
    line[used++]=(char)c;shell_stats[10]=used;k32_putchar((unsigned)c);
   }
  }
  if(!used)continue;
  kp_remember(&history,line);
  if(!k32_strcmp(line,"exit")){close_jobs();return 0;}
  if(builtin(line,"bg")||builtin(line,"service start")){
   unsigned service=line[0]=='s';
   int e=start_job(line+(service?13:2),service);
   if(e)k32_printf("Start error %d\r\n",e);
   continue;
  }
  if(!k32_strcmp(line,"jobs")){list_jobs(0);continue;}
  if(!k32_strcmp(line,"service list")){list_jobs(1);continue;}
  if(builtin(line,"service stop")){select_job(line+12,1,1);continue;}
  if(builtin(line,"fg")){select_job(line+2,2,0);continue;}
  if(builtin(line,"wait")){select_job(line+4,0,0);continue;}
  if(builtin(line,"cancel")){select_job(line+6,1,0);continue;}
  if(!k32_strcmp(line,"status")){k32_printf("KSH32 status %d\r\n",(int)shell_stats[7]);continue;}
  if(!k32_strcmp(line,"help")){k32_printf("dir [*.TXT], cd, mkdir, copy, move, del (Trash)\r\nfind word FILE, sort FILE, 2>ERR.TXT\r\nbatch: try, if errorlevel N, if exist FILE, repeat N\r\n");k32_printf("Up/Down history, Tab complete, saveenv, KSHINIT.TXT\r\n");k32_printf("echo text | upper >>OUT.TXT   cat <IN.TXT | wc\r\nset NAME=value, %%NAME%%, path TOOLS;APPS, batch FILE.TXT\r\nbg COMMAND [| COMMAND] [<IN.TXT] [>OUT.TXT]\r\nservice start COMMAND, service list, service stop TOKEN\r\njobs, fg TOKEN, wait TOKEN, cancel TOKEN, status, exit\r\nCtrl+C cancels foreground\r\n");continue;}
  int e=run_line(line);if(e)k32_printf("KSH32 error %d; output original retained\r\n",e);
 }
}
