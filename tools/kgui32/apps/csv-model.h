/* Shift-JIS CSV. Offsets refer to the caller's decoded, NUL-terminated
 * buffer, never to the original file. First row supplies column names. */
#ifndef KG_CSV_MODEL_H
#define KG_CSV_MODEL_H
#include "../sdk/text.h"
enum { CSV_BYTES=65535, CSV_ROWS=512, CSV_COLS=16 };
typedef struct {
 char *data;
 unsigned rows,cols,count;
 unsigned short at[CSV_ROWS][CSV_COLS],order[CSV_ROWS];
 unsigned char width[CSV_ROWS];
} Csv;
static const char *csv_field(const Csv *m,unsigned row,unsigned col){
 return row<m->rows&&col<m->width[row]?m->data+m->at[row][col]:"";
}
static int csv_parse(Csv *m,char *s,unsigned bytes){
 m->data=s;m->rows=m->cols=m->count=0;
 if(!bytes||bytes>CSV_BYTES)return -1;
 unsigned i=0,out=0;
 while(i<bytes){
  if(m->rows==CSV_ROWS)return -1;
  unsigned col=0;
  for(;;){
   if(col==CSV_COLS)return -1;
   m->at[m->rows][col++]=out;
   int quoted=i<bytes&&s[i]=='"';
   if(quoted)i++;
   while(i<bytes){
    char c=s[i];
    if(c=='"'){
     if(!quoted)return -1;
     if(++i==bytes||s[i]!='"'){quoted=0;break;}
    }else if(c==','&&!quoted)break;
    else if(c=='\n'||c=='\r'){
     if(!quoted)break;
     if(c=='\r'&&i+1<bytes&&s[i+1]=='\n')i++;
     i++;s[out++]=' ';continue;
    }
    unsigned k=kt_unit(s+i,bytes-i);
    if(!k)return -1;
    while(k--)s[out++]=s[i++];
   }
   if(quoted)return -1;
   char sep=i<bytes?s[i++]:'\n';
   if(sep=='\r'&&i<bytes&&s[i]=='\n')i++;
   s[out++]=0;
   if(sep=='\n'||sep=='\r')break;
   if(sep!=',')return -1;
  }
  if(col>m->cols)m->cols=col;
  m->width[m->rows++]=col;
 }
 return 0;
}
static int csv_contains(const char *s,const char *q){
 if(!*q)return 1;
 while(*s){
  unsigned n=0;while(q[n]&&q[n]==s[n])n++;
  if(!q[n])return 1;
  s+=kt_unit(s,2);
 }
 return 0;
}
static int csv_compare(const char *a,const char *b){
 while(*a&&*a==*b){a++;b++;}
 return (unsigned char)*a-(unsigned char)*b;
}
static void csv_select(Csv *m,const char *q,unsigned column,int sort){
 m->count=0;
 for(unsigned r=1;r<m->rows;r++){
  unsigned c=0;
  while(c<m->width[r]&&!csv_contains(csv_field(m,r,c),q))c++;
  if(c==m->width[r])continue;
  unsigned i=m->count++;
  while(i&&sort&&sort*csv_compare(csv_field(m,r,column),csv_field(m,m->order[i-1],column))<0){
   m->order[i]=m->order[i-1];i--;
  }
  m->order[i]=r;
 }
}
/* Exact integer expressions. No names, scripts or external references. */
static int csv_value(const char *s,int *result){
 int expr=*s=='=',v=0;
 if(expr)s++;
 int sign=*s=='-'?-1:1;
 if(*s=='-')s++;
 for(;;){
  if(*s<'0'||*s>'9')return -1;
  int term=0;
  while(*s>='0'&&*s<='9'){
   if(term>999999)return -1;
   term=term*10+*s++-'0';
  }
  v+=sign*term;
  if(v>9999999||v< -9999999)return -1;
  if(!*s){*result=v;return 0;}
  if(!expr||(*s!='+'&&*s!='-'))return -1;
  sign=*s++=='+'?1:-1;
 }
}
/* Serialize in original row order even when the view is sorted/filtered. */
static int csv_write(const Csv *m,char *out,unsigned row,unsigned col,const char *replacement){
 unsigned n=0;
 #define EMIT(c) do {if(n>=CSV_BYTES)return -1;out[n++]=(c);}while(0)
 for(unsigned r=0;r<m->rows;r++){
  if(r){EMIT('\r');EMIT('\n');}
  for(unsigned c=0;c<m->width[r]||(r==row&&c<=col);c++){
   if(c)EMIT(',');
   const char *s=r==row&&c==col?replacement:csv_field(m,r,c);
   int quote=0;
   for(const char *p=s;*p;p++)if(*p=='"'||*p==','||*p=='\n'||*p=='\r')quote=1;
   if(quote)EMIT('"');
   while(*s){if(*s=='"')EMIT('"');EMIT(*s++);}
   if(quote)EMIT('"');
  }
 }
 #undef EMIT
 return (int)n;
}
#endif
