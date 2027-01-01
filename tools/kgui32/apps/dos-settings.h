#ifndef KG_DOS_SETTINGS_H
#define KG_DOS_SETTINGS_H
#include "../../k386/profile.h"
enum {DOS_LIMIT=1023,DOS_NAMES=96};
typedef struct {char names[DOS_NAMES][13];unsigned count;} DosList;
static int dos_name(const char *s){
 unsigned n=0;while(s[n]&&s[n]!='.')n++;
 if(!n||n>8||s[n]!='.')return 0;
 s+=n+1;
 return ((s[0]=='E'&&s[1]=='X'&&s[2]=='E')||(s[0]=='C'&&s[1]=='O'&&s[2]=='M'))&&!s[3];
}
static void dos_add(DosList *list,const char *name){
 for(unsigned i=0;i<list->count;i++){
  unsigned n=0;while(name[n]&&list->names[i][n]==name[n])n++;
  if(!name[n]&&!list->names[i][n])return;
 }
 if(list->count<DOS_NAMES){
  char *target=list->names[list->count++];
  while((*target++=*name++)){}
 }
}
/* Index valid lines, or copy all but the selected program's valid lines.
 * Preserve unrelated bytes, including the original line endings. */
static int dos_records(const unsigned char *data,unsigned size,DosList *list,
                       unsigned char *out,const char *name,K386Profile value){
 unsigned used=0;
 if(size>DOS_LIMIT)return -27;
 if(list)list->count=0;
 for(unsigned at=0;at<size;){
  unsigned start=at;
  while(at<size&&data[at]!='\n'&&data[at]!='\r')at++;
  unsigned len=at-start;
  if(at<size&&data[at++]=='\r'&&at<size&&data[at]=='\n')at++;
  if(list){
   char key[13];unsigned n=0;
   while(n<len&&n<12&&data[start+n]>32&&data[start+n]<127){
    unsigned c=data[start+n];key[n++]=c>='a'&&c<='z'?c-32:c;
   }
   key[n]=0;
   if(dos_name(key)&&profile_read(data+start,len,key).active)dos_add(list,key);
  }else if(!profile_read(data+start,len,name).active){
   while(start<at)out[used++]=data[start++];
  }
 }
 if(list||!value.active)return (int)used;
 unsigned n=0;while(name[n])n++;
 unsigned newline=used&&out[used-1]!='\r'&&out[used-1]!='\n';
 if(used+2*newline+n+8>DOS_LIMIT)return -27;
 if(newline){out[used++]='\r';out[used++]='\n';}
 while(*name)out[used++]=*name++;
 out[used++]=' ';out[used++]='0'+value.priority;
 out[used++]=' ';out[used++]='0'+value.mib;
 out[used++]=' ';out[used++]='0'+value.mode;
 out[used++]='\r';out[used++]='\n';
 return (int)used;
}
#endif
