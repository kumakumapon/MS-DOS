#include "registry.h"
#include "registry-data.h"
#include "sdk/text.h"
_Static_assert(sizeof(ShellApp)==68,"KGA1 record");
_Static_assert(ACT_OPEN_WITH>ACT_CALCULATOR+SHELL_APP_LIMIT+512,"external action space");
static ShellApp installed[SHELL_APP_LIMIT];
static unsigned count,packages;
static const ShellApp optional[PKG_COUNT]={
 {ACT_CALCULATOR+PKG_FIRST,1,0,0,"Timer","\x83\x5e\x83\x43\x83\x7d\x81\x5b","KGTIMER.EXE"},
 {ACT_CALCULATOR+PKG_FIRST+1,10,0,0,"Quick Notes","\x83\x4e\x83\x43\x83\x62\x83\x4e\x83\x81\x83\x82","KGNOTES.EXE"}
};
static PackageEntry *external;
static unsigned entries;
unsigned registry_limit(void){return SHELL_APP_LIMIT+entries;}
unsigned package_count(void){return PKG_COUNT+entries;}
void registry_publish(PackageEntry *p,unsigned n){external=p;entries=n;}
PackageEntry *registry_external(unsigned i){return i<entries?external+i:0;}
unsigned package_flags(const Scene *s,unsigned i){
 if(i<PKG_COUNT)return s->package[i];
 PackageEntry *p=registry_external(i-PKG_COUNT);
 return p?p->status.exists:0;
}
const ShellApp *registry_package(unsigned i){
 if(i<PKG_COUNT)return optional+i;
 PackageEntry *p=registry_external(i-PKG_COUNT);
 return p?&p->app:0;
}
/* Six base-36 digits fit losslessly in a 32-bit history item. */
void registry_describe(PackageEntry *p,unsigned i){
 unsigned action=ACT_CALCULATOR+SHELL_APP_LIMIT+i;
 ShellApp *a=&p->app;
 *a=(ShellApp){.action=action,.reserved=action>>8,.icon=p->meta.icon};
 unsigned key=0;
 for(unsigned j=0;j<8;j++){
  unsigned char c=p->status.name[j];a->command[j]=c;
  if(j>=2)key=key*36+(c<='9'?c-'0':c-'A'+10);
 }
 p->key=key+SHELL_APP_LIMIT;
 for(unsigned j=0;j<4;j++)a->command[8+j]=".EXE"[j];
 const char *label=p->meta.title[0]?p->meta.title:p->status.name;
 for(unsigned j=0;j<19&&label[j];j++)a->name[j]=a->japanese[j]=label[j];
 char type=p->meta.extension[0];
 a->types=type=='T'?1:type=='B'?2:type=='C'?4:0;
}
unsigned registry_key(unsigned i){
 PackageEntry *p=registry_external(i-SHELL_APP_LIMIT);
 return p?p->key:i;
}
unsigned registry_find(unsigned key){
 if(key<SHELL_APP_LIMIT)return key;
 for(unsigned i=0;i<entries;i++)if(external[i].key==key)return SHELL_APP_LIMIT+i;
 return ~0u;
}
int registry_available(unsigned index){
 const ShellApp *candidate=registry_package(index);
 if(!candidate||(index<PKG_COUNT&&registry_count()>PKG_FIRST+index))return 0;
 const char *name=candidate->command;
 for(unsigned i=0;i<registry_count();i++){
  const char *cmd=registry_at(i)->command;
  unsigned j=0;while(name[j]&&name[j]==cmd[j])j++;
  if(!name[j]&&!cmd[j])return 0;
 }
 return 1;
}
void registry_packages(unsigned mask){packages=mask;}
const ShellApp *registry_nth(unsigned index){
 for(unsigned i=0;i<registry_limit();i++){
  const ShellApp *app=registry_at(i);
  if(app&&!index--)return app;
 }
 return 0;
}
unsigned registry_count(void){return count?count:sizeof defaults/sizeof *defaults;}
const ShellApp *registry_at(unsigned i){
 if(i<registry_count())return (count?installed:defaults)+i;
 if(i>=SHELL_APP_LIMIT){
  PackageEntry *p=registry_external(i-SHELL_APP_LIMIT);
  return p&&(p->status.exists&1)?&p->app:0;
 }
 if(i>=PKG_FIRST&&i<SHELL_APP_LIMIT&&(packages&(1u<<(i-PKG_FIRST))))return registry_package(i-PKG_FIRST);
 return 0;
}
const ShellApp *shell_app(int action){return registry_at((unsigned)action-ACT_CALCULATOR);}
const ShellApp *registry_handler(unsigned bitmap,unsigned index){
 if(bitmap>2)return 0;
 for(unsigned i=0;i<registry_limit();i++){
  const ShellApp *app=registry_at(i);
  if(app&&(app->types&(1u<<bitmap))&&!index--)return app;
 }
 return 0;
}
static int valid(const ShellApp *app,unsigned i){
 if(app->action!=i||app->icon>=11||app->reserved||app->types>3||
    kt_cstr(app->japanese,sizeof app->japanese)<1)return 0;
 int n=kt_cstr(app->name,sizeof app->name);
 if(n<1)return 0;
 for(int j=0;j<n;j++)if((unsigned char)app->name[j]>126)return 0;
 const char *cmd=app->command;
 n=kt_cstr(cmd,sizeof app->command);
 if(n==15&&!app->types){
  for(int j=0;j<n;j++)if(cmd[j]!="KGEDIT.EXE memo"[j])return 0;
  return 1;
 }
 if(n<5||n>12||cmd[n-4]!='.'||cmd[n-3]!='E'||cmd[n-2]!='X'||cmd[n-1]!='E')return 0;
 for(int j=0;j<n-4;j++){
  char c=cmd[j];
  if(!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='_'&&c!='-')return 0;
 }
 return 1;
}
/* Startup only. A malformed file never publishes a partial catalog. */
int registry_install(const unsigned char *data,unsigned size){
 count=packages=0;
 if(!data||size>REGISTRY_MAX||size<8+11*sizeof(ShellApp)||(size-8)%sizeof(ShellApp))return -22;
 unsigned hash=2166136261u;
 for(unsigned j=0;j<size-4;j++)hash=(hash^data[j])*16777619u;
 for(unsigned j=0;j<4;j++)
  if(data[j]!="KGA1"[j]||data[size-4+j]!=(unsigned char)(hash>>(8*j)))return -22;
 unsigned types=0,n=(size-8)/sizeof(ShellApp);
 for(unsigned i=0;i<n;i++){
  ShellApp *app=installed+i;
  for(unsigned j=0;j<sizeof *app;j++)((unsigned char *)app)[j]=data[4+i*sizeof *app+j];
  if(!valid(app,i))return -22;
  app->action+=ACT_CALCULATOR;
  types|=app->types;
 }
 if(types!=3)return -22;
 count=n;return 0;
}
#ifdef KG_DESKTOP
#include "../k38632/sdk/k32x.h"
void registry_load(void){
 int h=k32_call(19,0,0);
 if(h<0)return;
 static unsigned char data[REGISTRY_MAX+1];
 int n=k32_read(h,data,sizeof data);
 k32_close(h);
 if(n>0)registry_install(data,n);
}
#endif
