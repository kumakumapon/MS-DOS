#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "shell.h"
static void job_targets(void){
 KpJob jobs[KP_SHELL_JOBS]={0};
 assert(kp_job_target(jobs,"")==-10);
 for(unsigned i=0;i<KP_SHELL_JOBS;i++){
  assert(kp_job_slot(jobs)==(int)i);
  jobs[i].token=i+100;
  assert(kp_job_target(jobs,"")==(i?-16:0));
 }
 assert(kp_job_slot(jobs)==-1);
 assert(kp_job_target(jobs," 102 ")==2);
 assert(kp_job_target(jobs,"42")==-10);
 const char *bad[]={"-1","+101","0","101a","101 102","2147483648","4294967397"};
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(kp_job_target(jobs,bad[i])==-22);
 jobs[3].token=0x7fffffffu;
 assert(kp_job_target(jobs,"2147483647")==3);
 jobs[2].done=jobs[0].done=jobs[1].done=1;
 assert(kp_job_target(jobs,"")==3&&kp_job_target(jobs,"102")==2);
 assert(kp_job_slot(jobs)==0);
 jobs[0]=(KpJob){.token=200};
 assert(kp_job_target(jobs,"100")==-10&&kp_job_slot(jobs)==1);
}
int main(void){
 job_targets();
 KpShell p;assert(!kp_shell_parse("  ktool32.exe echo \"a | b\" | ktool32.exe upper > out.txt < in.txt",&p));assert(p.count==2&&!strcmp(p.command[0],"KTOOL32.EXE echo \"a | b\"")&&!strcmp(p.command[1],"KTOOL32.EXE upper")&&!strcmp(p.input,"IN.TXT")&&!strcmp(p.output,"OUT.TXT"));
 assert(!kp_shell_parse("A.EXE | B.EXE | C.EXE", &p)&&p.count==3&&!strcmp(p.command[2],"C.EXE"));
 assert(!kp_shell_parse("A.EXE|B.EXE|C.EXE|D.EXE|E.EXE >out.txt",&p));
 assert(p.count==5&&!strcmp(p.command[4],"E.EXE")&&!strcmp(p.output,"OUT.TXT"));
 const char *bad[]={"","| X.EXE","X.EXE |","X.EXE || Y.EXE","A.EXE|B.EXE|C.EXE|D.EXE|E.EXE|F.EXE","X.EXE >","X.EXE > A.TXT > B.TXT","X.EXE < ../A.TXT","X.EXE > A:B.TXT","X.EXE \"oops","X.EXE & Y.EXE","X.EXE > LONGER123.TXT"};for(unsigned i=0;i<sizeof bad/sizeof *bad;i++)assert(kp_shell_parse(bad[i],&p)==-22);
 char longline[129];memset(longline,'x',128);longline[128]=0;assert(kp_shell_parse(longline,&p)==-22);puts("bounded shell quoting, pipelines and Work redirection parser PASS");}
