#include "ime-field.h"
int kw_ime_commit(KwInput *field,KiIme *ime){
 char text[KI_TEXT+1];
 int bytes=ki_commit_text(ime,text);
 if(bytes<=0)return 1;
 if(!kw_insert(field,text,(unsigned)bytes)){
  ime->note="Field limit / input kept";
  return 1;
 }
 ki_clear(ime);
 return 2;
}
/* Return 2 after an edit, 1 when consumed, 0 for navigation or a shortcut. */
int kw_ime_key(KwInput *field,KiIme *ime,const KgEvent *e,const KiDictionary *system,const KiDictionary *user,unsigned rows){
 if(e->type!=KG_KEY)return 0;
 if(ki_active(ime)&&e->key==13)return kw_ime_commit(field,ime);
 if(ime->selecting&&rows&&e->key>='1'&&e->key<='9'){
  unsigned offset=e->key-'1',i=ime->selected/rows*rows+offset;
  if(offset<rows&&i<ime->count)ime->selected=i;
  return 1;
 }
 if(ki_key_event(ime,e->key,e->control,system,user,0))return 1;
 return kw_input(field,e);
}
