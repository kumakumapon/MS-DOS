/* Bounded grammar for pipelines and Work redirections. */
#include "shell.h"
static unsigned upper(unsigned c){return c>='a'&&c<='z'?c-32:c;}
static int name(const char *s,unsigned n,char out[13]){
 if(!n||n>12)return -22;
 unsigned dot=0;
 for(unsigned i=0;i<n;i++){unsigned c=upper((unsigned char)s[i]);if(c=='.'){if(dot||!i||i>8||n-i<2||n-i>4)return -22;dot=i;}else if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return -22;out[i]=(char)c;}
 if(!dot&&n>8)return -22;
 out[n]=0;return 0;
}
int kp_shell_parse(const char *line,KpShell *out){
 *out=(KpShell){0};unsigned at=0,length=0,quote=0,which=0,total=0;
 while(line[at]){
  unsigned c=(unsigned char)line[at++];if(++total>126||c<32||c>126||((c=='&'||c==';')&&!quote))return -22;
  if(c=='"')quote^=1;
  if(!quote&&(c=='<'||c=='>')){
   char *target=c=='<'?out->input:out->output;if(target[0])return -22;
   while(line[at]==' '){at++;if(++total>126)return -22;}unsigned begin=at;
   while(line[at]&&line[at]!=' '&&line[at]!='|'&&line[at]!='<'&&line[at]!='>'){at++;if(++total>126)return -22;}
   int e=name(line+begin,at-begin,target);if(e)return e;continue;
  }
  if(!quote&&c=='|'){
   while(length&&out->command[which][length-1]==' ')length--;
   if(which+1>=KP_SHELL_COMMANDS||!length)return -22;
   out->command[which][length]=0;which++;length=0;continue;
  }
  if(!length&&c==' ')continue;
  if(length>=127)return -22;
   out->command[which][length++]=(char)c;
 }
 if(quote)return -22;
 while(length&&out->command[which][length-1]==' ')length--;
 if(!length)return -22;
 
   out->command[which][length]=0;
 for(unsigned n=0;n<=which;n++)for(unsigned i=0;out->command[n][i]&&out->command[n][i]!=' ';i++)out->command[n][i]=(char)upper((unsigned char)out->command[n][i]);
 out->count=which+1;return 0;
}

/* Retain a finished job for wait until a new launch needs its slot.
 * Tokens never wrap. Never evict a live child. */
int kp_job_slot(const KpJob *jobs,unsigned count){
 int oldest=-1;
 for(unsigned i=0;i<count;i++){
  if(!jobs[i].token)return (int)i;
  if(jobs[i].done&&(oldest<0||jobs[i].token<jobs[oldest].token))oldest=(int)i;
 }
 return oldest;
}

/* Only a single running child can be selected implicitly. A decimal token
 * refers to this shell's retained job, never to a reusable manager slot. */
int kp_job_target(const KpJob *jobs,unsigned count,const char *arg){
 while(*arg==' ')arg++;
 if(!*arg){
  int current=-10;
  for(unsigned i=0;i<count;i++)if(jobs[i].token&&!jobs[i].done){
   if(current>=0)return -16;
   current=(int)i;
  }
  return current;
 }
 unsigned token=0;
 while(*arg>='0'&&*arg<='9'){
  unsigned digit=(unsigned)(*arg++-'0');
  if(token>(0x7fffffffu-digit)/10)return -22;
  token=token*10+digit;
 }
 while(*arg==' ')arg++;
 if(!token||*arg)return -22;
 for(unsigned i=0;i<count;i++)if(jobs[i].token==token)return (int)i;
 return -10;
}

/* Interleaved output from different commands must stay separate until each
 * pipeline has seen EOF and every child has succeeded. A failed append may
 * have filled its tail page; discard the whole chain on any error. */
int kp_append(KpSpool *s,KpBuffer *b,const unsigned char *data,unsigned n){
 while(n){
  unsigned offset=b->bytes%KP_SPOOL_PAGE;
  if(!offset){
   unsigned at=1;
   while(at<=KP_SPOOL_PAGES&&s->next[at])at++;
   if(at>KP_SPOOL_PAGES)return -27;
   if(b->tail)s->next[b->tail]=at;
   else b->head=at;
   s->next[at]=KP_SPOOL_END;
   b->tail=at;
  }
  unsigned take=KP_SPOOL_PAGE-offset;
  if(take>n)take=n;
  for(unsigned i=0;i<take;i++)s->data[b->tail-1][offset+i]=data[i];
  b->bytes+=take;data+=take;n-=take;
 }
 return 0;
}
void kp_discard(KpSpool *s,KpBuffer *b){
 unsigned at=b->head;
 while(at&&at!=KP_SPOOL_END){
  unsigned next=s->next[at];
  s->next[at]=0;at=next;
 }
 *b=(KpBuffer){0};
}
