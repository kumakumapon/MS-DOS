#include <assert.h>
#include <string.h>
#include "sdk/preferences.h"
static unsigned words[13],bytes;
int k32_io_open(const char *name,unsigned variant,unsigned *length){
 assert(!strcmp(name,KG_PREFERENCES_FILE)&&!variant);
 *length=bytes;return 1;
}
int k32_io_close(unsigned fd){assert(fd==1);return 0;}
int k32_io_read(unsigned fd,void *out,unsigned n){
 assert(fd==1&&n==bytes);memcpy(out,words,n);return n;
}
int k32_io_save(const char *name,const void *src,unsigned n,const K32Revision *revision){
 assert(!strcmp(name,KG_PREFERENCES_FILE)&&n<=sizeof words);
 assert(revision->exists&&revision->length==bytes);
 bytes=n;memcpy(words,src,n);return 0;
}
int main(void){
 K32Revision revision;
 KgPreferences p={.taskbar=3};
 words[0]=0x3150464b;
 for(unsigned version=1;version<=3;version++){
  words[1]=version;bytes=version==1?20:version==2?24:48;
  assert(!kg_preferences_load(&p,&revision)&&!p.taskbar);
 }
 for(unsigned n=1;n<=4;n++){
  p.taskbar=n&3;
  assert(!kg_preferences_save(&p,&revision));
  assert(bytes==(p.taskbar?52:48)&&words[1]==(p.taskbar?4:3));
  p.taskbar=8;
  assert(!kg_preferences_load(&p,&revision)&&p.taskbar==(n&3));
 }
 bytes=52;words[1]=4;words[12]=4;
 assert(kg_preferences_load(&p,&revision)<0&&!p.taskbar);
 words[12]=1;bytes=48;
 assert(kg_preferences_load(&p,&revision)<0&&!p.taskbar);
 p.taskbar=4;assert(kg_preferences_save(&p,&revision)<0);
 return 0;
}
