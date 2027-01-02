#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "shell.h"
static void job_targets(void){
 KpJob jobs[16]={0};
 assert(kp_job_target(jobs,KP_JOB_INITIAL,"")==-10);
 for(unsigned i=0;i<KP_JOB_INITIAL;i++){
  assert(kp_job_slot(jobs,KP_JOB_INITIAL)==(int)i);
  jobs[i].token=i+100;
  assert(kp_job_target(jobs,KP_JOB_INITIAL,"")==(i?-16:0));
 }
 assert(kp_job_slot(jobs,KP_JOB_INITIAL)==-1);
 assert(kp_job_target(jobs,KP_JOB_INITIAL," 102 ")==2);
 assert(kp_job_target(jobs,KP_JOB_INITIAL,"42")==-10);
 const char *bad[]={"-1","+101","0","101a","101 102","2147483648","4294967397"};
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(kp_job_target(jobs,KP_JOB_INITIAL,bad[i])==-22);
 for(unsigned i=KP_JOB_INITIAL;i<16;i++){
  assert(kp_job_slot(jobs,i)==-1);
  assert(kp_job_slot(jobs,i+1)==(int)i);
  jobs[i].token=i+100;
 }
 assert(kp_job_target(jobs,16,"115")==15);
 assert(kp_job_target(jobs,KP_JOB_INITIAL,"115")==-10);
 jobs[3].token=0x7fffffffu;
 assert(kp_job_target(jobs,KP_JOB_INITIAL,"2147483647")==3);
 jobs[2].done=jobs[0].done=jobs[1].done=1;
 assert(kp_job_target(jobs,KP_JOB_INITIAL,"")==3&&kp_job_target(jobs,KP_JOB_INITIAL,"102")==2);
 assert(kp_job_slot(jobs,KP_JOB_INITIAL)==0);
 jobs[0]=(KpJob){.token=200};
 assert(kp_job_target(jobs,KP_JOB_INITIAL,"100")==-10&&kp_job_slot(jobs,KP_JOB_INITIAL)==1);
}
static void spools(void){
 static KpSpool spool;
 static unsigned char input[KP_SPOOL_PAGE+2];
 KpBuffer a={0},b={0},full={0};
 memset(input,11,sizeof input);
 assert(!kp_append(&spool,&a,input,KP_SPOOL_PAGE-1));
 memset(input,22,sizeof input);
 assert(!kp_append(&spool,&b,input,KP_SPOOL_PAGE+2));
 assert(!kp_append(&spool,&a,input,3));
 assert(a.head==1&&b.head==2&&b.tail==3&&a.tail==4);
 assert(spool.next[a.head]==a.tail&&spool.next[b.head]==b.tail);
 assert(spool.data[a.head-1][KP_SPOOL_PAGE-2]==11&&spool.data[a.head-1][KP_SPOOL_PAGE-1]==22);
 kp_discard(&spool,&a);
 for(unsigned i=0;i<KP_SPOOL_PAGES-2;i++)assert(!kp_append(&spool,&full,input,KP_SPOOL_PAGE));
 assert(kp_append(&spool,&full,input,1)==-27);
 assert(b.bytes==KP_SPOOL_PAGE+2&&spool.next[b.head]==b.tail);
 kp_discard(&spool,&b);kp_discard(&spool,&full);
 for(unsigned i=0;i<KP_SPOOL_PAGES;i++)assert(!kp_append(&spool,&a,input,KP_SPOOL_PAGE));
 assert(a.bytes==1048576&&kp_append(&spool,&b,input,1)==-27);
 kp_discard(&spool,&a);
 for(unsigned i=0;i<=KP_SPOOL_PAGES;i++)assert(!spool.next[i]);
}
int main(void){
 KpHistory history={0};
 assert(!kp_recall(&history,"",1));
 for(int i=0;i<20;i++){
  char text[32];snprintf(text,sizeof text,"echo %d",i);
  kp_remember(&history,text);kp_remember(&history,text);
 }
 assert(history.count==16&&!strcmp(kp_recall(&history,"draft",1),"echo 19"));
 assert(!strcmp(kp_recall(&history,"",0),"draft")&&!kp_recall(&history,"",0));
 for(int i=0;i<16;i++)assert(kp_recall(&history,"",1));
 assert(!kp_recall(&history,"",1));
 assert(!strcmp(kp_completion("EC",0),"echo ")&&!kp_completion("xyz",0));
 assert(!strcmp(kp_completion("h",1),"history"));
 KpShell split;
 assert(!kp_shell_parse("tool 2>err.txt >out.txt",&split));
 assert(!strcmp(split.diagnostic,"ERR.TXT")&&!strcmp(split.output,"OUT.TXT")&&!strcmp(split.command[0],"TOOL"));
 assert(kp_shell_parse("tool 2>x 2>y",&split)&&kp_shell_parse("tool 2>>x",&split));
 assert(kp_match("a?*.txt","AbC.TXT")&&!kp_match("A?.TXT","A.TXT")&&kp_match("*.*","DATA"));
 const unsigned char jp[]={0x82,0xa0,0xb1,0x81,0x7c};
 assert(!kp_shell_parse("echo \x81\x7c >jp.txt",&split)&&split.count==1&&!strcmp(split.output,"JP.TXT"));
 assert(kp_shell_parse("echo \x81",&split)==-22);
 assert(kp_text(jp,5)&&!kp_text(jp,4));
 KpEnv env={0};KpShell cmd;char expanded[128];
 assert(!kp_set(&env,"PATH=tools;apps")&&!kp_set(&env,"word=Hello"));
 assert(!kp_expand(&env,"echo %WORD% %% | upper >>OUT.TXT",expanded));
 assert(!kp_shell_parse(expanded,&cmd)&&cmd.append&&!kp_resolve(&env,&cmd));
 assert(!strcmp(cmd.command[0],"KTOOL32.EXE echo Hello %")&&!strcmp(cmd.command[1],"KTOOL32.EXE upper"));
 assert(!kp_set(&env,"a=0123456789012345678901234567890123456789012345678901234567890123"));
 assert(kp_expand(&env,"%a%%a%",expanded)==-7&&kp_expand(&env,"%a",expanded)==-22);
 assert(!kp_set(&env,"WORD=")&&kp_expand(&env,"%word%",expanded)==-2);
 assert(kp_set(&env,"path=..")==-22&&!kp_set(&env,"PATH=APPS"));
 assert(!kp_shell_parse("echo >x",&cmd)&&!cmd.append&&!kp_resolve(&env,&cmd)&&!strcmp(cmd.command[0],"ECHO.EXE"));
 assert(kp_shell_parse("echo >>>x",&cmd)&&kp_shell_parse("echo >>x >y",&cmd));

 job_targets();spools();
 KpShell p;assert(!kp_shell_parse("  ktool32.exe echo \"a | b\" | ktool32.exe upper > out.txt < in.txt",&p));assert(p.count==2&&!strcmp(p.command[0],"KTOOL32.EXE echo \"a | b\"")&&!strcmp(p.command[1],"KTOOL32.EXE upper")&&!strcmp(p.input,"IN.TXT")&&!strcmp(p.output,"OUT.TXT"));
 assert(!kp_shell_parse("A.EXE | B.EXE | C.EXE", &p)&&p.count==3&&!strcmp(p.command[2],"C.EXE"));
 assert(!kp_shell_parse("A.EXE|B.EXE|C.EXE|D.EXE|E.EXE >out.txt",&p));
 assert(p.count==5&&!strcmp(p.command[4],"E.EXE")&&!strcmp(p.output,"OUT.TXT"));
 const char *bad[]={"","| X.EXE","X.EXE |","X.EXE || Y.EXE","A.EXE|B.EXE|C.EXE|D.EXE|E.EXE|F.EXE","X.EXE >","X.EXE > A.TXT > B.TXT","X.EXE < ../A.TXT","X.EXE > A:B.TXT","X.EXE \"oops","X.EXE & Y.EXE","X.EXE > LONGER123.TXT"};for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(kp_shell_parse(bad[i],&p)==-22);
 char longline[129];memset(longline,'x',128);longline[128]=0;assert(kp_shell_parse(longline,&p)==-22);puts("bounded shell quoting, pipelines and Work redirection parser PASS");}
