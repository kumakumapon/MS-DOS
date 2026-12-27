#include "shell-ui.h"

/* Keep the 8-byte KGUIPINS record. Older desktops only set bits 0..11. */
_Static_assert(SHELL_APP_LIMIT<=20,"two five-bit defaults above the pin mask");
const ShellApp *shell_default(const Scene *s,unsigned bitmap){
 if(bitmap>2)return 0;
 const ShellApp *app=registry_at((unsigned)s->preferred[bitmap]-1);
 return app&&(app->types&(1u<<bitmap))?app:0;
}
unsigned shell_settings(const Scene *s){
 return s->app_pins|((s->preferred[0]<=SHELL_APP_LIMIT?s->preferred[0]:0)<<20)|((s->preferred[1]<=SHELL_APP_LIMIT?s->preferred[1]:0)<<25);
}
void shell_restore_settings(Scene *s,unsigned data){
 s->app_pins=0;
 for(unsigned i=0;i<SHELL_APP_LIMIT;i++)if(registry_at(i))s->app_pins|=data&(1u<<i);
 for(unsigned i=0;i<2;i++){
  s->preferred[i]=(data>>(20+5*i))&31;
  if(!shell_default(s,i))s->preferred[i]=0;
 }
}

Rect notice_button(const Scene *s){
 int compact=s->width==640&&dos_slots(s)==4;
 return (Rect){compact?s->width-128:280,2,44,28};
}
unsigned shell_unread(const Scene *s){
 unsigned count=0;
 for(unsigned i=0;i<s->notice_count;i++)count+=!(s->notices[i]&128);
 return count;
}
void shell_notice(Scene *s,unsigned kind){
 if(s->notice_count<NOTICE_LIMIT)s->notice_count++;
 for(unsigned i=s->notice_count-1;i;i--)s->notices[i]=s->notices[i-1];
 s->notices[0]=kind;
 scene_damage(s,notice_button(s));
 if(s->shell_page==SHELL_NOTICES){
  if(s->shell_selected+1<s->notice_count)s->shell_selected++;
  if(s->shell_selected>=s->shell_top+SHELL_ROWS)s->shell_top++;
  scene_damage(s,shell_panel(s));
 }
}
