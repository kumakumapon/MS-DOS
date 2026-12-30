/* Exercise broker authorization and transaction policy with a monitor stub.
 * Real CPU, XMS and FAT coverage belongs to the WebNP2 browser suite. */
#include <assert.h>
#include <string.h>
#include "gui.h"
#include "../window/k386_client.h"
u8 loader_buffer[4096];
unsigned owned[4],manager=1,session_focus;u32 owned_generation[4];
static GuiSessionCommand request;static GuiSessionView snapshot;
static GuiTaskSnapshot task;
static GuiProcessSnapshot process;
static GuiTerminalView terminal_request,terminal_result;static unsigned terminal_test,bad_chunk;
static unsigned states[4],generation[4],kinds[4],last_command,last_key,calls,fail;
static unsigned capacity=2;
static char launched[128],programs[4][16],commands[4][128];
static unsigned process_pumps;
void kg_process_tick(void){process_pumps++;}
int kg_clients_command(unsigned id,char *path,unsigned write){assert(id<capacity);if(write){assert(strlen(path)<128);strcpy(commands[id],path);}else{strcpy(path,commands[id]);if(!path[0])return -22;}return 0;}
static int can_grow;
int kg_clients_grow(void){if(!can_grow)return -16;assert(capacity<4);return ++capacity;}
int kg_clients_capacity(unsigned op,unsigned keep){
 assert(op==3&&keep+1==capacity&&!states[keep]&&!owned[keep]);
 capacity=keep;return keep;
}

