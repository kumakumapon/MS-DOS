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

/* Use the existing eight-pixel margins for larger task buttons. The
 * command strip stays 32 pixels and switches sides with the taskbar. */
int shell_status_y(const Scene *s){return s->task_top?s->height-32:0;}
Rect shell_taskbar(const Scene *s){
 int h=s->task_large?40:32;
 return (Rect){0,s->task_top?0:s->height-h,s->width,h};
}
Rect notice_button(const Scene *s){
 int compact=s->width==640&&dos_slots(s)==4;
 return (Rect){compact?s->width-128:280,shell_status_y(s)+2,44,28};
}
Rect resident_button(const Scene *s){
 Rect bar=shell_taskbar(s);
 return (Rect){92,bar.y,52,bar.h};
}
/* Minimized roots remain resident, even on another workspace. Purely
 * switching desktops must not register every other window as minimized. */
int shell_resident(const Scene *s,unsigned *count){
 int top=0;
 unsigned n=0;
 for(int i=s->slots+1;i>=0;i--){
  int id=s->order[i];
  if(id<2||!s->window[id].open||!(s->window[id].hidden&1)||!s->task[id-2].graphical)continue;
  if(!top)top=id;
  n++;
 }
 if(count)*count=n;
 return top;
}
void shell_badge_damage(Scene *s){
 scene_damage(s,notice_button(s));
 if(shell_resident(s,0))scene_damage(s,resident_button(s));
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
 shell_badge_damage(s);
 if(s->shell_page==SHELL_NOTICES){
  if(s->shell_selected+1<s->notice_count)s->shell_selected++;
  if(s->shell_selected>=s->shell_top+SHELL_ROWS)s->shell_top++;
  scene_damage(s,shell_panel(s));
 }
}
