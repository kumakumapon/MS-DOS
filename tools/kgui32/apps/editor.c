#include "../sdk/window-ui.h"
/* Original SDK4 editor. Writes use only the bounded workspace broker. */
#include "../sdk/preferences.h"
#include "../sdk/editor.h"
#include "../sdk/picker.h"
#include "../../k38632/sdk/libc.h"
#include "../document.h"
#include "../sdk/recovery.h"
#include "../sdk/text.h"
#include "../sdk/ime.h"
#include "../sdk/ime-field.h"
#include "../sdk/ime-store.h"
#include "ui-editor.h"
static KeDocument doc;static KpPicker picker;static KrRecovery recovery;
static KwInput find_text,replace_text;
enum {FIND_FIELD=838, REPLACE_FIELD=839};
static KwPanel toolbar,dialog;
static unsigned dialog_mode,replacing,recovery_suggested;
static const char *notice,*find_note;
static unsigned lines[KE_BYTES+1],line_count,top,cols,rows,drag,mark,mode,pending;
static unsigned open_another;
static const char *editor_name;
static unsigned in_work;static K32Work revision,save_request;
static K32WorkInfo destination;
static char filename[13],file_path[K32_FS_PATH],save_path[K32_FS_PATH],clipboard[1024],load_buffer[KE_BYTES];
static KiIme ime;static KiDictionary ime_dictionary;
static KiDictionary user_dictionary;static KiStore user_store;
static unsigned char dictionary_bytes[KI_DICTIONARY];
static unsigned dictionary_checked,ime_target;
/* Extension is app-private diagnostics. The original 64-byte v4 sample stays. */
static const char *message;static KwScroll editor_scroll;
#include "../sdk/menu.h"
enum { EDIT_SHARE_TEXT=16643,EDIT_GET_TEXT };
static const KmItem app_menu[]={
 {"New",KG_KEY,14,0},
 {"Open",KG_KEY,15,0},
 {"Save",KG_KEY,19,0},
 {"Save As",KG_KEY,23,0},
 {"Find",KG_KEY,6,0},
 {"Replace",KG_KEY,8,KG_MOD_CTRL},
 {"Select all",KG_KEY,1,0},
 {"Selection mode",KG_KEY,2,0},
 {"Copy",KG_KEY,3,0},
 {"Cut",KG_KEY,24,0},
 {"Paste",KG_KEY,22,0},
 {"Undo",KG_KEY,26,0},
 {"Redo",KG_KEY,25,0},
 {"Use LF",KG_KEY,16640,0},
 {"Use CRLF",KG_KEY,16641,0},
 {"Recovery",KG_KEY,20,0},
 {"IME settings",KG_KEY,16642,0},
 {"Share text with KDESK",KG_KEY,EDIT_SHARE_TEXT,0},
 {"Get text from KDESK",KG_KEY,EDIT_GET_TEXT,0},
 {"Close",KG_QUIT,1,0},
 {"Open in new window",KG_KEY,16647,0},
 {"Save draft",KG_KEY,4,0},
 {"Compare drafts",KG_KEY,17,0},
 {"Auto drafts",KG_KEY,4,KG_MOD_SHIFT},
};
volatile struct {u32 magic,version,frames,events,bytes,hash,cursor,anchor,dirty,mode,top,heartbeat,error,history,redo,workspace;
 u32 ime_magic,ime_scheme,ime_script,ime_bytes,ime_pending,ime_cursor,ime_candidates,ime_selected,ime_selecting,ime_target,ime_dictionary,ime_hash;
 u32 user_readings,user_error;
} editor_stats __attribute__((section(".data.gui_stats")))={.magic=0x3345474b,.version=4,.ime_magic=0x31454d49};
static unsigned cell_width,line_height;
static void layout(void){
 cell_width=kg_large_text()?16:8;line_height=cell_width*2;
 cols=(kg_width()-48)/cell_width;if(cols>92)cols=92;
 rows=(kg_height()-80)/line_height;if(rows>21)rows=21;
}
static void budget_rows(void){
 KeVersion *v=ke_view(&doc);unsigned used=0,limit=rows,actual=0;
 for(unsigned row=0;row<limit;row++){unsigned cost=0;if(row+top<line_count){unsigned a=lines[row+top],b=row+top+1<line_count?lines[row+top+1]:v->n;if(b>a&&v->text[b-1]=='\n')b--;while(a<b){a+=kt_prefix(v->text+a,b-a,47);cost++;}}
  if(used+cost>KG_COMMANDS-16)break;
  used+=cost;actual++;}
 rows=actual?actual:1;
}
static unsigned row_at(unsigned at){unsigned r=0;while(r+1<line_count&&lines[r+1]<=at)r++;return r;}
static void index_lines(int follow){
 layout();KeVersion *v=ke_view(&doc);line_count=1;lines[0]=0;
 for(unsigned at=0;at<v->n;){
  unsigned font=cell_width==16?KG_FONT_LARGE:KG_FONT_ROM;
  unsigned bytes=kg_wrap_line(v->text+at,v->n-at,cols*cell_width,font);
  at+=bytes;
  if(at<v->n&&v->text[at]=='\n')at++;
  else if(at==v->n&&bytes<cols)break;
  lines[line_count++]=at;
 }
 unsigned r=row_at(v->cursor);
 for(unsigned pass=0;pass<22;pass++){layout();budget_rows();unsigned old=top;if(follow){if(r<top)top=r;if(r>=top+rows)top=r-rows+1;}
  unsigned max=line_count>rows?line_count-rows:0;if(top>max)top=max;if(top==old)break;}
 layout();budget_rows();
}
static void report(void){KeVersion *v=ke_view(&doc);unsigned hash=2166136261u;for(unsigned i=0;i<v->n;i++)hash=(hash^(unsigned char)v->text[i])*16777619u;
 editor_stats.bytes=v->n;editor_stats.hash=hash;editor_stats.cursor=v->cursor;editor_stats.anchor=v->anchor;editor_stats.dirty=ke_dirty(&doc);editor_stats.mode=mode;editor_stats.top=top;editor_stats.history=doc.current;editor_stats.redo=doc.count-doc.current-1;editor_stats.workspace=destination.flags|(destination.drive<<8);
 editor_stats.ime_scheme=ime.scheme;editor_stats.ime_script=ime.katakana;editor_stats.ime_bytes=ime.n;editor_stats.ime_pending=ime.pending;editor_stats.ime_cursor=ime.cursor;editor_stats.ime_candidates=ime.count;editor_stats.ime_selected=ime.selected;editor_stats.ime_selecting=ime.selecting;editor_stats.ime_target=ime_target;editor_stats.ime_dictionary=dictionary_checked?(ime_dictionary.data?1:2):0;
 hash=2166136261u;for(unsigned i=0;i<ime.n;i++)hash=(hash^(unsigned char)ime.reading[i])*16777619u;editor_stats.ime_hash=hash;
 editor_stats.user_readings=user_dictionary.entries;editor_stats.user_error=user_store.error<0?-user_store.error:0;
}
static void ime_load(void){
 if(dictionary_checked)return;
 dictionary_checked=1;
 ki_store_init(&user_store);int user_error=ki_store_load(&user_store);if(!user_error)ki_user_view(&user_store.words,&user_dictionary);
 int h=k32_open("KGIME.DIC");if(h<0)return;
 unsigned n=0;int error=0;while(n<KI_DICTIONARY){int got=k32_read(h,dictionary_bytes+n,KI_DICTIONARY-n>4096?4096:KI_DICTIONARY-n);if(got<0){error=got;break;}if(!got)break;n+=got;}
 if(!error&&n==KI_DICTIONARY){char extra;int got=k32_read(h,&extra,1);if(got)error=-27;}
 int closed=k32_close(h);if(!error&&closed<0)error=closed;
 if(!error)ki_dictionary(&ime_dictionary,dictionary_bytes,n);
}
static void ime_reload(void){ime_load();int error=ki_store_load(&user_store);if(!error)ki_user_view(&user_store.words,&user_dictionary);notice=error?"User dictionary reload failed / kept":"User dictionary reloaded";}
static KgSheet sheet;
enum { EDITOR_CANDIDATE_SHEET=9 };
static unsigned ime_rows(void){
 unsigned height=sheet.id&&sheet.view==EDITOR_CANDIDATE_SHEET?sheet.height:kg_height();
 unsigned n=(height-112)/20;return n>6?6:n?n:1;
}
static void ime_commit(void){
 if(ime_target){
  if(kw_ime_commit(ime_target==1?&find_text:&replace_text,&ime)==2)drag=mark=0;
  return;
 }
 char text[KI_TEXT+1];int bytes=ki_commit_text(&ime,text);if(bytes<=0)return;
 if(ke_replace(&doc,text,(unsigned)bytes)<0){ime.note="Document limit: 64 KiB / input kept";return;}
 ki_clear(&ime);drag=mark=0;
}
static int ime_event(const KgEvent *e){
 int active=ki_active(&ime),editable=(mode==0&&!message)||(mode==5&&(dialog.focus==FIND_FIELD||dialog.focus==REPLACE_FIELD));
 if(e->type==KG_KEY&&e->key==288&&editable){if(active){ime.note="Commit or cancel before reloading words";return 1;}ime_reload();return 1;}
 if(e->type==KG_QUIT&&active){kg_cancel_close();ime.note="Commit or cancel IME, then close again";return 1;}
 if(e->type==KG_KEY&&(e->key==283||e->key==10||e->key==284)&&editable){
  if(active){ime.note="Commit or cancel before changing input";return 1;}
  if(e->key==10)ime.scheme=(ime.scheme+1)%3;
  else if(e->key==283)ime.scheme=ime.scheme?KI_OFF:KI_ROMAJI;
  else ime.scheme=ime.scheme==KI_KANA?KI_ROMAJI:KI_KANA;
  notice=ime.scheme==KI_ROMAJI?"IME: Romaji / F4: off / F5: kana":ime.scheme==KI_KANA?"IME: JIS kana / F4: off / F5: romaji":"IME: Off / F4: romaji";return 1;
 }
 if(!active&&!editable)return 0;
 if(e->type==KG_KEY&&(e->key==285||e->key==286)&&ime.scheme){ime.katakana=e->key==286;ime.selecting=ime.count=0;return 1;}
 if(active){
  if(e->type==KG_KEY){unsigned k=e->key;
   if(k==27){if(ime.selecting){ime.selecting=ime.count=0;ime.note=0;}else ki_clear(&ime);return 1;}
   if(k==26){ki_clear(&ime);return 1;}
   if(k==13){ime_commit();return 1;}
   if(k==32){if(ime.selecting)ki_move_candidate(&ime,(e->control&KG_MOD_SHIFT)?-1:1);else{ime_load();ki_convert_user(&ime,&ime_dictionary,&user_dictionary);}return 1;}
   if(ime.selecting){
    if(k==256||k==257||k==262||k==263)ki_move_candidate(&ime,k==256?-1:k==257?1:k==262?-(int)ime_rows():(int)ime_rows());
    else if(k==260)ime.selected=0;else if(k==261)ime.selected=ime.count-1;
    else if(k>='1'&&k<='6'){unsigned at=ime.selected/ime_rows()*ime_rows()+k-'1';if(k-'1'<ime_rows()&&at<ime.count)ime.selected=at;}
    else ime.note="Esc: edit reading / Enter: commit";
    return 1;
   }
   if(ki_key_event(&ime,k,e->control,&ime_dictionary,&user_dictionary,0))return 1;
   ime.note="Commit or cancel IME before this action";return 1;
  }
  if(kw_button(2190,e)){ime_commit();return 1;}
  if(kw_button(2191,e)){ki_clear(&ime);return 1;}
  if(kw_button(2192,e)||kw_button(2193,e)){if(ime.selecting)ki_move_candidate(&ime,kw_button(2192,e)?-(int)ime_rows():(int)ime_rows());else{ime_load();ki_convert_user(&ime,&ime_dictionary,&user_dictionary);}return 1;}
  for(unsigned i=0;i<ime_rows();i++)if(kw_button(2200+i,e)&&ime.selecting){unsigned at=ime.selected/ime_rows()*ime_rows()+i;if(at<ime.count)ime.selected=at;return 1;}
  return e->type==KG_MOUSE||e->type==KG_POINTER;
 }
 if(e->type==KG_KEY&&ime.scheme&&((e->key>=33&&e->key<=126)||(e->key>=0xa1&&e->key<=0xdf))&&!(e->control&(KG_MOD_CTRL|KG_MOD_ALT))){
  ime_target=mode==5?dialog.focus-FIND_FIELD+1:0;drag=mark=0;ki_key_event(&ime,e->key,e->control,&ime_dictionary,&user_dictionary,0);return 1;
 }
 return 0;
}
static int ime_draw(void){
 unsigned w=kg_width(),h=kg_height(),rows=ime_rows();char text[KI_TEXT+1];ki_preview(&ime,text);
 kg_begin();kg_rect(0,0,w,h,0xeaf0f5);kg_label(8,4,ime_target==1?"IME / Find":ime_target==2?"IME / Replace":"IME / Document",0x20344a);
 kg_label(w-176,4,ime.scheme==KI_KANA?(ime.katakana?"Kana / Kata":"Kana / Hira"):(ime.katakana?"Romaji / Kata":"Romaji / Hira"),0x20344a);
 /* At minimum size show the cursor's whole-character window, at most 2 rows. */
 unsigned n=ki_length(text),capacity=(w-16)/8;if(capacity>47)capacity=47;
 unsigned start=0,visible=capacity*2,caret=ime.cursor+ime.pending;
 if(n>visible){start=caret>capacity?kt_floor(text,n,caret-capacity):0;if(n-start<visible)start=kt_next(text,n,kt_floor(text,n,n-visible));}
 unsigned a=kt_prefix(text+start,n-start,capacity),begin=start;char line[48];for(unsigned i=0;i<a;i++)line[i]=text[start+i];line[a]=0;kg_text(8,24,line,0x174e87);
 start+=a;a=kt_prefix(text+start,n-start,capacity);for(unsigned i=0;i<a;i++)line[i]=text[start+i];line[a]=0;kg_text(8,40,line,0x174e87);
 if(!ime.selecting&&caret>=begin&&caret<=start+a){unsigned second=caret>start||(caret==start&&a);unsigned col=caret-(second?start:begin);if(col<capacity)kg_rect(8+col*8,second?54:38,8,2,0x327ac0);}
 if(ime.selecting){unsigned first=ime.selected/rows*rows;for(unsigned i=0;i<rows&&first+i<ime.count;i++){
   unsigned at=first+i;if(at==ime.selected)kg_rect(4,58+i*20,w-8,20,0x327ac0);
   line[0]='1'+i;line[1]=':';line[2]=' ';unsigned limit=capacity>5?capacity-5:1,bytes=kt_prefix(ime.candidates[at],ki_length(ime.candidates[at]),limit);
   for(unsigned j=0;j<bytes;j++)line[j+3]=ime.candidates[at][j];
   line[bytes+3]=0;
   kg_button(2200+i,8,60+i*20,w-16,18,line);
  }}else kg_label(8,64,"Space: convert / Enter: commit",0x20344a);
 kg_button(2190,8,h-44,88,24,"Commit");kg_button(2191,104,h-44,88,24,"Cancel");kg_button(2192,200,h-44,56,24,"Prev");kg_button(2193,264,h-44,64,24,ime.selecting?"Next":"Convert");
 char status[48]="Candidate ";unsigned p=10;
 if(ime.selected+1>=10){status[p++]='0'+(ime.selected+1)/10;}
 status[p++]='0'+(ime.selected+1)%10;status[p++]='/';
 if(ime.count>=10){status[p++]='0'+ime.count/10;}
 status[p++]='0'+ime.count%10;
 const char *hint=" / PgUp Dn / Esc: reading";for(unsigned i=0;hint[i];i++)status[p++]=hint[i];status[p]=0;
 kw_label(8,h-18,ime.note?ime.note:ime.selecting?status:"F6: hira / F7: kata / Esc: cancel",(w-16)/8,0x20344a);return kg_present();
}
static unsigned content_hash(const char *s,unsigned n){unsigned h=2166136261u;for(unsigned i=0;i<n;i++)h=(h^(unsigned char)s[i])*16777619u;return h;}
static void remember_path(char *out,const char *path){
 if(!path){out[0]=0;return;}k32_memcpy(out,path,k32_len(path)+1);
}
static void load_file(const char *name,unsigned work,const char *path,unsigned volume){
 K32Work before=k32_work_name(K32_WORK_STAT,name);
 if(work&&!path&&k32_work(&before)<0){message="Cannot inspect workspace file";return;}
 K32Work opened=k32_work_name(K32_WORK_OPEN,name);
 unsigned size=0;
 int h=path?k32_fs_read(path,volume,&size):work?k32_work(&opened):k32_open(name);
 if(h<0){message="Cannot open file";return;}
 unsigned n=0;int error=path&&size>KE_BYTES?-27:0;
 while(!error&&n<KE_BYTES){
  unsigned want=KE_BYTES-n>4096?4096:KE_BYTES-n;
  int got=path?k32_io_read(h,load_buffer+n,want):k32_read(h,load_buffer+n,want);
  if(got<0){error=got;break;}if(!got)break;n+=got;
 }
 if(!error&&n==KE_BYTES){
  char extra;int got=path?k32_io_read(h,&extra,1):k32_read(h,&extra,1);
  if(got)error=got<0?got:-27;
 }
 int closed=path?k32_io_close(h):k32_close(h);
 if(!error&&closed<0)error=closed;
 if(path){
  if(!error&&n!=size)error=-116;
  if(work){before.exists=1;before.length=n;before.hash=content_hash(load_buffer,n);}
 }else if(work&&!error&&(!before.exists||before.length!=n||before.hash!=content_hash(load_buffer,n)))error=-116;
 if(error||ke_load(&doc,load_buffer,n)){message="Open failed: Shift-JIS, max 64 KiB";editor_stats.error=error?-error:22;return;}
 for(unsigned i=0;i<13;i++){filename[i]=name[i];if(!name[i])break;}
 remember_path(file_path,work?path:0);
 kg_document_file(editor_name,name,work?(path?path:name):0);
 in_work=work;revision=before;
 kp_workspace_info(&destination);
 top=0;index_lines(1);
 kg_note_document(path?path:name,work?0:volume?volume:1,0);
}
static void load(const char *name,unsigned work){load_file(name,work,0,0);}
static void memo_open(void){
 static const char note[]="NOTE.TXT";
 K32Work before=k32_work_name(K32_WORK_STAT,note);
 int result=k32_work(&before);
 if(result<0){message="Cannot inspect workspace file";editor_stats.error=-result;return;}
 if(before.exists){load(note,1);return;}
 for(unsigned i=0;i<sizeof note;i++)filename[i]=note[i];
 in_work=1;revision=before;notice="Memo / Ctrl S saves NOTE.TXT";
}
static int perform(unsigned what){
 if(what==1)return 1;
 if(what==2){kg_document_title(editor_name,"");ke_load(&doc,"",0);filename[0]=file_path[0]=0;in_work=0;top=0;index_lines(1);}
 if(what==3){kp_open(&picker);mode=1;}
 return 0;
}
static int request(unsigned what){drag=mark=0;if(ke_dirty(&doc)){pending=what;mode=2;return 0;}return perform(what);}
static void cancel_pending(void){if(pending==1)kg_cancel_close();pending=0;}
static int commit_save(void){
 KeVersion *v=ke_view(&doc);int serialized=ke_serialize(&doc,load_buffer,sizeof load_buffer);
 if(serialized<0){kg_notify(KG_NOTICE_SAVE_FAILED);mode=0;editor_stats.error=-serialized;message="Serialized text exceeds 64 KiB";cancel_pending();return 0;}
 save_request.operation=K32_WORK_SAVE;save_request.flags=v->crlf?K32_WORK_CRLF:0;save_request.data=(unsigned)load_buffer;save_request.bytes=serialized;
 K32Revision old={save_request.exists,save_request.length,save_request.hash};
 int e=save_path[0]?k32_fs_save(save_path,load_buffer,serialized,&old):k32_work(&save_request);
 kg_notify(e<0?KG_NOTICE_SAVE_FAILED:KG_NOTICE_SAVED);
 mode=0;kp_workspace_info(&destination);
 if(e<0){editor_stats.error=-e;recovery_suggested=e==-117||e==-17;message=e==-116?"File changed: reopen or Save As":e==-28?"Disk full: document kept":e==-117?"Recovery needed: keep TMP/BAK":e==-17?"Reserved TMP exists: use another name":"Save failed: document kept";cancel_pending();return 0;}
 for(unsigned i=0;i<13;i++){filename[i]=save_request.name[i];if(!filename[i])break;}
 remember_path(file_path,save_path);in_work=1;revision=save_request;revision.exists=1;revision.length=serialized;revision.hash=content_hash(load_buffer,serialized);ke_saved(&doc);editor_stats.error=0;recovery_suggested=0;
 kg_document_file(editor_name,filename,file_path[0]?file_path:filename);
 kg_note_document(file_path[0]?file_path:filename,0,0);
 unsigned next=pending;pending=0;if(next)return perform(next);
 if(e==1)message="Saved; old BAK retained for recovery";
 return 0;
}
static int save(int as){
 drag=mark=0;
 if(!as&&in_work&&filename[0]){save_request=revision;remember_path(save_path,file_path);return commit_save();}
 int bytes=ke_serialize(&doc,load_buffer,sizeof load_buffer);if(bytes<0){kg_notify(KG_NOTICE_SAVE_FAILED);message="Serialized text exceeds 64 KiB";editor_stats.error=-bytes;cancel_pending();return 0;}
 kp_save_size(&picker,in_work?filename:"",bytes);mode=3;return 0;
}
static void copy_selection(int cut){KeVersion *v=ke_view(&doc);unsigned a=v->anchor<v->cursor?v->anchor:v->cursor,b=v->anchor>v->cursor?v->anchor:v->cursor;if(b-a>1024){message="Clipboard limit: 1024 bytes";return;}if(b==a)return;if(kg_clip_set(v->text+a,b-a)<0){message="Clipboard unavailable";return;}if(cut)ke_replace(&doc,"",0);}
static void shared_text(int put){
 K32WorkInfo work;kp_workspace_info(&work);
 if(work.error||!(work.flags&K32_WORK_HDD)){notice="Shared clipboard requires verified HDD";return;}
 if(put){
  KeVersion *v=ke_view(&doc);
  unsigned a=v->anchor<v->cursor?v->anchor:v->cursor,b=v->anchor>v->cursor?v->anchor:v->cursor;
  if(a==b){a=0;b=v->n;}
  if(!b||b-a>KG_SHARED_TEXT_MAX){notice="Share 1 to 1024 bytes of text";return;}
  K32Revision previous;
  int e=k32_io_revision(KG_SHARED_TEXT,0,&previous);
  if(!e)e=k32_io_save(KG_SHARED_TEXT,v->text+a,b-a,&previous);
  notice=e<0?"Text share failed / recovery preserved":e?"Shared text / original BAK kept":"Shared text with KDESK";
  return;
 }
 unsigned bytes=0,total=0,n=0;
 int file=k32_io_open(KG_SHARED_TEXT,0,&bytes),e=file<0?file:0;
 if(!e&&bytes>2*KG_SHARED_TEXT_MAX)e=-27;
 while(!e&&total<bytes){int got=k32_io_read(file,load_buffer+total,bytes-total);if(got<=0)e=-5;else total+=got;}
 if(file>=0&&k32_io_close(file)<0)e=-5;
 for(unsigned i=0;!e&&i<total;i++){
  char c=load_buffer[i];
  if(c=='\r'){if(i+1<total&&load_buffer[i+1]=='\n')i++;c='\n';}
  if(n==sizeof clipboard)e=-27;else clipboard[n++]=c;
 }
 notice=!e&&n&&ke_replace(&doc,clipboard,n)>=0?"Pasted text from KDESK":"No usable shared text / document kept";
}
static unsigned hit(const KgEvent *e){unsigned r=top+(e->y<40?0:(unsigned)(e->y-40)/line_height);if(r>=line_count)return ke_view(&doc)->n;unsigned col=e->x<8?0:(unsigned)(e->x-8)/cell_width;if(col>cols)col=cols;unsigned at=lines[r]+col,end=r+1<line_count?lines[r+1]:ke_view(&doc)->n;KeVersion *v=ke_view(&doc);if(end>lines[r]&&v->text[end-1]=='\n')end--;return kt_floor(v->text,v->n,at>end?end:at);}
static void edit_key(unsigned k,unsigned modifiers){
 KeVersion *v=ke_view(&doc);unsigned at=v->cursor,r=row_at(at),col=at-lines[r];
 if(k==EDIT_SHARE_TEXT||k==EDIT_GET_TEXT){shared_text(k==EDIT_SHARE_TEXT);return;}
 if(k==1){ke_select(&doc,0,v->n);return;}
 if(k==2){mark=!mark;if(mark)v->anchor=v->cursor;notice=mark?"Selection mode on / tap end":"Selection mode off";return;}
 if(k==3){copy_selection(0);return;}if(k==24){copy_selection(1);return;}
 if(k==22){int n=kg_clip_get(clipboard,sizeof clipboard);if(n>0&&ke_replace(&doc,clipboard,n)<0)message="Paste rejected: text or size limit";return;}
 if(k==26||k==25){ke_undo(&doc,k==25);return;}
 if(k>=256&&k<=263){
  if(k==258)at=kt_prev(v->text,v->n,at);
  if(k==259)at=kt_next(v->text,v->n,at);
  if(k==260)at=lines[r];
  if(k==261){at=r+1<line_count?lines[r+1]:v->n;if(at>lines[r]&&v->text[at-1]=='\n')at--;}
  if(k==256||k==257||k==262||k==263){unsigned step=k>=262?rows:1;r=(k==256||k==262)?(r>step?r-step:0):(r+step<line_count?r+step:line_count-1);at=lines[r]+col;unsigned end=r+1<line_count?lines[r+1]:v->n;if(end>lines[r]&&v->text[end-1]=='\n')end--;if(at>end)at=end;}
  ke_select(&doc,(mark||(modifiers&KG_MOD_SHIFT))?v->anchor:at,at);return;
 }
 if(k==8||k==264){if(v->anchor==v->cursor)v->anchor=k==8?kt_prev(v->text,v->n,v->cursor):kt_next(v->text,v->n,v->cursor);ke_replace(&doc,"",0);return;}
 char c=k==13?'\n':(char)k;if(k==13||k==9||(k>=32&&k<=126)||(k>=0xa1&&k<=0xdf))if(ke_replace(&doc,&c,1)<0)message="Document limit: 64 KiB";
}
/* Keep the parent toolbar separate when a child sheet owns input. */
static void dialog_begin(unsigned initial){
 if(dialog_mode!=mode)dialog.focus=initial;
 dialog_mode=mode;
 kw_reset(&dialog);
}
static int dialog_present(void){
 int error=kw_paint(&dialog);
 return error?error:kg_present();
}
static void search_open(unsigned replace){
 replacing=replace;find_note=0;mode=5;drag=mark=0;
}
static int search_next(void){KeVersion *v=ke_view(&doc);int e=ke_find(&doc,find_text.text,find_text.length,v->cursor,1);if(e>0){index_lines(1);notice="Found / F3: next / Ctrl H: replace";}else find_note=e<0?"Enter a nonempty search":"Not found";return e;}
static int selected_match(void){KeVersion *v=ke_view(&doc);unsigned a=v->anchor<v->cursor?v->anchor:v->cursor,b=v->anchor>v->cursor?v->anchor:v->cursor;if(b-a!=find_text.length||a==b)return 0;for(unsigned i=0;i<b-a;i++)if(v->text[a+i]!=find_text.text[i])return 0;return 1;}
static void search_event(const KgEvent *e){
 if(e->type==KG_KEY&&e->key==27){mode=0;return;}
 int id=kw_panel_event(&dialog,e);
 if(id==KW_MOVED)return;
 if(dialog.focus==FIND_FIELD||dialog.focus==REPLACE_FIELD){
  KwInput *input=dialog.focus==FIND_FIELD?&find_text:&replace_text;
  if(e->type==KG_KEY&&e->key==22){
   int n=kg_clip_get(clipboard,sizeof clipboard);
   if(n>0&&!kw_insert(input,clipboard,n))find_note="Paste needs single-line Shift-JIS / max 63 bytes";
   return;
  }
  if(e->type==KG_KEY&&e->key==13)id=dialog.focus==FIND_FIELD?840:841;
  else kw_input(input,e);
 }
 if(!id)return;
 if(id==843){mode=0;return;}
 if(id==840){if(search_next()>0)mode=0;}
 if(id==841){if(!selected_match()&&search_next()<=0)return;int r=ke_replace(&doc,replace_text.text,replace_text.length);if(r<0)find_note="Replacement exceeds 64 KiB";else{mode=0;notice="Replaced / Ctrl Z: undo";index_lines(1);}}
 if(id==842){int r=ke_replace_all(&doc,find_text.text,find_text.length,replace_text.text,replace_text.length);if(r<0)find_note=r==-27?"Replacement exceeds 64 KiB":"Enter a nonempty search";else if(!r)find_note="Not found";else{mode=0;notice="Replaced all / Ctrl Z: one undo";index_lines(1);}}
}
static int search_draw(void){
 unsigned w=kg_width(),h=kg_height();
 int field=kg_large_text()&&h>=200?36:24;
 kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 kg_label(8,2,replacing?"Replace / literal, case sensitive":"Find / literal, wraps at end",DESKTOP_COLOR_INK);
 dialog_begin(FIND_FIELD);
 for(unsigned i=0;i<=replacing;i++){
  KwRect r={8,34+i*(field+18),w-16,field};
  kg_label(8,r.y-16,i?"Replace with":"Find",DESKTOP_COLOR_INK);
  kw_add(&dialog,r,FIND_FIELD+i,0,0,0);
  kw_draw_input(r,i?&replace_text:&find_text,dialog.focus==FIND_FIELD+i);
 }
 KwRect row={8,h-60,w-16,36};
 unsigned n=replacing?4:2;
 kw_add(&dialog,kw_cell(row,n,1,0),840,KU("Find"),KW_PRIMARY,0);
 if(replacing){
  kw_add(&dialog,kw_cell(row,n,1,1),841,KU("Replace"),KW_SECONDARY,0);
  kw_add(&dialog,kw_cell(row,n,1,2),842,KU("All"),KW_SECONDARY,0);
 }
 kw_add(&dialog,kw_cell(row,n,1,n-1),843,KU("Cancel"),KW_SECONDARY,0);
 kw_label(8,h-20,find_note?find_note:"Tab: controls / Esc: cancel",(w-16)/8,DESKTOP_COLOR_INK);
 return dialog_present();
}
static void recover_open(void){message=0;drag=mark=0;kr_open(&recovery,load_buffer);mode=6;}
static void tools_event(const KgEvent *e){
 int id=kw_panel_event(&dialog,e);
 if(id==625||(e->type==KG_KEY&&e->key==27))mode=0;
 if(id==620||id==621)search_open(id==621);
 if(id==622)recover_open();
 if(id==626)mode=8;
 if(id==628){open_another=1;perform(3);}
 if(id==623||id==624){
  ke_set_eol(&doc,id==624);mode=0;
  notice=id==624?"CRLF selected / Ctrl Z: undo":"LF selected / Ctrl Z: undo";
 }
}
static int tools_draw(void){
 unsigned h=kg_height(),w=kg_width();
 kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 kg_label(8,4,"Editor tools",DESKTOP_COLOR_INK);
 dialog_begin(620);
 KwRect grid={8,26,w-16,h>190?156:h-34};
 const unsigned ids[]={620,621,622,626,623,624,625,628};
 const char *labels[]={"Find / Ctrl F","Replace / Ctrl H","Recovery","IME / F4","Use LF","Use CRLF","Back","Open in new window"};
 for(unsigned i=0;i<8;i++){
  int selected=i==4u+ke_view(&doc)->crlf;
  kw_add(&dialog,kw_cell(grid,2,4,i),ids[i],KU(labels[i]),selected?KW_PRIMARY:KW_SECONDARY,0);
 }
 return dialog_present();
}
static void selection_rects(unsigned a,unsigned b){
 if(a==b)return;
 unsigned first=row_at(a),last=row_at(b),lo=first>top?first:top,hi=last<top+rows?last:top+rows-1;if(lo>hi)return;
 unsigned x=a-lines[first],z=b-lines[last];if(x>cols)x=cols;if(z>cols)z=cols;
 if(lo==hi){unsigned l=lo==first?x:0,r=lo==last?z:cols;if(r>l)kg_rect(8+l*cell_width,40+(lo-top)*line_height,(r-l)*cell_width,line_height,DESKTOP_COLOR_HIGHLIGHT);return;}
 if(lo==first&&x){kg_rect(8+x*cell_width,40+(lo-top)*line_height,(cols-x)*cell_width,line_height,DESKTOP_COLOR_HIGHLIGHT);lo++;}
 if(hi==last&&z<cols){if(z)kg_rect(8,40+(hi-top)*line_height,z*cell_width,line_height,DESKTOP_COLOR_HIGHLIGHT);hi--;}
 if(lo<=hi)kg_rect(8,40+(lo-top)*line_height,cols*cell_width,(hi-lo+1)*line_height,DESKTOP_COLOR_HIGHLIGHT);
}
#include "drafts.inc"
static int draw_document(void);
static int draw_content(void){
 if(ki_active(&ime))return ime_draw();
 if(mode==1||mode==3)return kp_draw(&picker);
 if(mode==9)return draft_draw();
 if(mode==5)return search_draw();
 if(mode==6)return kr_draw(&recovery);
 if(mode==7)return tools_draw();
 if(mode==8){
  unsigned w=kg_width(),h=kg_height();
  kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
  kg_label(8,4,"IME / input settings",DESKTOP_COLOR_INK);
  dialog_begin(2210+ime.scheme);
  KwRect row={8,24,w-16,h>=184?36:30};
  const char *labels[]={"Off","Romaji","JIS kana","Hiragana / F6","Katakana / F7","Back","Reload words / F9"};
  for(unsigned i=0;i<3;i++)
   kw_add(&dialog,kw_cell(row,3,1,i),2210+i,KU(labels[i]),ime.scheme==i?KW_PRIMARY:KW_SECONDARY,0);
  row.y+=row.h+2;
  kg_label(8,row.y,ime.scheme==KI_ROMAJI?"Selected: Romaji":ime.scheme==KI_KANA?"Selected: JIS kana":"Selected: Off",DESKTOP_COLOR_INK);
  row.y+=20;
  for(unsigned i=0;i<4;i++){
   if(i==2)row.y+=row.h+4;
   kw_add(&dialog,kw_cell(row,2,1,i%2),2213+i,KU(labels[3+i]),i==ime.katakana?KW_PRIMARY:KW_SECONDARY,0);
  }
  return dialog_present();
 }
 if(!mode&&!message)return draw_document();
 unsigned w=kg_width(),h=kg_height();kg_begin();kg_rect(0,0,w,h,0xffffff);
 if(mode==2||mode==4){
  dialog_begin(mode==2?802:812);
  KwRect area={8,64,w-16,76};
  if(mode==2){
   kg_label(8,8,"Unsaved text",DESKTOP_COLOR_INK);
   kw_label(8,32,"Save before continuing?",(w-16)/8,DESKTOP_COLOR_INK);
  }else{
   kw_label(8,8,"Replace workspace file?",(w-16)/8,DESKTOP_COLOR_INK);
   kg_text(8,32,save_request.name,DESKTOP_COLOR_INK);
  }
  int error=kw_confirm(&dialog,area,mode==2?803:811,mode==2?801:0,mode==2?802:812);
  return error?error:kg_present();
 }
 kw_draw_dialog(w,h,"Editor",message);if(recovery_suggested)kg_button(627,8,4,104,24,"Recovery");return kg_present();
}
static int draw_document(void){
 unsigned w=kg_width(),h=kg_height();kg_begin();kg_rect(0,0,w,h,0xffffff);
 const char *labels[]={"New","Open","Save","Save As","Tools"};
 kw_reset(&toolbar);
 KwNode buttons[5];
 for(unsigned i=0;i<5;i++)buttons[i]=(KwNode)KW_ACTION(601+i,labels[i],i==2?KW_PRIMARY:KW_SECONDARY,0);
 const KwNode actions=KW_GRID(5,0,buttons);
 KwRect row={8,2,w-16,36};
 if(KW_STRIP(&toolbar,row,&actions))return -22;
 /* Reserve eight bytes for Japanese Save As at minimum width. */
 toolbar.items[3].bounds.w+=8;
 toolbar.items[4].bounds.x+=8;
 toolbar.items[4].bounds.w-=8;
 int error=kw_paint(&toolbar);if(error)return error;
 KeVersion *v=ke_view(&doc);unsigned a=v->anchor<v->cursor?v->anchor:v->cursor,b=v->anchor>v->cursor?v->anchor:v->cursor;
 selection_rects(a,b);
 for(unsigned i=0;i<rows&&i+top<line_count;i++){
  unsigned start=lines[i+top],end=i+top+1<line_count?lines[i+top+1]:v->n;if(end>start&&v->text[end-1]=='\n')end--;
  for(unsigned part=0;start+part<end;){char text[48];unsigned n=kt_prefix(v->text+start+part,end-start-part,47);for(unsigned j=0;j<n;j++){char c=v->text[start+part+j];text[j]=c=='\t'?' ':c;}text[n]=0;if(cell_width==16)kg_text_double(8+part*cell_width,40+i*line_height,text,0x20344a);
   else kg_text(8+part*cell_width,40+i*line_height,text,0x20344a);
   part+=n;}
 }
 unsigned r=row_at(v->cursor);if(r>=top&&r<top+rows){unsigned c=v->cursor-lines[r];if(c<cols)kg_rect(8+c*cell_width,38+(r-top+1)*line_height,cell_width,2,0x327ac0);}
 KwScroll scroll={.r={(int)w-28,40,20,(int)rows*line_height},.total=line_count,.rows=rows,.top=top};kw_draw_scroll(&scroll);
 char status[64];unsigned n=0;const char *parts[]={ke_dirty(&doc)?"Modified / ":"",v->crlf?"CRLF / ":"LF / ",!in_work&&filename[0]?"A: root":destination.root," / ",filename[0]?filename:"Untitled"};
 for(unsigned i=0;i<5;i++)for(unsigned j=0;parts[i][j]&&n<sizeof status-1;j++)status[n++]=parts[i][j];
 status[n]=0;kw_text(8,h-32,status,(w-16)/8,0x466581);
 kw_label(8,h-16,notice?notice:"Ctrl F:Find H:Replace T:Recovery / Tools",(w-16)/8,0x466581);return kg_present();
}
static int toolbar_event(const KgEvent *e){
 /* Plain Tab still inserts a tab character when editing. */
 if(e->type==KG_KEY&&e->key==9&&(e->control&KG_MOD_CTRL)){
  toolbar.focus=toolbar.focus?0:601;
  return KW_MOVED;
 }
 if(e->type==KG_KEY&&!toolbar.focus)return 0;
 int action=kw_panel_event(&toolbar,e);
 if(action==KW_MOVED)return action;
 if(e->type==KG_KEY||(e->type==KG_MOUSE&&(e->key&1)))toolbar.focus=0;
 if(e->type==KG_KEY&&e->key==27)return KW_MOVED;
 return action;
}
static int draw(void){
 if(!mode)dialog_mode=0;
 else toolbar.focus=0;
 kg_ime_report(ime.scheme,ki_active(&ime),ime.selecting);
 kg_menu_enable(!mode&&!message&&!ki_active(&ime));layout();budget_rows();report();
 unsigned previous=sheet.id;
 if(ime.selecting){
  kg_sheet_show(&sheet,EDITOR_CANDIDATE_SHEET,KG_WINDOW_POPUP,KU("IME candidates"),400,240);
 }else if(mode==5){
  kg_sheet_show(&sheet,mode,KG_WINDOW_DIALOG,KU(replacing?"Replace":"Find"),376,208);
 }else if(mode==3||(mode==1&&open_another)){
  kg_sheet_show(&sheet,mode,KG_WINDOW_DIALOG,KU(mode==3?"Save As":"Open in new window"),kg_width()<480?kg_width():480,kg_height()<264?kg_height():264);
 }else if(mode==2||mode==4){
  kg_sheet_show(&sheet,mode,KG_WINDOW_DIALOG,KU(mode==2?"Unsaved text":"Replace workspace file?"),344,168);
 }else kg_sheet_close(&sheet);
 if(sheet.id&&sheet.id!=previous&&sheet.view!=EDITOR_CANDIDATE_SHEET){
  /* Replace the parent's last frame, which may still show the app menu. */
  kg_frame_default();
  int e=draw_document();if(e<0){kg_sheet_close(&sheet);return e;}
  kg_sheet_target(&sheet);
 }
 int e=draw_content();kg_frame_default();return e;
}
static int picker_event(const KgEvent *event,int *dirty){
 char name[13];kg_sheet_target(&sheet);int selected=kp_event(&picker,event,name);kg_frame_default();
 if(!selected)return 0;
 unsigned opening=mode==1;mode=0;kg_sheet_close(&sheet);*dirty=1;
 if(selected<0){open_another=0;cancel_pending();return 0;}
 if(open_another){
  open_another=0;
  if(kg_document_window(picker.folder[0]||picker.volume>1?picker.target:name,picker.work?0:picker.volume?picker.volume:1,0)<0)
   message="Cannot open another document window";
  return 0;
 }
 if(opening){load_file(name,picker.work,picker.folder[0]||picker.volume>1?picker.target:0,picker.volume);return 0;}
 remember_path(save_path,picker.folder[0]?picker.target:0);
 save_request=k32_work_name(K32_WORK_STAT,name);
 int error;
 if(save_path[0]){
  K32Revision old;error=k32_fs_revision(save_path,&old);
  if(!error){save_request.exists=old.exists;save_request.length=old.length;save_request.hash=old.hash;}
 }else error=k32_work(&save_request);
 if(error<0){message="Workspace unavailable / file protected";editor_stats.error=-error;cancel_pending();return 0;}
 if(!save_request.exists)return commit_save();
 mode=4;return 0;
}
int main(int argc,char **argv){
 kg_menu(app_menu,sizeof app_menu/sizeof *app_menu);
 static const KmSection groups[]={{"File",0,4},{"Edit",4,9}};
 kg_menu_bar(groups);
 kg_menu_labels(ku_labels,sizeof ku_labels/sizeof *ku_labels);
 int memo=argc==2&&k32_len(argv[1])==4&&argv[1][0]=='m'&&argv[1][1]=='e'&&argv[1][2]=='m'&&argv[1][3]=='o';
 editor_name=memo?"Memo":"Editor";
 ke_load(&doc,"",0);if(kg_open(memo?"Memo":"Editor / workspace TXT",576,320)<0)return 1;
 if((kg_capabilities()&KG_CAP_SUPPORTED)!=KG_CAP_SUPPORTED||kg_subscribe(KG_CAP_SUPPORTED))return 2;
 index_lines(1);if(!(k32_query()&K32_FEATURE_SAVE))return 2;
 KgPreferences defaults={0};K32Revision preference_revision;
 if(!kg_preferences_load(&defaults,&preference_revision))ime.scheme=defaults.ime;
 kp_workspace_info(&destination);
 if(argc>1&&k32_len(argv[1])==5&&argv[1][0]=='f'&&argv[1][1]=='a'&&argv[1][2]=='u'&&argv[1][3]=='l'&&argv[1][4]=='t'){load("EDITTEST.TXT",0);draw();*(volatile u32 *)0x10000=1;}
 if(memo)memo_open();
 else if(argc>1){
  unsigned work=argc==3&&k32_len(argv[1])==4&&argv[1][0]=='w'&&argv[1][1]=='o'&&argv[1][2]=='r'&&argv[1][3]=='k';
  unsigned root=argc==3&&k32_len(argv[1])==4&&argv[1][0]=='r'&&argv[1][1]=='o'&&argv[1][2]=='o'&&argv[1][3]=='t';char command[64];
  int recent=argc==3?kg_recent_volume(argv[1]):-1;
  if(recent>=0){
   const char *name=argv[2];
   for(const char *c=argv[2];*c;c++)if(*c=='\\')name=c+1;
   if(kg_document_command(!recent,name,command)){message="Invalid document request";editor_stats.error=22;}
   else load_file(name,!recent,argv[2],recent);
  }else if((!root&&!work)||kg_document_command(work,argv[2],command)){message="Invalid document request";editor_stats.error=22;}
  else load(argv[2],work);
 }
 int dirty=1,quit=0;
 while(!quit){KgEvent e;int got=kg_poll(&e);editor_stats.heartbeat++;if(got<0)break;
  if(!got&&auto_draft&&!mode&&!message&&!ki_active(&ime)&&(86400+e.seconds-last_second)%86400>=60){
   last_second=e.seconds;if(ke_dirty(&doc)){draft_save(0);dirty=1;}
  }
  if(got&&!kg_sheet_event(&sheet,&e))got=0;
  if((mode==1||mode==3)&&kp_tick(&picker))dirty=1;
  if(mode==6&&kr_tick(&recovery))dirty=1;
  if(got){editor_stats.events++;dirty=1;
   if(e.type==KG_KEY&&(e.control&(KG_MOD_SHIFT|KG_MOD_CTRL))==(KG_MOD_SHIFT|KG_MOD_CTRL)){
    if(e.key==2)e.key=EDIT_SHARE_TEXT;
    if(e.key==10)e.key=EDIT_GET_TEXT;
   }
   /* Resize/focus apply to the document even while a modal owns input. */
   if(e.type==KG_RESIZE&&!kg_event_window()){editor_scroll.dragging=0;drag=0;index_lines(1);}
   if(e.type==KG_FOCUS&&!e.key){drag=0;editor_scroll.dragging=0;}
   int command=0;
   if(!ki_active(&ime)){
    if(!mode&&!message)command=toolbar_event(&e);
    if(mode==2||mode==4||mode==8)command=kw_panel_event(&dialog,&e);
   }
   if(command==KW_MOVED){drag=0;}
   else if(ime_event(&e)){index_lines(1);}
   else if(e.type==KG_QUIT){open_another=0;if(mode==1||mode==3)kp_close(&picker);if(mode==6)kr_close(&recovery);mode=0;message=0;pending=0;quit=request(1);}
   else if(mode==9)draft_event(&e);
   else if(mode==5)search_event(&e);
   else if(mode==6){unsigned changed=recovery.changed;if(kr_event(&recovery,&e)){mode=0;index_lines(1);}if(recovery.changed!=changed)editor_stats.error=0;}
   else if(mode==7)tools_event(&e);
   else if(mode==8){
    if(command==2216||(e.type==KG_KEY&&e.key==288)){ime_reload();mode=0;}
    if(command==2210)ime.scheme=KI_OFF;
    if(command==2211)ime.scheme=KI_ROMAJI;
    if(command==2212)ime.scheme=KI_KANA;
    if(command==2213)ime.katakana=0;
    if(command==2214)ime.katakana=1;
    if(command==2215||(e.type==KG_KEY&&e.key==27))mode=0;
   }
   else if(mode==2){if(command==803||(e.type==KG_KEY&&e.key=='s')){mode=0;quit=save(0);}else if(command==801||(e.type==KG_KEY&&e.key=='d')){mode=0;unsigned next=pending;pending=0;quit=perform(next);}else if(command==802||(e.type==KG_KEY&&e.key==27)){mode=0;cancel_pending();}}
   else if(mode==1||mode==3)quit=picker_event(&e,&dirty);
   else if(mode==4){if(command==811||(e.type==KG_KEY&&e.key=='r')){kg_sheet_close(&sheet);quit=commit_save();}else if(command==812||(e.type==KG_KEY&&e.key==27)){mode=0;cancel_pending();}}
   else if(message){if(kw_button(627,&e)||(e.type==KG_KEY&&e.key==20))recover_open();else if(kw_dialog(&e))message=0;}
   else if(e.type==KG_KEY&&e.key==16640){ke_set_eol(&doc,0);index_lines(1);}
   else if(e.type==KG_KEY&&e.key==16641){ke_set_eol(&doc,1);index_lines(1);}
   else if(e.type==KG_KEY&&e.key==16642){mode=8;drag=mark=0;}
   else if(e.type==KG_KEY&&e.key==4){
    if(e.control&KG_MOD_SHIFT){auto_draft^=1;last_second=e.seconds;notice=auto_draft?"Draft every 60s":"Automatic drafts off";}
    else draft_save(1);
   }
   else if(e.type==KG_KEY&&e.key==17)draft_show(0);
   else if(command==605){mode=7;drag=mark=0;}
   else if(e.type==KG_KEY&&e.key==6)search_open(0);
   else if(e.type==KG_KEY&&e.key==8&&(e.control&KG_MOD_CTRL))search_open(1);
   else if(e.type==KG_KEY&&e.key==20)recover_open();
   else if(e.type==KG_KEY&&e.key==282){if(!find_text.length)search_open(0);else search_next();}
   else if(command==601||(e.type==KG_KEY&&e.key==14))quit=request(2);
   else if(e.type==KG_KEY&&(e.key==16647||(e.key==15&&(e.control&KG_MOD_SHIFT)))){drag=mark=0;open_another=1;perform(3);}
   else if(command==602||(e.type==KG_KEY&&e.key==15))quit=request(3);
   else if(command==603||(e.type==KG_KEY&&e.key==19))quit=save(0);
   else if(command==604||(e.type==KG_KEY&&e.key==23))quit=save(1);
   else if(e.type==KG_KEY){notice=0;edit_key(e.key,e.control);index_lines(1);}
   else if(e.type==KG_DOUBLE_CLICK&&kw_inside((KwRect){8,40,(int)cols*cell_width,(int)rows*line_height},e.x,e.y)){
    KeVersion *v=ke_view(&doc);unsigned a=hit(&e),b=a;
    if(a<v->n&&(unsigned char)v->text[a]>' '){
     unsigned start=0;
     for(unsigned pos=0;pos<a;){
      unsigned next=kt_next(v->text,v->n,pos);
      if((unsigned char)v->text[pos]<=' ')start=next;
      pos=next;
     }
     a=start;while(b<v->n&&(unsigned char)v->text[b]>' ')b=kt_next(v->text,v->n,b);
    }
    ke_select(&doc,a,b);drag=0;
   }else if(e.type==KG_MOUSE||e.type==KG_POINTER||e.type==KG_WHEEL){
    editor_scroll.r=(KwRect){(int)kg_width()-28,40,20,(int)rows*line_height};editor_scroll.total=line_count;editor_scroll.rows=rows;editor_scroll.top=top;
    if(kw_scroll(&editor_scroll,&e)){top=editor_scroll.top;drag=0;}
    else if(!(e.key&1))drag=0;
    else if(drag){ke_select(&doc,ke_view(&doc)->anchor,hit(&e));}
    else if(e.type==KG_MOUSE&&kw_inside((KwRect){8,40,(int)cols*cell_width,(int)rows*line_height},e.x,e.y)){unsigned at=hit(&e);ke_select(&doc,mark?ke_view(&doc)->anchor:at,at);drag=1;}

   }
  }else if(mode==1||mode==3)quit=picker_event(0,&dirty);
  if(dirty&&!quit){int error=draw();if(error!=-22&&error<0){editor_stats.error=-error;break;}dirty=error==-22;editor_stats.frames++;}
  k32_wait(K32_WAIT_TIME,16);
 }
 if(mode==1||mode==3)kp_close(&picker);
 if(mode==6)kr_close(&recovery);
 kg_sheet_close(&sheet);
 return kg_close()?3:0;
}
