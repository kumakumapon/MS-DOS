/* Sample external KGP. Only the read path is used; no save operation. */
#include "../sdk/kgui.h"
#include "../../k38632/sdk/fs.h"
#include "../../k38632/sdk/libc.h"
#include "csv-model.h"
static Csv table;
static char data[CSV_BYTES+1],query[32];
static unsigned selected,column;
static int sort;
static const char *message;
static const char *cell(void){
 return table.count?csv_field(&table,table.order[selected],column):"";
}
static int load(const char *path,unsigned volume){
 unsigned size,at=0;
 int h=k32_fs_read(path,volume,&size);
 if(h<0)return -1;
 while(size<=CSV_BYTES&&at<size){
  unsigned n=size-at;
  int got=k32_io_read(h,data+at,n>4096?4096:n);
  if(got<=0)break;
  at+=got;
 }
 if(k32_io_close(h)||at!=size||csv_parse(&table,data,size))return -1;
 kg_note_document(path,volume,2);return 0;
}
static unsigned page_rows(void){
 unsigned h=kg_height();
 if(h<122)return 1;
 unsigned n=(h-94)/27;
 return n>5?5:n;
}
static void paint(void){
 unsigned w=kg_width(),h=kg_height(),step=(w-12)/3,b=(w-12)/6;
 unsigned rows=page_rows(),left=column/3*3,top=selected/rows*rows;
 char label[48];
 kg_begin();kg_rect(0,0,w,h,0xf2f6fa);
 if(message)kg_text(8,7,message,0x154665);
 else{
  k32_snprintf(label,sizeof label,"%u/%u  Find: %s",table.count?selected+1:0,table.count,query);
  kg_text(8,7,label,0x154665);
 }
 for(unsigned c=0;c<3&&left+c<table.cols;c++){
  for(unsigned r=0;r<=rows;r++){
   if(r&&top+r>table.count)break;
   const char *s=csv_field(&table,r?table.order[top+r-1]:0,left+c);
   unsigned len=k32_len(s),n=kt_floor(s,len,(step-16)/8);
   k32_memcpy(label,s,n);label[n]=0;
   int active=column==left+c&&(!r||selected==top+r-1);
   kg_button_color(100+r*3+c,6+c*step,30+r*27,step-2,26,label[0]?label:"-",
    active?0x176c8c:!r?0x415971:0x536f83);
  }
 }
 static const char *const controls[]={"<",">","Up","Down","Sort","Copy"};
 for(unsigned j=0;j<6;j++)kg_button(j+1,6+b*j,h-35,b-2,30,controls[j]);
 if(h>250)kg_text(9,200,query[0]?"Esc clears filter":"Type to filter / tap header to sort",0x334960);
 kg_present();
}
static void filter(void){selected=0;csv_select(&table,query,column,sort);}
int main(int argc,char **argv){
 if(kg_open("CSV Viewer",450,260)<0)return 1;
 int v=argc==3?kg_recent_volume(argv[1]):-1;
 if(argc==1){
  static const char sample[]="Name,Group,Count\nTaro,East,2\nAki,West,3\nMiki,East,1";
  k32_memcpy(data,sample,sizeof sample);csv_parse(&table,data,sizeof sample-1);
  message="Sample / open a CSV in Files";
 }else if(v<0||load(argv[2],v)){
  table.rows=table.cols=0;message="Invalid or large CSV / read error";
 }
 filter();paint();
 for(;;){
  KgEvent e;int result=kg_poll(&e);if(result<0)return 2;
  if(!result){k32_wait(K32_WAIT_TIME,50);continue;}
  unsigned key=e.type==KG_KEY?e.key:0;
  unsigned id=e.type==KG_MOUSE&&(e.key&1)?e.control:key==258?1:key==259?2:key==256?3:key==257?4:key==13?5:key==3?6:0;
  if(e.type==KG_QUIT||(key==27&&!query[0]))break;
  if(!table.cols){paint();continue;}
  if(key||id)message=0;
  unsigned n=k32_len(query);
  if(id>=100&&id<118){
   unsigned c=column/3*3+(id-100)%3,r=(id-100)/3;
   if(c<table.cols){
    if(c!=column)sort=0;
    column=c;
    if(!r)id=5;
    else{unsigned next=selected/page_rows()*page_rows()+r-1;if(next<table.count)selected=next;}
   }
  }
  if(id==1||id==2){column=(column+table.cols+(id==1?-1:1))%table.cols;sort=0;}
  else if(id==3&&selected)selected--;
  else if(id==4&&selected+1<table.count)selected++;
  else if(id==5){sort=sort==1?-1:1;filter();message=sort==1?"Sorted A-Z":"Sorted Z-A";}
  else if(id==6&&table.count){
   int ok=kg_clip_set(cell(),k32_len(cell()))>=0;
   message=ok?"Cell copied":"Cannot copy cell";
   kg_notify(ok?KG_NOTICE_COPIED:KG_NOTICE_COPY_FAILED);
  }else if(key==27||(key==8&&n)){query[key==27?0:n-1]=0;filter();}
  else if(key>=32&&key<127&&n+1<sizeof query){query[n]=key;query[n+1]=0;filter();}
  paint();
 }
 return kg_close()?3:0;
}