unsigned k386_capacity(void){return capacity;}
extern int gui_session(u32,unsigned),gui_snapshot(u32,unsigned),gui_open_document(unsigned,u32,unsigned,const char *);
int gui_copy(u32 p,void *v,unsigned n,int write){
 if(p==99)return -14;
 if(p==97){
  if(write){assert(n==sizeof process);memcpy(&process,v,n);}
  else{assert(n==8);memcpy(v,&process,n);}
  return 0;
 }
 if(p==98){
  if(write){assert(n==sizeof task||n==GUI_VIEW_PREFIX);memcpy(&task,v,n);}
  else {assert(n==16);memcpy(v,&task,n);}
  return 0;
 }
 if(terminal_test){if(!write){assert(n==16);memcpy(v,&terminal_request,n);}else{assert(p>=1&&p-1+n<=sizeof terminal_result);memcpy((char *)&terminal_result+p-1,v,n);}return 0;}
 if(write){assert(n==sizeof snapshot);memcpy(&snapshot,v,n);}
 else if(n==16){u32 h[4]={1,sizeof snapshot,request.slot,0};memcpy(v,h,n);}
 else {assert(n==sizeof request);memcpy(v,&request,n);}return 0;
}
int gui_output_range(u32 p,unsigned n){return p!=201&&n==sizeof(GuiTerminalView);}
int k386_video(unsigned a,unsigned b,unsigned c,unsigned d,KvRead *e){(void)a;(void)b;(void)c;(void)d;(void)e;return 50;}
int k386_text(unsigned id,unsigned first,unsigned count,K386TextChunk *t){
 memset(t,0,sizeof *t);t->flags=bad_chunk;t->state=states[id];for(unsigned i=0;i<count*80;i++){t->codes[i]='A'+id;t->attributes[i]=0xe1;}assert(first<25);return 0;
}
int k386_usage(unsigned id,K386Usage *u){memset(u,0,sizeof *u);u->generation=generation[id];u->cpu_ticks=307200;u->memory_kb=716;strcpy(u->program,programs[id]);return 1;}
unsigned k386_word(unsigned id,unsigned o){return o?0:states[id];}
unsigned k386_kind(unsigned id){return kinds[id];}
unsigned k386_counter(unsigned id){return id+42;}
void k386_screen(unsigned id,char *s){memset(s,'A'+id,2000);}
int k386_command(unsigned c,unsigned id,unsigned k,const char *p){
 calls++;last_command=c;last_key=k;if(fail)return fail;
 if(c==K386_CREATE){assert(p);strcpy(launched,p);unsigned n=0;while(n<15&&p[n]&&p[n]!=' '){programs[id][n]=p[n];n++;}programs[id][n]=0;generation[id]++;states[id]=1;}
 if(c==K386_END)states[id]=0;
 if(c==K386_STOP)states[id]=3;
 if(c==K386_RESUME)states[id]=1;
 return 0;
}
static int op(unsigned n){request.operation=n;return gui_session(1,sizeof request);}
int main(void){
 request=(GuiSessionCommand){.version=1,.size=sizeof request,.operation=GS_CREATE};strcpy(request.path,"COUNT32.EXE 1");
 assert(gui_session(99,sizeof request)==-14);assert(gui_session(1,sizeof request-1)==-22);
 request.slot=2;assert(op(GS_CREATE)==-22);request.slot=0;
 assert(op(7)==-22&&calls==0);
 request.version=2;assert(op(GS_CREATE)==-22);request.version=1;
 manager=0;assert(op(GS_CREATE)==-38);manager=1;
 states[0]=1;assert(op(GS_CREATE)==-16&&calls==0);
 request.generation=1;assert(op(GS_END)==-116&&calls==0);
 request.generation=0;assert(op(GS_END)==-1&&calls==0);
 states[0]=4;assert(op(GS_CREATE)==-1);states[0]=0;
 request.path[0]=0;assert(op(GS_CREATE)==-22);memset(request.path,'X',128);assert(op(GS_CREATE)==-22);
 strcpy(request.path,"COUNT32.EXE 1");fail=2;assert(op(GS_CREATE)==-2&&!owned[0]);fail=0;
 assert(op(GS_CREATE)==0&&owned[0]&&owned_generation[0]==1);request.generation=1;
 task.session=(GuiSessionView){.version=3,.size=sizeof task};
 assert(!gui_snapshot(98,sizeof task)&&task.session.generation==1&&task.session.owned);
 process.process.generation=1;assert(!gui_snapshot(97,sizeof process)&&process.process.generation==1);
 process.process.generation=2;assert(gui_snapshot(97,sizeof process)==-116);
 process.process.slot=100;assert(gui_snapshot(97,sizeof process)==-22);
 assert(task.memory_kb==716&&task.session.cpu_ticks==307200);
 kinds[0]=1;task.session.version=4;task.session.screen[0]='Z';
 assert(gui_snapshot(98,sizeof task)==717&&task.session.screen[0]=='Z');
 task.session.generation=0;
 assert(!gui_snapshot(98,sizeof task)&&task.session.screen[0]=='A');
 kinds[0]=0;
 task.session.version=1;assert(gui_snapshot(98,sizeof task)==-22);
 request.key=1;assert(op(GS_FOCUS)==0&&session_focus==1);
 assert(op(GS_PAUSE)==0&&states[0]==3);assert(op(GS_RESUME)==0&&states[0]==1);
 request.key=65535;assert(op(GS_PRIORITY)==0&&last_command==K386_PRIORITY&&last_key==65535);
 request.key=3;assert(op(GS_PRIORITY)==-22);request.key=0;
 request.key=256;assert(op(GS_KEY)==-22);kinds[0]=1;assert(op(GS_KEY)==0&&last_key==0x3a00);
 request.key=3;assert(op(GS_KEY)==0&&last_command==K386_INTERRUPT);
 strcpy(programs[0],"KSH32.EXE");assert(op(GS_KEY)==0&&last_command==K386_KEY&&last_key==3);strcpy(programs[0],"COUNT32.EXE");assert(process_pumps>0);
 unsigned count=calls;request.generation=0;assert(op(GS_END)==-116&&calls==count);request.generation=1;
 assert(op(GS_RESTART)==-16);assert(op(GS_END)==0);assert(op(GS_RESTART)==0&&!strcmp(launched,"COUNT32.EXE 1"));
 assert(generation[0]==2&&owned_generation[0]==2);
 request.generation=1;assert(op(GS_KEY)==-116);request.generation=2;
 assert(gui_snapshot(1,sizeof snapshot)==0&&snapshot.owned&&snapshot.generation==2&&snapshot.counter==42&&snapshot.screen[1999]=='A');
 generation[0]=3;assert(op(GS_END)==-116&&!owned[0]);request.generation=3;
 assert(op(GS_PAUSE)==-1);assert(gui_snapshot(1,sizeof snapshot)==0&&!snapshot.owned);
 request.key=2;assert(op(GS_FOCUS)==0&&session_focus==~0u);
 request.key=0;assert(op(GS_FOCUS)==0&&!session_focus);
 owned[0]=1;owned_generation[0]=generation[0]=9;states[0]=1;owned[1]=0;generation[1]=4;states[1]=2;
 count=calls;assert(gui_open_document(0,9,1,"NOTE.TXT")==-16&&calls==count&&states[1]==2);
 can_grow=1;fail=8;
 for(unsigned i=0;i<64;i++){
  assert(gui_open_document(0,9,1,"NOTE.TXT")==-8&&capacity==2);
  assert(owned[0]&&owned_generation[0]==9&&states[1]==2);
 }
 can_grow=fail=0;count=calls;
 states[1]=3;assert(gui_open_document(0,9,1,"NOTE.TXT")==-16&&calls==count);
 states[1]=4;assert(gui_open_document(0,9,1,"NOTE.TXT")==-16&&calls==count);
 states[1]=0;assert(gui_open_document(0,8,1,"NOTE.TXT")==-116&&calls==count);
 assert(gui_open_document(0,9,2,"NOTE.TXT")==-22&&calls==count);
 assert(gui_open_document(0,9,1,"../NOTE.TXT")==-22&&calls==count);
 assert(!gui_open_document(0,9,1,"note.txt")&&!strcmp(launched,"KGEDIT.EXE work NOTE.TXT")&&owned[1]&&owned_generation[1]==5);
 assert(states[0]==1&&generation[0]==9);states[1]=0;
 assert(!gui_open_document(0,9,0,"A.TXT")&&!strcmp(launched,"KGEDIT.EXE root A.TXT"));
 owned[0]=0;count=calls;assert(gui_open_document(0,9,1,"NOTE.TXT")==-116&&calls==count);
 terminal_test=1;terminal_request=(GuiTerminalView){.version=2,.size=sizeof terminal_request,.slot=0,.generation=9};
 owned[0]=1;kinds[0]=0;states[0]=2;assert(!gui_snapshot(1,sizeof terminal_request));assert(terminal_result.version==2&&terminal_result.codes[1999]=='A'&&terminal_result.attributes[1999]==0xe1);
 terminal_request.generation=8;assert(gui_snapshot(1,sizeof terminal_request)==-116);terminal_request.generation=9;
 owned[0]=0;assert(gui_snapshot(1,sizeof terminal_request)==-1);owned[0]=1;kinds[0]=1;assert(gui_snapshot(1,sizeof terminal_request)==-38);kinds[0]=0;
 assert(gui_snapshot(201,sizeof terminal_request)==-14);bad_chunk=1;assert(gui_snapshot(1,sizeof terminal_request)==-116);bad_chunk=0;
 terminal_request.version=3;assert(gui_snapshot(1,sizeof terminal_request)==-22);terminal_request.version=2;terminal_request.slot=2;assert(gui_snapshot(1,sizeof terminal_request)==-22);terminal_request.slot=0;
 capacity=4;terminal_test=0;memset(states,0,sizeof states);memset(owned,0,sizeof owned);
 request=(GuiSessionCommand){.version=1,.size=sizeof request,.slot=3,.operation=GS_CREATE};strcpy(request.path,"COUNT32.EXE 4");
 assert(!op(GS_CREATE)&&owned[3]&&owned_generation[3]==1);request.generation=1;request.key=1;
 assert(!op(GS_FOCUS)&&session_focus==4);request.key=2;assert(!op(GS_FOCUS)&&session_focus==~0u);
 request.key=0;assert(!op(GS_PAUSE)&&states[3]==3);request.generation=0;count=calls;assert(op(GS_END)==-116&&calls==count&&states[3]==3);
 request.generation=1;assert(!op(GS_END));assert(!op(GS_RESTART)&&generation[3]==2);request.generation=1;assert(op(GS_KEY)==-116);
 owned[0]=1;owned_generation[0]=generation[0]=99;states[0]=states[1]=states[2]=1;owned[1]=owned[2]=0;
 count=calls;assert(gui_open_document(0,99,1,"A.TXT")==-16&&calls==count);states[3]=0;
 assert(!gui_open_document(0,99,1,"A.TXT")&&owned[3]&&generation[3]==3&&states[1]==1&&states[2]==1&&!owned[1]&&!owned[2]);
 /* Recovery does not accept a replacement executable or restart a peer. */
 request.generation=3;strcpy(request.path,"OTHER.EXE");
 count=calls;assert(op(GS_RECOVER)==-16&&calls==count);
 states[3]=0;assert(op(GS_RECOVER)==-22&&calls==count);
 states[3]=4;request.generation=2;assert(op(GS_RECOVER)==-116&&calls==count);
 request.generation=3;owned[3]=0;assert(op(GS_RECOVER)==-1&&calls==count);owned[3]=1;
 fail=8;assert(op(GS_RECOVER)==-8&&owned_generation[3]==3&&states[3]==4);
 fail=0;assert(!strcmp(commands[3],"KGEDIT.EXE work A.TXT"));
 assert(!op(GS_RECOVER)&&!strcmp(launched,"KGEDIT.EXE")&&owned_generation[3]==4);
 count=calls;assert(op(GS_RECOVER)==-116&&calls==count);
 request.generation=4;states[3]=4;assert(!op(GS_RESTART)&&!strcmp(launched,"KGEDIT.EXE"));
 request.generation=5;states[3]=4;commands[3][0]=0;count=calls;
 assert(op(GS_RECOVER)==-22&&calls==count);
 strcpy(commands[3],"  \"B:\\WORK DIR\\LONGPATH.EXE\" bad arguments");
 assert(!op(GS_RECOVER)&&!strcmp(launched,"  \"B:\\WORK DIR\\LONGPATH.EXE\""));
 assert(owned_generation[3]==6&&states[0]==1&&owned[0]&&generation[0]==99);
 assert(states[1]==1&&states[2]==1&&!owned[1]&&!owned[2]);
 request.slot=4;assert(op(GS_CREATE)==-22);
 terminal_test=1;terminal_request.slot=0;manager=0;assert(gui_snapshot(1,sizeof terminal_request)==-38);
 return 0;
}
