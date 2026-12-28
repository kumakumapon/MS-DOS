#include "../../k38632/sdk/io.h"
#include "../../k38632/sdk/libc.h"
#include "../sdk/text.h"
static unsigned panel,date_day,used;
static char date_file[13],appointment[33];
static K32Revision old_event;
static const char *tip;
static int event_load(unsigned y,unsigned m,unsigned d){
 k32_snprintf(date_file,sizeof date_file,"%u.TXT",y*10000+m*100+d);
 used=0;appointment[0]=0;
 if(k32_io_revision(date_file,0,&old_event)<0||old_event.length>32)return -1;
 if(!old_event.exists)return 0;
 unsigned size;int h=k32_io_open(date_file,0,&size);
 if(h<0)return -1;
 int n=k32_io_read(h,appointment,32);
 if(k32_io_close(h)||n<0||size!=old_event.length||(unsigned)n!=size||!kt_valid(appointment,n,0))return -1;
 used=size;appointment[used]=0;return 0;
}
static void agenda(KgEvent *e,unsigned y,unsigned m){
 unsigned k=e->type==KG_KEY?e->key:0;
 if(k==27||e->type==KG_QUIT||kw_button(703,e)){panel=0;return;}
 if(panel==1){
  if(k>='0'&&k<='9')date_day=(date_day%10)*10+k-'0';
  if(k==8)date_day/=10;
  if((k==13||kw_button(702,e))&&date_day&&date_day<=calendar_days(y,m)){
   if(event_load(y,m,date_day))tip="Unavailable";
   else{panel=2;tip="Enter saves / Esc cancels";}
  }
 }else if(k==13||kw_button(702,e)){
  if(k32_io_save(date_file,appointment,used,&old_event)<0)tip="Save failed / original kept";
  else{kg_notify(KG_NOTICE_SAVED);panel=0;return;}
 }else if(k==8&&used)used=kt_floor(appointment,used,used-1);
 else if(k>=32&&k<127&&used<32)appointment[used++]=k;
 appointment[used]=0;
 char label[32];k32_snprintf(label,sizeof label,"Day %u",date_day);
 kg_begin();kg_rect(0,0,kg_width(),kg_height(),0xeaf0fa);
 kg_text(12,14,tip,0x164466);
 kg_text(12,44,panel==1?label:date_file,0x174361);
 if(panel==2)kg_text(12,70,appointment,0x164466);
 kg_button(702,12,104,120,32,panel==1?"Open":"Save");
 kg_button(703,144,104,100,32,"Cancel");kg_present();
}
