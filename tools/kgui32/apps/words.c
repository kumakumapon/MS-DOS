/* A second independent consumer of the common IME, with explicit persistence. */
#include "../sdk/preferences.h"
#include "../sdk/kgui.h"
#include "../sdk/widgets.h"
#include "../sdk/text.h"
#include "../sdk/ime-store.h"
#include "../sdk/ime-field.h"
#include "../../k38632/sdk/libc.h"
#include "ui-words.h"
#include "../sdk/menu.h"
static const KmItem app_menu[]={
 {"Add",KG_MOUSE,1,101},
 {"Delete",KG_MOUSE,1,102},
 {"Save",KG_KEY,19,0},
 {"Reload",KG_KEY,288,0},
 {"Inspect TMP",KG_MOUSE,1,105},
 {"Inspect BAK",KG_MOUSE,1,106},
 {"Restore",KG_MOUSE,1,107},
 {"IME on / off",KG_KEY,283,0},
 {"Close",KG_QUIT,1,0},
};
volatile unsigned words_stats[20] __attribute__((section(".data.gui_stats")))={0x32574b47,1};
static KiStore store;static KiIme ime;static KiDictionary system_dictionary,user_dictionary;
static unsigned char system_bytes[KI_DICTIONARY];static KwInput reading,value;
static unsigned field,modal,inspected;static K32Revision inspected_revision;static const char *note;
enum {READING=99,WORD,EDIT=108,ENTRIES,SORT_READING,SORT_WORD,LIST};
static KwPanel controls,confirm;
static KwTable table;
static KiEntry entries[KI_USER_LIMIT];
static unsigned order[KI_USER_LIMIT],browse;
static unsigned digest(const void *p,unsigned n){const unsigned char *s=p;unsigned h=2166136261u;for(unsigned i=0;i<n;i++)h=(h^s[i])*16777619u;return h;}
static void refresh_user(void){if(ki_user_view(&store.words,&user_dictionary))user_dictionary=(KiDictionary){0};}
static void report(void){words_stats[4]=digest(reading.text,reading.length);words_stats[5]=digest(value.text,value.length);words_stats[6]=store.words.dirty;words_stats[7]=user_dictionary.entries;words_stats[10]=field;words_stats[11]=ime.n;words_stats[12]=ime.pending;words_stats[13]=ime.count;words_stats[14]=ime.selected;words_stats[15]=modal;words_stats[16]=store.words.bytes;words_stats[17]=digest(store.words.data,store.words.bytes);words_stats[18]=inspected;words_stats[19]=ime.scheme;}
static void system_load(void){
 int h=k32_open("KGIME.DIC");if(h<0)return;unsigned n=0;int error=0;
 while(n<sizeof system_bytes){unsigned count=sizeof system_bytes-n;if(count>4096)count=4096;int got=k32_read((unsigned)h,system_bytes+n,count);if(got<0){error=got;break;}if(!got)break;n+=(unsigned)got;}
 if(!error&&n==sizeof system_bytes){char extra;int got=k32_read((unsigned)h,&extra,1);if(got)error=-27;}
 if(k32_close((unsigned)h))error=-5;
 if(!error)ki_dictionary(&system_dictionary,system_bytes,n);
}
static const char *error_note(int e){return e==-116?"File changed / edits kept":e==-17?"TMP or destination exists / kept":e==-117?"Inspect TMP/BAK / original kept":e==-28?"Disk full / original kept":e==-13?"Protected file / original kept":e==-16?"Commit or cancel input / file busy":"Dictionary error / original kept";}
static void failure(int e){words_stats[9]=e<0?(unsigned)-e:0;note=e<0?error_note(e):"Saved to Work";}
static unsigned candidate_rows(void){
 unsigned rows=(kg_height()-110)/24;
 return rows>6?6:rows;
}
static int compare(const void *ctx,unsigned a,unsigned b,unsigned column){
 const KiEntry *entries=ctx,*x=entries+a,*y=entries+b;
 const unsigned char *s=column==1?x->reading:x->first,*t=column==1?y->reading:y->first;
 unsigned n=column==1?x->key_bytes:x->word_bytes,m=column==1?y->key_bytes:y->word_bytes;
 for(unsigned i=0;i<n&&i<m;i++)if(s[i]!=t[i])return (int)s[i]-t[i];
 return (int)n-(int)m;
}
static void show_index(void){
 table.list.count=ki_user_index(&store.words,entries);
 table.list.selected=table.list.top=0;
 for(unsigned i=0;i<table.list.count;i++)order[i]=i;
 kw_table_sort(&table,order,0,compare,entries);
}
static void draw_index(unsigned w,unsigned h){
 unsigned large=kg_large_text();
 kw_table_layout(&table,(KwRect){8,74,w-16,h-96},large?32:16);
 kw_table_header(&controls,(KwRect){8,40,w-40,30},&table,SORT_READING,KU("Reading"),KU("First word"));
 kw_add(&controls,table.body,LIST,0,0,!table.list.count);
 kw_table_selection(&table,controls.focus==LIST);
 if(!table.list.count)kg_label(12,82,"No entries yet",DESKTOP_COLOR_INK);
 for(unsigned i=0;i<table.list.rows&&table.list.top+i<table.list.count;i++){
  const KiEntry *entry=entries+order[table.list.top+i];
  int y=table.body.y+i*table.list.line_height+(table.list.line_height-(large?32:16))/2;
  for(unsigned col=0;col<2;col++){
   const char *bytes=(const char *)(col?entry->first:entry->reading);
   unsigned n=kt_prefix(bytes,col?entry->word_bytes:entry->key_bytes,47);
   char text[48];k32_memcpy(text,bytes,n);text[n]=0;
   kw_readable(12+col*(table.body.w/2),y,text,table.body.w/2-8,DESKTOP_COLOR_INK);
  }
 }
 kw_draw_scroll(&table.scroll);
}
static int draw_ime(unsigned w,unsigned h){
 char text[KI_TEXT+1],line[48];
 ki_preview(&ime,text);
 kg_label(8,2,field?"IME / Word":"IME / Reading",DESKTOP_COLOR_INK);
 kw_readable(8,20,text,w-16,DESKTOP_COLOR_INK);
 unsigned rows=candidate_rows(),first=ime.selected/rows*rows;
 if(ime.selecting){
  for(unsigned i=0;i<rows&&first+i<ime.count;i++){
   unsigned index=first+i;
   unsigned n=kt_prefix(ime.candidates[index],ki_length(ime.candidates[index]),43);
   line[0]=index==ime.selected?'>':' ';line[1]='1'+i;line[2]=' ';
   k32_memcpy(line+3,ime.candidates[index],n);line[n+3]=0;
   kw_draw_button((KwRect){8,54+i*24,w-16,22},300+i,line,index==ime.selected?KW_PRIMARY:KW_SECONDARY,0);
  }
 }else kg_label(8,64,"Space: convert / Enter: commit",DESKTOP_COLOR_INK);
 KwRect row={8,h-54,w-16,32};
 const char *labels[]={"Commit","Cancel","Prev",ime.selecting?"Next":"Convert"};
 for(unsigned i=0;i<4;i++)kw_draw_button(kw_cell(row,4,1,i),310+i,KU(labels[i]),i?KW_SECONDARY:KW_PRIMARY,0);
 kw_label(8,h-18,ime.note?ime.note:"F4: off / F5: kana / F6 F7: script",(w-16)/8,DESKTOP_COLOR_INK);
 return kg_present();
}
static int draw(void){
 unsigned w=kg_width(),h=kg_height();
 kg_ime_report(ime.scheme,ki_active(&ime),ime.selecting);
 kg_menu_enable(!modal&&!browse&&!ki_active(&ime));
 report();kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 if(modal){
  kg_label(8,8,modal==2?"Unsaved user dictionary":"Reload user dictionary?",DESKTOP_COLOR_INK);
  kg_label(8,36,"Save, discard or cancel",DESKTOP_COLOR_INK);
  int error=kw_confirm(&confirm,(KwRect){8,64,w-16,76},201,202,203);
  if(error)return error;
  if(note)kw_label(8,h-20,note,(w-16)/8,DESKTOP_COLOR_INK);
  return kg_present();
 }
 confirm.focus=203;
 if(ki_active(&ime))return draw_ime(w,h);
 kw_reset(&controls);
 int compact=h<216,large=kg_large_text()&&!compact;
 int tabs=w>=424?208:172;
 if(large&&w>=tabs+256u)kw_readable(8,2,KU("User dictionary"),w-tabs-16,DESKTOP_COLOR_INK);
 else kg_label(8,8,"User dictionary",DESKTOP_COLOR_INK);
 KwRect strip={w-tabs-8,2,tabs,compact?28:34};
 kw_choice(&controls,kw_cell(strip,2,1,0),EDIT,KU("Edit"),KW_TAB,!browse,0);
 kw_choice(&controls,kw_cell(strip,2,1,1),ENTRIES,KU("Entries"),KW_TAB,browse,0);
 if(browse)draw_index(w,h);
 else{
  int height=large?36:compact?24:30;
  int left=large?132:80;
  for(unsigned i=0;i<2;i++){
   KwRect r={left,(compact?32:42)+i*(height+4),w-left-8,height};
   const char *label=KU(i?"Word":"Reading");
   if(large)kw_readable(8,r.y+2,label,left-12,DESKTOP_COLOR_INK);
   else kg_text(8,r.y+(height-16)/2,label,DESKTOP_COLOR_INK);
   kw_add(&controls,r,READING+i,0,0,0);
   kw_draw_input(r,i?&value:&reading,controls.focus==READING+i);
  }
  int bh=compact?28:34;
  KwRect row={8,h-24-2*bh,w-16,bh};
  const char *labels[]={"Add","Delete","Save","Reload","Inspect TMP","Inspect BAK","Restore"};
  KwNode buttons[7];
  for(unsigned i=0;i<7;i++)
   buttons[i]=(KwNode)KW_ACTION(101+i,labels[i],i==1?KW_DANGER:i==2?KW_PRIMARY:KW_SECONDARY,i==6&&!inspected);
  const KwNode rows[]={
   {.children=buttons,.columns=4,.count=4},
   {.children=buttons+4,.columns=3,.count=3}
  };
  const KwNode actions=KW_GRID(1,0,rows);
  row.h=2*bh+4;
  KW_APPEND(&controls,row,&actions);
 }
 int error=kw_paint(&controls);if(error)return error;
 char status[48];
 k32_snprintf(status,sizeof status,KU("%u readings / %s / F4 IME / F9 reload"),user_dictionary.entries,KU(store.words.dirty?"modified":"saved"));
 kw_label(8,h-18,note?note:status,(w-16)/8,DESKTOP_COLOR_INK);
 return kg_present();
}
static int save(void){if(reading.length||value.length)return -16;return ki_store_save(&store);}
static int reload(void){int e=ki_store_load(&store);if(!e){refresh_user();inspected=0;note="User dictionary reloaded";}return e;}
static void clear_fields(void){reading=value=(KwInput){0};controls.focus=READING;field=0;}
static void command(unsigned action){
 int e=0;
 if(action==101){e=ki_user_add(&store.words,reading.text,value.text);if(!e){clear_fields();refresh_user();note="Added / save explicitly";}}
 else if(action==102){e=ki_user_remove(&store.words,reading.text);if(!e){clear_fields();refresh_user();note="Deleted / save explicitly";}}
 else if(action==103){e=save();if(e>=0)note=e?"Saved / BAK retained":"Saved to Work";}
 else if(action==104){if(store.words.dirty||reading.length||value.length)modal=1;else e=reload();}
 else if(action==105||action==106){KiDictionary candidate;unsigned variant=action-104;e=ki_store_inspect(variant,&candidate,&inspected_revision);if(!e){inspected=variant;note="Valid candidate / restore to RECIME.DIC";}}
 else if(action==107){e=inspected?ki_store_restore(inspected,"RECIME.DIC",&inspected_revision):-22;if(!e){inspected=0;note="Recovered / active dictionary kept";}}
 if(e<0)failure(e);else words_stats[9]=0;
}
static void handle_input(const KgEvent *e){
 KwInput *input=field?&value:&reading;
 if(ki_active(&ime)){
  if(e->type==KG_KEY)kw_ime_key(input,&ime,e,&system_dictionary,&user_dictionary,candidate_rows());
  if(e->type==KG_MOUSE&&(e->key&1)){
   unsigned id=e->control;
   if(id==310)kw_ime_commit(input,&ime);
   else if(id==311)ki_clear(&ime);
   else if(id==312||id==313){
    if(ime.selecting)ki_move_candidate(&ime,id==312?-1:1);
    else ki_convert_user(&ime,&system_dictionary,&user_dictionary);
   }else if(ime.selecting&&id>=300&&id<300+candidate_rows()){
    unsigned at=ime.selected/candidate_rows()*candidate_rows()+id-300;
    if(at<ime.count)ime.selected=at;
   }else ime.note="Commit or cancel before this action";
  }
  return;
 }
 int action=kw_panel_event(&controls,e);
 unsigned key=e->type==KG_KEY?e->key:0;
 if(action==EDIT||action==ENTRIES||(browse&&key==27)){
  browse=action==ENTRIES;note=0;
  if(browse)show_index();
  else if(key==27)controls.focus=READING+field;
  return;
 }
 if(browse){
  if(action==SORT_READING||action==SORT_WORD)
   kw_table_sort(&table,order,action-SORT_READING+1,compare,entries);
  else kw_table_event(&table,e,controls.focus==LIST);
  return;
 }
 if(controls.focus==READING||controls.focus==WORD)field=controls.focus-READING;
 if(action==KW_MOVED)return;
 if(action>0){command(action);return;}
 if(key==19||key==288){command(key==19?103:104);return;}
 if(key==283||key==284||key==10)controls.focus=READING+field;
 if(controls.focus!=READING&&controls.focus!=WORD)return;
 input=field?&value:&reading;
 if(key==22){
  char pasted[64];int n=kg_clip_get(pasted,63);
  if(n>0&&!kw_insert(input,pasted,(unsigned)n))note="Field limit / clipboard kept";
 }else if(key==21)*input=(KwInput){0};
 else if(key==13){field^=1;controls.focus=READING+field;}
 else if(kw_ime_key(input,&ime,e,&system_dictionary,&user_dictionary,candidate_rows()))note=0;
}
int main(void){
 controls.focus=READING;
 kg_menu(app_menu,sizeof app_menu/sizeof *app_menu);
 static const KmSection groups[]={{"Edit",0,4},{"Recovery",4,3}};
 kg_menu_bar(groups);
 kg_menu_labels(ku_labels,sizeof ku_labels/sizeof *ku_labels);
 if(kg_open("User dictionary",480,264)<0)return 1;
 if(kg_subscribe(KG_INPUT_TAB|KG_INPUT_KEYS|KG_INPUT_CLOSE|KG_INPUT_MODIFIERS))return 2;
 KgPreferences defaults={0};K32Revision preference_revision;
 if(!kg_preferences_load(&defaults,&preference_revision))ime.scheme=defaults.ime;
 ki_store_init(&store);int e=ki_store_load(&store);if(e)failure(e);refresh_user();system_load();int dirty=1,quit=0;
 while(!quit){KgEvent event;int got=kg_poll(&event);words_stats[8]++;if(got<0)return 3;
  if(got){words_stats[3]++;dirty=1;
   if(event.type==KG_QUIT){if(ki_active(&ime)){kg_cancel_close();ime.note="Commit or cancel before closing";}else if(store.words.dirty||reading.length||value.length){kg_cancel_close();modal=2;}else quit=1;}
   else if(modal){
    int action=kw_panel_event(&confirm,&event);
    if(event.type==KG_KEY){
     if(event.key==27)action=203;
     if(event.key=='s')action=201;
     if(event.key=='d')action=202;
    }
    if(action==203){modal=0;note=0;}
    else if(action==201||action==202){
     e=action==201?save():0;
     if(e>=0){
      if(modal==2)quit=1;
      else{
       e=reload();
       if(!e){clear_fields();browse=0;}
      }
      modal=0;
     }
     if(e<0)failure(e);
    }
   }else handle_input(&event);
  }
  if(dirty&&!quit){int result=draw();if(result<0&&result!=-22){words_stats[9]=(unsigned)-result;return 4;}if(!result){dirty=0;words_stats[2]++;}}
  k32_wait(K32_WAIT_TIME,16);
 }
 return kg_close()?5:0;
}
