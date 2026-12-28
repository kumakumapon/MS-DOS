/* Append-only Work generations. No background writes to the document. */
static unsigned auto_draft,last_second,last_hash,last_size,draft_no,draft_size,draft_crlf;
static char draft_name[12],draft_status[48];
static void draft_path(unsigned id){
 k32_memcpy(draft_name,"KGD0000.TXT",12);
 for(unsigned j=7;j>3;j--){draft_name[j-1]='0'+id%10;id/=10;}
}
static int draft_read(unsigned id){
 draft_path(id);
 unsigned size=0,n=0;
 int h=k32_io_open(draft_name,0,&size);
 if(h<0)return h;
 while(size<=KE_BYTES&&n<size){
  int got=k32_io_read(h,load_buffer+n,size-n>4096?4096:size-n);
  if(got<=0)break;
  n+=got;
 }
 if(k32_io_close(h)<0||n!=size||!kt_valid(load_buffer,n,KT_LINES|KT_CRLF))return -1;
 draft_size=draft_crlf=0;
 for(unsigned i=0;i<n;i++){
  if(load_buffer[i]=='\r')draft_crlf=1;
  else load_buffer[draft_size++]=load_buffer[i];
 }
 draft_no=id;return 0;
}
static void draft_save(int manual){
 int n=ke_serialize(&doc,load_buffer,sizeof load_buffer);
 if(n>=0){
  unsigned hash=content_hash(load_buffer,n);
  if(!manual&&hash==last_hash&&last_size==(unsigned)n)return;
  for(unsigned j=draft_no;j<100;j++){
   draft_path(j);
   unsigned bytes;int h=k32_io_open(draft_name,0,&bytes);
   if(h>=0){if(k32_io_close(h)<0)break;continue;}
   K32Revision none={0};
   if(h!=-2||k32_io_save(draft_name,load_buffer,n,&none)<0)break;
   last_size=n;last_hash=hash;draft_no=j;
   k32_snprintf(draft_status,sizeof draft_status,"Draft %s / Ctrl+Q compares",draft_name);
   notice=draft_status;kg_notify(KG_NOTICE_SAVED);return;
  }
 }
 auto_draft=0;message="Draft failed / document kept";kg_notify(KG_NOTICE_SAVE_FAILED);
}
static void draft_show(int step){
 unsigned char found[100]={0};
 unsigned cursor=0;
 do{
  K32Fs r=k32_fs_request(cursor?K32_FS_NEXT:K32_FS_LIST,"",0);
  r.token=cursor;
  if(k32_fs(&r)<0){mode=0;message="Cannot list Work";return;}
  cursor=r.token;
  if(!cursor||r.entry.attributes&16)continue;
  const char *s=r.entry.name;
  if(k32_len(s)!=11||s[5]<'0'||s[5]>'9'||s[6]<'0'||s[6]>'9')continue;
  unsigned id=(s[5]-'0')*10+s[6]-'0';
  draft_path(id);
  if(!k32_strcmp(s,draft_name))found[id]=1;
 }while(cursor);
 unsigned i=step?draft_no:0;
 for(unsigned j=0;j<100;j++){
  i=(i+(step>0?1:99))%100;
  if(found[i]&&!draft_read(i)){mode=9;return;}
 }
 mode=0;message="No readable draft";
}
static void preview_text(const char *s,unsigned n,unsigned y){
 char line[36];unsigned i=0;
 while(i<n&&i<34&&s[i]!='\n')i++;
 i=kt_floor(s,n,i);for(unsigned j=0;j<i;j++)line[j]=s[j];line[i]=0;
 kg_text(10,y,line,0x133353);
}
static int draft_draw(void){
 KeVersion *v=ke_view(&doc);char label[48];
 unsigned diff=0;
 while(diff<v->n&&diff<draft_size&&v->text[diff]==load_buffer[diff])diff++;
 kg_begin();kg_rect(0,0,kg_width(),kg_height(),0xf2f6fa);
 k32_snprintf(label,sizeof label,"Current %u bytes / offset %u",v->n,diff);
 kg_text(10,8,label,0x196886);preview_text(v->text+diff,v->n-diff,30);
 k32_snprintf(label,sizeof label,"%s / %u bytes",draft_name,draft_size);
 kg_text(10,56,label,0x196886);preview_text(load_buffer+diff,draft_size-diff,78);
 kg_button(910,8,106,50,28,"<");kg_button(911,62,106,50,28,">");
 kg_button(912,116,106,92,28,"Restore");kg_button(913,212,106,96,28,"Save As");
 kg_button(914,8,140,140,28,"Keep current");
 return kg_present();
}
static void draft_event(KgEvent *e){
 unsigned key=e->type==KG_KEY?e->key:0;
 if(key==27||kw_button(914,e))mode=0;
 else if(key==258||kw_button(910,e))draft_show(-1);
 else if(key==259||kw_button(911,e))draft_show(1);
 else if(key==13||kw_button(912,e)||kw_button(913,e)){
  ke_select(&doc,0,ke_view(&doc)->n);
  int r=ke_replace(&doc,load_buffer,draft_size);
  mode=0;
  if(r<0){message="Invalid draft";return;}
  ke_view(&doc)->crlf=draft_crlf;index_lines(1);
  if(kw_button(913,e))save(1);
 }
}
