/* Independent root/Work browser using desktop document associations. */
#include "../sdk/kgui.h"
#include "../sdk/widgets.h"
#include "../sdk/text.h"
#include "files-manager.h"
#include "ui-files.h"
#define ENTRIES 192
#define TEXT_BYTES (128*1024)
#define LINES TEXT_BYTES /* even a file consisting entirely of newlines */
/* First 64 bytes are sampled from this slot's private RW mapping. */
typedef struct {u32 magic,version,frames,events,focus,selected,entries,matches,top,mode,bytes,hash,heartbeat,error,name_hash,records;} FilesStats;
#include "../sdk/menu.h"
static const KmItem app_menu[]={
 {"Preview / back",KG_MOUSE,1,100},
 {"Refresh / back",KG_MOUSE,1,101},
 {"Root / Work",KG_KEY,23,0},
 {"Open app",KG_KEY,15,0},
 {"Page up",KG_KEY,16643,0},
 {"Page down",KG_KEY,16644,0},
 {"Close",KG_MOUSE,1,103},
 {"Manage Work",KG_MOUSE,1,106},
};
volatile FilesStats files_stats __attribute__((section(".data.gui_stats")))={.magic=0x3246474b,.version=2};
static K32DirEntry entries[ENTRIES],entry;
static unsigned matches[ENTRIES],count,cursor,loading,holding,mode,bytes,line_count,offsets[LINES],preview_top;
static unsigned char *contents;
static unsigned work,work_stage,managing,details;static K32WorkInfo destination;
static KwInput filter;
enum {FILTER=98,LIST=99};
static KwPanel controls;
static KwList list;static KwScroll scroll;
static const char *message;static char filename[13];
static unsigned list_y(void){return kg_large_text()?68:52;}
static unsigned hash(const void *p,unsigned n){const unsigned char *b=p;unsigned h=2166136261u;while(n--)h=(h^*b++)*16777619;return h;}
static unsigned upper(unsigned c){return c>='a'&&c<='z'?c-32:c;}
static int contains(const char *s,const char *part){
 if(!*part)return 1;
 for(;*s;s++){unsigned i=0;while(part[i]&&s[i]&&upper(s[i])==upper(part[i]))i++;if(!part[i])return 1;}return 0;
}
static void rebuild(void){
 list.count=0;for(unsigned i=0;i<count;i++)if(contains(entries[i].name,filter.text))matches[list.count++]=i;
 kw_reveal(&list);
}
static void close_cursor(void){if(cursor)k32_dir_close(cursor);cursor=loading=0;}
static void refresh(void){close_cursor();files_stats.error=0;count=work_stage=0;list.selected=list.top=0;loading=1;rebuild();}
static int enumerate(void){
 if(!loading||(holding&&count))return 0;
 for(unsigned i=0;i<4;i++){
  K32Work first=k32_work_name(K32_WORK_FIRST,"");if(work_stage)first.flags=work_stage==1?K32_WORK_BMP:K32_WORK_CSV;first.data=(unsigned)&entry;first.bytes=sizeof entry;
  int e=cursor?k32_dir_next(cursor,&entry):work?k32_work(&first):k32_dir_first(&entry);
  if(e<0){files_stats.error=-e;message=work?"Cannot read Work":"Cannot read A: root";close_cursor();break;}
  cursor=entry.cursor;
  if(!e){close_cursor();if(work&&work_stage<2){work_stage++;loading=1;}break;}
  if(count==ENTRIES){message="Root entry limit reached";close_cursor();break;}
  entries[count++]=entry;
 }
 rebuild();return 1;
}
static void layout(void){
 unsigned h=kg_height(),w=kg_width();
 list.line_height=kg_large_text()?32:16;
 list.rows=(h-list_y()-52)/list.line_height;if(list.rows<1)list.rows=1;
 /* Reserve commands for all eight controls at maximum canvas height. */
 if(list.rows>18)list.rows=18;
 if(!mode&&files_icons){
  unsigned space=h-list_y()-52;
  list.rows=space>=80?4:2;list.line_height=space/list.rows;
 }
 if(!mode)kw_reveal(&list);
 unsigned rows=list.rows;
 unsigned total=mode?line_count:list.count,top=mode?preview_top:list.top;
 unsigned max=total>rows?total-rows:0;if(top>max)top=max;
 if(mode)preview_top=top;else list.top=top;
 scroll=(KwScroll){.r={(int)w-28,list_y(),20,(int)(rows*list.line_height)},.dragging=scroll.dragging,.offset=scroll.offset,.total=total,.rows=rows,.top=top};
}
static void number(char *s,unsigned n){char rev[10];unsigned i=0,k=0;do{rev[k++]=(char)('0'+n%10);n/=10;}while(n);while(k)s[i++]=rev[--k];s[i]=0;}
static void preview_lines(void){
 line_count=0;unsigned col=0;int new_line=1;
 for(unsigned at=0;at<bytes;){
  unsigned c=contents[at];if(c=='\r'){at++;continue;}
  unsigned size=kt_next((const char *)contents,bytes,at)-at;
  if(c!='\n'&&col+size>40){new_line=1;col=0;}
  if(new_line){if(line_count==LINES)break;offsets[line_count++]=at;new_line=0;}
  if(c=='\n'){new_line=1;col=0;}else {col+=size;if(col==40){new_line=1;col=0;}}
  at+=size;
 }
}
static void open_preview(void){
 if(!list.count||loading)return;
 K32DirEntry *d=&entries[matches[list.selected]];
 if(d->attributes&16){message="Subdirectories are not supported";return;}
 unsigned n=k32_len(d->name);
 if(n<4||d->name[n-4]!='.'||upper(d->name[n-3])!='T'||upper(d->name[n-2])!='X'||upper(d->name[n-1])!='T'){message="Select a TXT file to preview";return;}
 if(d->bytes>TEXT_BYTES){message="Preview limit: 128 KiB";return;}
 K32Work opened=k32_work_name(K32_WORK_OPEN,d->name);
 int h=work?k32_work(&opened):k32_open(d->name);if(h<0){message="Cannot open this file";return;}
 contents=k32_alloc(d->bytes?d->bytes:1);bytes=0;
 int error=contents?0:-12;
 while(!error&&bytes<d->bytes){unsigned n=d->bytes-bytes;if(n>4096)n=4096;int got=k32_read(h,contents+bytes,n);if(got<=0){error=got?got:-5;break;}bytes+=got;}
 int closed=k32_close(h);if(!error&&closed<0)error=closed;
 if(error){if(contents)k32_free(contents);contents=0;message="Preview read failed";files_stats.error=-error;return;}
 if(!kt_valid((const char *)contents,bytes,KT_LINES|KT_CRLF)){k32_free(contents);contents=0;message="Select valid Shift-JIS text";return;}
 for(unsigned i=0;i<13;i++)filename[i]=d->name[i];
 files_stats.hash=hash(contents,bytes);files_stats.bytes=bytes;
 preview_lines();preview_top=0;mode=1;controls.focus=LIST;scroll.dragging=0;
}
static void back(void){if(contents)k32_free(contents);contents=0;mode=0;scroll.dragging=0;controls.focus=LIST;}
static void switch_root(void){
 back();close_cursor();work=!work;files_stats.error=0;
 if(work){int e=k32_work_info(&destination);if(e<0||destination.error){message="Workspace unavailable";destination.error=-5;files_stats.error=e<0?-e:-destination.error;count=list.count=0;return;}}
 refresh();
}
static void edit_selected(void){
 if(loading||!list.count){message="Select TXT, BMP or CSV";return;}
 K32DirEntry *d=&entries[matches[list.selected]];unsigned n=k32_len(d->name);
 int bitmap=n>=5&&d->name[n-4]=='.'&&upper(d->name[n-3])=='B'&&upper(d->name[n-2])=='M'&&upper(d->name[n-1])=='P';
 if(n>=5&&upper(d->name[n-3])=='C'&&upper(d->name[n-2])=='S'&&upper(d->name[n-1])=='V')bitmap=2;
 if((d->attributes&16)||n<5||d->name[n-4]!='.'||(!bitmap&&(upper(d->name[n-3])!='T'||upper(d->name[n-2])!='X'||upper(d->name[n-1])!='T'))){message="Select TXT, BMP or CSV";return;}
 if(!bitmap&&d->bytes>65536){message="Editor limit: 64 KiB";return;}
 int e=kg_document_window(d->name,work?0:1,bitmap);
 files_stats.error=e<0?-e:0;
 message=e<0?(e==-16?"No free slot: close a task":"Editor request rejected"):0;
}
static void diagnostics(void){
 files_stats.focus=controls.focus-FILTER;files_stats.selected=list.selected;files_stats.entries=count;files_stats.matches=list.count;
 files_stats.top=mode?preview_top:list.top;files_stats.mode=(work?32u:0u)|mode|(loading?2u:0u)|(message?4u:0u)|(scroll.dragging?8u:0u)|(holding?16u:0u);
 files_stats.name_hash=mode?hash(filename,k32_len(filename)):list.count?hash(entries[matches[list.selected]].name,k32_len(entries[matches[list.selected]].name)):0;
 unsigned metadata=2166136261u;
 for(unsigned i=0;i<count;i++){K32DirEntry *d=&entries[i];metadata=(metadata^hash(d->name,k32_len(d->name)))*16777619;metadata=(metadata^d->bytes)*16777619;metadata=(metadata^d->attributes)*16777619;metadata=(metadata^d->date)*16777619;metadata=(metadata^d->time)*16777619;}
 files_stats.records=metadata;
}
static int manage_work(unsigned show_drive){
 if(!work)switch_root();
 if(destination.error||!work)return 0;
 back();close_cursor();files_manager_open(destination.root,show_drive);
 managing=1;files_stats.mode=160;return 1;
}
static KmMenu *row_menu(const KgEvent *e){
 if(managing)return files_manager_context(e);
 if(message||mode||holding||details||loading||!list.count)return 0;
 if(e->type==KG_CONTEXT&&!files_keys(&list,(KwRect){8,list_y(),kg_width()-40,list.rows*list.line_height},e))return 0;
 controls.focus=LIST;scroll.dragging=0;
 return files_actions(&entries[matches[list.selected]],work);
}
static int draw(void){
 kg_menu_enable(!message&&!holding);layout();unsigned w=kg_width(),h=kg_height();
 kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 kw_reset(&controls);
 KwRect input={64,24,(int)w-166,kg_large_text()?36:26};
 KwRect body={8,list_y(),w-40,list.rows*list.line_height};
 if(!mode)kw_add(&controls,input,FILTER,0,0,0);
 kw_add(&controls,body,LIST,0,0,0);
 const char *labels[]={mode?"Back":"Open",mode?"List":"Refresh","About","Close"};
 KwRect row={8,(int)h-50,w-16,32};
 KwNode buttons[4];
 for(unsigned i=0;i<4;i++)buttons[i]=(KwNode)KW_ACTION(100+i,labels[i],i?KW_SECONDARY:KW_PRIMARY,0);
 const KwNode actions=KW_GRID(4,0,buttons);
 KW_STRIP(&controls,row,&actions);
 kw_add(&controls,(KwRect){(int)w-168,1,76,22},104,KU(work?"Root":"Work"),KW_SECONDARY,0);
 kw_add(&controls,(KwRect){(int)w-88,1,80,22},105,KU("Open app"),KW_SECONDARY,0);
 if(!mode)kw_add(&controls,(KwRect){(int)w-266,1,92,22},106,KU(work?"Manage":"Drives"),KW_SECONDARY,0);
 int error=kw_paint(&controls);if(error)return error;
 kw_label(8,4,mode?filename:work?destination.root:"A: root / read only",(w-(mode?180:280))/8,DESKTOP_COLOR_INK);
 if(mode)kg_label(8,30,"TXT preview / 40 columns",DESKTOP_COLOR_MUTED);
 else {files_view_button(w,24);kg_label(8,32,"Filter",DESKTOP_COLOR_INK);kw_draw_input(input,&filter,controls.focus==FILTER);}
 kg_rect(body.x,body.y,body.w,body.h,DESKTOP_COLOR_PAPER);
 if(mode){
  for(unsigned row=0;row<scroll.rows&&row+preview_top<line_count;row++){
   char line[41];unsigned at=offsets[row+preview_top],i=0;
   while(at<bytes&&i<40&&contents[at]!='\n'){unsigned c=contents[at];if(c=='\r'){at++;continue;}unsigned n=kt_next((const char *)contents,bytes,at)-at;if(n>40-i)break;for(unsigned j=0;j<n;j++)line[i++]=c=='\t'?' ':contents[at+j];at+=n;}line[i]=0;
   kw_readable(12,list_y()+row*list.line_height,line,w-48,0x20344a);
  }
 }else {
  if(!files_icons&&list.count&&list.selected>=list.top&&list.selected<list.top+list.rows)kg_rect(8,list_y()+(list.selected-list.top)*list.line_height,w-40,list.line_height,controls.focus==LIST?DESKTOP_COLOR_ACCENT:DESKTOP_COLOR_HIGHLIGHT);
  for(unsigned row=0;row<list.rows&&row+list.top<list.count;row++){
   K32DirEntry *d=&entries[matches[row+list.top]];char line[44];unsigned n=0;
   if(files_icons){files_icon(body,&list,row,d);continue;}
   for(;d->name[n]&&n<12;n++)line[n]=d->name[n];
   for(;n<12;n++)line[n]=' ';
   line[12]=' ';line[13]=' ';if(d->attributes&16){line[14]='<';line[15]='D';line[16]='I';line[17]='R';line[18]='>';line[19]=0;}else number(line+14,d->bytes);
   kw_readable(12,list_y()+row*list.line_height,line,w-48,row+list.top==list.selected&&controls.focus==LIST?DESKTOP_COLOR_ON_ACCENT:DESKTOP_COLOR_INK);
  }
 }
 kw_draw_scroll(&scroll);
 char n[11];number(n,mode?bytes:list.count);kg_text(8,h-16,n,0x466581);kw_label(64,h-16,loading?"Loading...":"Ctrl W:root O:Editor",(w-72)/8,0x466581);
 /* A modal uses its own frame, keeping even a maximized canvas inside the
  * 40-command ABI budget rather than silently losing its OK button. */
 if(message){kg_begin();kg_rect(0,0,w,h,0xb4c2d0);kw_draw_dialog(w,h,"Files",message);}
 if(details)files_properties(&entries[matches[list.selected]]);
 diagnostics();int e=kg_present();if(!e)files_stats.frames++;return e;
}
#include "files-link.inc"
int main(int argc,char **argv){
 if(argc==2&&k32_len(argv[1])==5&&contains(argv[1],"/LINK"))return files_link();
 controls.focus=FILTER;
 kg_menu(app_menu,sizeof app_menu/sizeof *app_menu);
 static const KmSection groups[]={{"File",0,4},{"Tools",4,4}};
 kg_menu_bar(groups);kg_menu_context(row_menu);
 kg_menu_labels(ku_labels,sizeof ku_labels/sizeof *ku_labels);
 int fault=argc>1&&k32_len(argv[1])==5&&contains(argv[1],"fault");
 holding=argc>1&&k32_len(argv[1])==4&&contains(argv[1],"hold");
 int t=kg_open("Files",576,320);if(t<0){files_stats.error=-t;return 1;}
 if((k32_query()&K32_FEATURE_DIRECTORY)==0||kg_capabilities()<0||kg_subscribe(KG_INPUT_FLAGS|KG_INPUT_CLOSE|KG_INPUT_MODIFIERS)){kg_close();return 2;}
 list.rows=1;refresh();int dirty=1,quit=0;
 while(!quit){
  KgEvent e;int got=kg_poll(&e);files_stats.heartbeat++;
  if(got<0){files_stats.error=-got;break;}
  if(got&&e.type==KG_QUIT){quit=1;break;}
  if(managing){
   if(got){files_stats.events++;int result=files_manager_event(&e);
    if(result<0){files_manager_close();managing=0;refresh();controls.focus=LIST;}
    if(result)dirty=1;
   }
   if(managing){
    if(files_manager_step())dirty=1;
    if(dirty){int error=files_manager_draw();dirty=error==-22;if(error<0&&!dirty){files_stats.error=-error;break;}if(!error)files_stats.frames++;}
    k32_wait(K32_WAIT_TIME,16);continue;
   }
   got=0;
  }
  if(enumerate())dirty=1;
  if(fault&&!loading&&!mode){
   for(unsigned i=0;i<list.count;i++)if(k32_len(entries[matches[i]].name)==10&&contains(entries[matches[i]].name,"BROWSE.TXT")){list.selected=i;open_preview();break;}
   if(mode)*(volatile unsigned *)0x10000=1;
  }
  if(got){files_stats.events++;layout();
   if(e.type==KG_KEY&&(e.key==16643||e.key==16644)){controls.focus=LIST;e.key=e.key==16643?262:263;}
   if(e.type==KG_RESIZE){scroll.dragging=0;dirty=1;}
   if(e.type==KG_FOCUS&&!e.key&&scroll.dragging){scroll.dragging=0;dirty=1;}
   if(details){
    if(kw_button(FILE_BACK,&e)||(e.type==KG_KEY&&(e.key==27||e.key==13)))details=0;
    dirty=1;
   }else if(e.type==KG_KEY&&e.key>=FILE_OPEN&&e.key<=FILE_DELETE&&list.count&&!loading){
    if(e.key==FILE_OPEN)edit_selected();
    else if(e.key==FILE_INFO)details=1;
    else if(work&&manage_work(0)){files_manager_request(e.key,&entries[matches[list.selected]]);dirty=1;continue;}
    dirty=1;
   }else if(holding&&e.type==KG_KEY&&e.key==32){holding=0;dirty=1;}
   else if(message){if(kw_dialog(&e)){message=0;dirty=1;}}
   else {
    if(!mode&&(kw_button(FILE_VIEW,&e)||(e.type==KG_KEY&&e.key==2))){
     files_icons^=1;controls.focus=LIST;scroll.dragging=0;dirty=1;
    }
    int action=kw_panel_event(&controls,&e);
    if(action==KW_MOVED||(e.type==KG_MOUSE&&(e.key&1)))dirty=1;
    if(kw_scroll(&scroll,&e)){if(mode)preview_top=scroll.top;else {list.top=scroll.top;if(list.selected<list.top||list.selected>=list.top+list.rows)list.selected=list.top;}dirty=1;}
    if(action!=KW_MOVED&&!mode&&controls.focus==FILTER){int changed=kw_input(&filter,&e);if(changed){if(changed==2){list.selected=list.top=0;rebuild();}dirty=1;}}
    if(controls.focus==LIST){
     if(!mode){if(files_keys(&list,(KwRect){8,list_y(),(int)kg_width()-40,(int)(list.rows*list.line_height)},&e))dirty=1;}
     else if(e.type==KG_KEY){unsigned k=e.key,max=line_count>scroll.rows?line_count-scroll.rows:0;
      if(k==256&&preview_top)preview_top--;
      if(k==257&&preview_top<max)preview_top++;
      if(k==260)preview_top=0;
      if(k==261)preview_top=max;
      if(k==262)preview_top=preview_top>scroll.rows?preview_top-scroll.rows:0;
      if(k==263)preview_top=preview_top+scroll.rows<max?preview_top+scroll.rows:max;
      dirty=1;
     }
    }
    unsigned command=action>=100&&action<=106?action-99:0;
    if(e.type==KG_KEY&&e.key==13&&controls.focus==LIST&&!mode)command=1;
    if(e.type==KG_KEY&&e.key==27&&mode)command=1;
    if(e.type==KG_KEY&&e.key==23)command=5;
    if(e.type==KG_KEY&&e.key==15)command=6;
    if(e.type==KG_DOUBLE_CLICK&&!mode&&controls.focus==LIST&&
       files_index(&list,(KwRect){8,list_y(),(int)kg_width()-40,(int)(list.rows*list.line_height)},&e)>=0)command=1;
    if(command==5){switch_root();dirty=1;}
    if(command==6){edit_selected();dirty=1;}
    if(command==1){if(mode)back();else open_preview();dirty=1;}
    if(command==2){if(mode)back();else refresh();dirty=1;}
    if(command==3){message="Root: read only / Work: Editor";dirty=1;}
    if(command==4)quit=1;
    if((command==7||(e.type==KG_KEY&&e.key==286))&&manage_work(!work)){dirty=1;continue;}
   }
  }
  if(dirty&&!quit){int error=draw();if(error==-22)dirty=1;else if(error<0){files_stats.error=-error;break;}else dirty=0;}
  k32_wait(K32_WAIT_TIME,16);
 }
 files_manager_close();close_cursor();if(contents)k32_free(contents);return kg_close()?3:0;
}
