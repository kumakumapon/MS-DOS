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
  unsigned c=(unsigned char)line[at++];if(c>=128){
   unsigned bytes=(c>=161&&c<=223)?1:2;
   if(total+bytes>126||length+bytes>126||!kp_text((const unsigned char *)line+at-1,bytes))return -22;
   out->command[which][length++]=(char)c;
   if(bytes==2)out->command[which][length++]=line[at++];
   total+=bytes;continue;
  }
  if(++total>126||c<32||c>126||((c=='&'||c==';')&&!quote))return -22;
  if(c=='"')quote^=1;
  if(!quote&&(c=='<'||c=='>')){
   int diag=c=='>'&&length&&out->command[which][length-1]=='2'&&
    (length==1||out->command[which][length-2]==' ');
   if(diag){length--;if(line[at]=='>')return -22;}
   char *target=diag?out->diagnostic:c=='<'?out->input:out->output;if(target[0])return -22;
   if(c=='>'&&line[at]=='>'){out->append=1;at++;if(++total>126)return -22;}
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

static int equal(const char *a,const char *b){
 while(*a&&*a==*b){a++;b++;}
 return *a==*b;
}
static int lookup(const KpEnv *env,const char *key,unsigned n){
 if(!n||n>=sizeof env->vars[0].name)return -22;
 for(unsigned i=0;i<KP_VARS;i++){
  unsigned j=0;
  while(j<n&&upper((unsigned char)key[j])==(unsigned char)env->vars[i].name[j])j++;
  if(j==n&&!env->vars[i].name[n])return (int)i;
 }
 return -2;
}
/* Slot zero holds PATH. The trusted loader remains responsible for all file access. */
int kp_set(KpEnv *env,const char *s){
 unsigned n=0;
 while(s[n]&&s[n]!='='){
  unsigned c=upper((unsigned char)s[n++]);
  if(!(c=='_'||(c>='A'&&c<='Z')||(n>1&&c>='0'&&c<='9')))return -22;
 }
 if(!s[n])return -22;
 int index=lookup(env,s,n);
 if(index==-22)return index;
 const char *v=s+n+1;
 unsigned size=0;
 while(v[size])if(++size>=sizeof env->vars[0].value)return -7;
 if(index==-2){
  if(!size)return 0;
  for(index=0;index<KP_VARS&&env->vars[index].name[0];index++){}
  if(index==KP_VARS)return -28;
 }
 KpVar next={0};
 for(unsigned i=0;i<n;i++)next.name[i]=(char)upper((unsigned char)s[i]);
 for(unsigned i=0;i<size;i++)next.value[i]=index?v[i]:(char)upper((unsigned char)v[i]);
 if(!index&&(!equal(next.name,"PATH")||(!equal(next.value,"TOOLS;APPS")&&
    !equal(next.value,"TOOLS")&&!equal(next.value,"APPS"))))return -22;
 env->vars[index]=size?next:(KpVar){0};
 return 0;
}
int kp_expand(const KpEnv *env,const char *s,char out[128]){
 unsigned n=0;
 while(*s){
  if(n>=126)return -7;
  if(*s!='%'){out[n++]=*s++;continue;}
  if(*++s=='%'){out[n++]='%';s++;continue;}
  const char *key=s;
  while(*s&&*s!='%')s++;
  if(!*s)return -22;
  int index=lookup(env,key,(unsigned)(s-key));s++;
  if(index<0)return index;
  const char *v=env->vars[index].value;
  while(*v){if(n>=126)return -7;out[n++]=*v++;}
 }
 out[n]=0;return 0;
}
int kp_resolve(const KpEnv *env,KpShell *plan){
 const char *path=env->vars[0].value;
 for(unsigned i=0;i<plan->count;i++){
  char *s=plan->command[i];
  unsigned n=0,len=0;
  while(s[len])len++;
  while(s[n]&&s[n]!=' '&&s[n]!='.')n++;
  if(s[n]=='.')continue;
  char saved=s[n];s[n]=0;
  int tool=path[0]=='T'&&(equal(s,"ECHO")||equal(s,"CAT")||equal(s,"UPPER")||equal(s,"WC"));
  s[n]=saved;
  if(!tool&&equal(path,"TOOLS"))return -2;
  unsigned add=tool?12:4,pos=tool?0:n;
  if(len+add>126)return -7;
  for(unsigned j=len+1;j>pos;j--)s[j-1+add]=s[j-1];
  const char *text=tool?"KTOOL32.EXE ":".EXE";
  for(unsigned j=0;j<add;j++)s[pos+j]=text[j];
  if(tool)for(unsigned j=0;j<n;j++)s[add+j]+=32;
 }
 return 0;
}

static void copy_line(char *to,const char *from){
 unsigned n=0;
 while(n<126&&from[n]){to[n]=from[n];n++;}
 to[n]=0;
}
void kp_remember(KpHistory *h,const char *line){
 h->depth=0;
 if(!*line||(h->count&&equal(line,h->lines[(h->next+KP_HISTORY-1)%KP_HISTORY])))return;
 copy_line(h->lines[h->next],line);
 h->next=(h->next+1)%KP_HISTORY;
 if(h->count<KP_HISTORY)h->count++;
}
const char *kp_recall(KpHistory *h,const char *line,int older){
 if(older){
  if(h->depth==h->count)return 0;
  if(!h->depth)copy_line(h->draft,line);
  h->depth++;
 }else{
  if(!h->depth)return 0;
  h->depth--;
 }
 return h->depth?h->lines[(h->next+KP_HISTORY-h->depth)%KP_HISTORY]:h->draft;
}
/* Repeated Tab cycles through commands matching the original prefix. */
const char *kp_completion(const char *prefix,unsigned index){
 static const char *const names[]={"batch ","bg ","cancel ","cat ","cd ","copy ","del ","dir ","find ","mkdir ","move ","sort ","echo ","exit","fg ","help","history",
  "jobs","path ","saveenv","service list","service start ","service stop ","set ","status","upper ","wait ","wc ","KTOOL32.EXE "};
 const char *first=0;
 for(unsigned i=0;i<sizeof names/sizeof *names;i++){
  unsigned n=0;
  while(prefix[n]&&upper((unsigned char)prefix[n])==upper((unsigned char)names[i][n]))n++;
  if(!prefix[n]){
   if(!first)first=names[i];
   if(!index--)return names[i];
  }
 }
 return first;
}

int kp_match(const char *pattern,const char *text){
 const char *star=0,*retry=0;
 if(equal(pattern,"*.*"))return 1;
 while(*text){
  if(*pattern=='*'){star=++pattern;retry=text;}
  else if(*pattern=='?'||upper((unsigned char)*pattern)==upper((unsigned char)*text)){pattern++;text++;}
  else if(star){pattern=star;text=++retry;}
  else return 0;
 }
 while(*pattern=='*')pattern++;
 return !*pattern;
}
/* Accept printable ASCII, single-byte kana and complete Shift-JIS pairs. */
int kp_text(const unsigned char *s,unsigned size){
 for(unsigned i=0;i<size;i++){
  unsigned c=s[i];
  if((c>=32&&c<=126)||(c>=161&&c<=223))continue;
  if(!((c>=129&&c<=159)||(c>=224&&c<=252))||++i==size)return 0;
  if(s[i]<64||s[i]==127||s[i]>252)return 0;
 }
 return 1;
}
