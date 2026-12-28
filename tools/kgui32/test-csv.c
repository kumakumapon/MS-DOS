#include <assert.h>
#include <string.h>
#include "apps/csv-model.h"
int main(void){
 Csv m;
 char data[]="A,B,C\r\nZulu,\"a,b\",\"\"\"Q\"\"\"\r\nAlpha,\x93\xfa\x96\x7b,\r\nBeta,\"multi\nline\",1";
 assert(!csv_parse(&m,data,sizeof data-1)&&m.rows==4&&m.cols==3);
 assert(!strcmp(csv_field(&m,1,1),"a,b")&&!strcmp(csv_field(&m,1,2),"\"Q\""));
 assert(!strcmp(csv_field(&m,2,1),"\x93\xfa\x96\x7b")&&!strcmp(csv_field(&m,2,2),""));
 assert(!strcmp(csv_field(&m,3,1),"multi line"));
 csv_select(&m,"",0,1);assert(m.count==3&&m.order[0]==2&&m.order[2]==1);
 csv_select(&m,"",0,-1);assert(m.order[0]==1&&m.order[2]==2);
 csv_select(&m,"line",0,0);assert(m.count==1&&m.order[0]==3);
 int x;
 assert(!csv_value("=15-7+2",&x)&&x==10);
 assert(csv_value("=1+",&x)&&csv_value("=9999999+1",&x));
 char output[CSV_BYTES+1];
 int bytes=csv_write(&m,output,1,2,"A,\"B");
 assert(bytes>0&&!csv_parse(&m,output,bytes));
 assert(!strcmp(csv_field(&m,1,2),"A,\"B")&&!strcmp(csv_field(&m,2,0),"Alpha"));
 char bad[]="\"invalid",trail[]="a,\x81",broken[]="\"a\"b",too_wide[]=",,,,,,,,,,,,,,,,";
 assert(csv_parse(&m,bad,strlen(bad))&&csv_parse(&m,trail,strlen(trail)));
 assert(csv_parse(&m,broken,strlen(broken))&&csv_parse(&m,too_wide,strlen(too_wide)));
 return 0;
}
