#include "../sdk/kgui.h"
#include "../sdk/widgets.h"
#include "../sdk/preferences.h"
#include "../sdk/ime.h"
#include "../../k38632/boot-settings.h"
#include "../../k38632/sdk/fs.h"
#include "../../k38632/sdk/libc.h"
#include "ui-settings.h"
#include "dos-settings.h"

enum {S_XMS=510,S_EMS,S_LESS,S_MORE,S_BUFFERS,S_FD98,S_CONFIG,S_AUTO,S_RELOAD,S_CLOSE,S_OK,S_CANCEL,S_PREFS,S_LANG,S_THEME,S_IME,S_APPLY,S_BACK,S_SIZE,S_OPTIONS,S_WALL,S_KEYS,S_SPEED,S_DATE,S_TIME,S_START,S_OPTIONS_BACK,S_SOLID,S_GRID,S_BMP,S_TOP,S_TALL};
typedef struct {u32 magic,version,frames,saved,error,xms,ems,files,buffers,fd98,dirty,ready,control;} SettingsStats;
volatile SettingsStats stats __attribute__((section(".data.gui_stats")))={.magic=0x3253474b,.version=1};
typedef struct {char data[K32_FS_BOOT_LIMIT];unsigned n,hash;int error;} BootFile;
static BootFile boot[2];
static const char *const boot_path[]={"CONFIG.SYS","AUTOEXEC.BAT"};
static KgBootSettings old,next;
static KwPanel controls,confirm_controls;
static unsigned dialog,page,closing;
static KgPreferences prefs,next_prefs;
static K32Revision prefs_revision;
static int prefs_error;
static const char *status;

static unsigned digest(const char *data,unsigned n){
 unsigned h=2166136261u;for(unsigned i=0;i<n;i++)h=(h^(unsigned char)data[i])*16777619u;return h;
}
static int preferences_dirty(void){
 return next_prefs.language!=prefs.language||next_prefs.theme!=prefs.theme||next_prefs.ime!=prefs.ime||next_prefs.large!=prefs.large||
  next_prefs.wallpaper!=prefs.wallpaper||next_prefs.keyboard!=prefs.keyboard||next_prefs.mouse!=prefs.mouse||
  next_prefs.date!=prefs.date||next_prefs.time!=prefs.time||next_prefs.startup!=prefs.startup||next_prefs.taskbar!=prefs.taskbar;
}
static unsigned modified(void){
 return ((next.xms!=old.xms||next.ems!=old.ems||next.files!=old.files||next.buffers!=old.buffers)?1:0)|
  ((next.fd98!=old.fd98)?2:0);
}
static void load(unsigned startup){
 BootFile *f=&boot[startup];
 K32Fs r=k32_fs_request(K32_FS_BOOT_OPEN,boot_path[startup],0);
 f->error=k32_fs(&r);
 if(f->error)return;
 int n=k32_io_read(r.token,f->data,r.length);
 int closed=k32_io_close(r.token);
 if(n<0||(unsigned)n!=r.length||closed<0){f->error=n<0?n:closed<0?closed:-5;return;}
 f->n=(unsigned)n;f->hash=digest(f->data,f->n);
 kg_settings_read(&old,startup,f->data,f->n);
}
static void reload(void){
 load(0);load(1);next=old;
 prefs_error=kg_preferences_load(&prefs,&prefs_revision);next_prefs=prefs;
 stats.error=boot[0].error<0?-boot[0].error:boot[1].error<0?-boot[1].error:0;
 status=stats.error?"Unable to read boot settings":"Changes take effect after reboot";
}
static void save(unsigned startup){
 BootFile *f=&boot[startup];
 if(f->error||!(modified()&(1u<<startup)))return;
 K32Fs r=k32_fs_request(K32_FS_BOOT_WRITE,boot_path[startup],0);
 r.length=f->n;r.hash=f->hash;
 if(startup)r.flags=next.fd98?K32_BOOT_FD98:0;
 else r.flags=kg_settings_config_flags(&next);
 int e=k32_fs(&r);
 if(!e){
  stats.saved++;
  load(startup);
  if(!f->error){
   if(startup)next.fd98=old.fd98;
   else {unsigned fd98=next.fd98;next=old;next.fd98=fd98;}
  }
  if(r.flags)e=1;
 }
 kg_notify(e<0?KG_NOTICE_SAVE_FAILED:KG_NOTICE_SAVED);
 stats.error=e<0?-e:0;
 status=e==1?"Saved / BAK kept":e==0?"Saved / reboot to apply":e==-116?"Boot file changed / reload":
  e==-13?"Boot file is read-only":e==-17||e==-117?"TMP or BAK needs recovery":e==-28?"Disk full / TMP kept":"Boot file save failed";
}
static void button(int x,int y,int w,unsigned id,const char *label,unsigned disabled,unsigned primary){
 int compact=kg_height()<216;
 if(compact)y=28+(y-30)/40*34;
 KwRect r={x,y,w,compact?30:36};
 if(id==S_XMS||id==S_EMS||id==S_FD98)
  kw_choice(&controls,r,id,KU(label),KW_CHECKBOX,id==S_XMS?next.xms:id==S_EMS?next.ems:next.fd98,disabled);
 else kw_add(&controls,r,id,KU(label),primary?KW_PRIMARY:KW_SECONDARY,disabled);
}
/* Both pages use five or four rows, with nested grids for related actions. */
#define CONTROL(code,style,text,off) {.id=(code),.role=(style),.label=(text),.disabled=!!(off)}
#define OPTION(code,style,text) CONTROL(code,style,text,prefs_error)
#define APPLY CONTROL(S_APPLY,KW_PRIMARY,"Apply preferences",prefs_error||!preferences_dirty())
static void preferences_layout(unsigned w,const KwNode *tree,const char *title){
 int h=kg_height(),top=h<216?26:34;
 int bottom=h>=216?194:h-4;
 if(kg_large_text()&&top>=32)kw_readable(8,0,KU(title),w-16,DESKTOP_COLOR_INK);
 else kg_text(8,4,KU(title),DESKTOP_COLOR_INK);
 kw_layout(&controls,(KwRect){8,top,w-16,bottom-top},tree,ku_labels,sizeof ku_labels/sizeof *ku_labels);
 if(h>=216)kw_label(8,198,prefs_error?"Desktop preferences unavailable":status,(w-16)/8,DESKTOP_COLOR_INK);
}
static void draw_options(unsigned w){
 static const char *const speed[]={"Mouse: Normal","Mouse: Slow","Mouse: Fast"};
 static const char *const dates[]={"Date: YYYY-MM-DD","Date: YYYY/MM/DD","Date: DD/MM/YYYY"};
 static const char *const apps[]={"Start: Welcome","Start: Files","Start: Editor","Start: Clock","Start: Calendar","Start: Images","Start: Last session"};
 const KwNode wall[]={
  OPTION(S_WALL,KW_RADIO+(next_prefs.wallpaper==KG_WALL_GRADIENT),"Gradient"),
  OPTION(S_SOLID,KW_RADIO+(next_prefs.wallpaper==KG_WALL_SOLID),"Solid"),
  OPTION(S_GRID,KW_RADIO+(next_prefs.wallpaper==KG_WALL_GRID),"Grid"),
  OPTION(S_BMP,KW_RADIO+(next_prefs.wallpaper==KG_WALL_BMP),KG_WALL_FILE)};
 const KwNode input[]={
  OPTION(S_KEYS,KW_SWITCH+next_prefs.keyboard,next_prefs.keyboard?"Keyboard: US":"Keyboard: JIS"),
  OPTION(S_SPEED,KW_SECONDARY,speed[next_prefs.mouse])};
 const KwNode date[]={
  OPTION(S_DATE,KW_SECONDARY,dates[next_prefs.date]),
  OPTION(S_TIME,KW_SWITCH+next_prefs.time,next_prefs.time?"Time: 12-hour":"Time: 24-hour")};
 const KwNode actions[]={APPLY,CONTROL(S_OPTIONS_BACK,KW_SECONDARY,"Desktop preferences",0)};
 const KwNode rows[]={KW_GRID(4,0,wall),KW_GRID(2,0,input),KW_GRID(2,0,date),
  OPTION(S_START,KW_SECONDARY,apps[next_prefs.startup]),KW_GRID(2,0,actions)};
 const KwNode root=KW_GRID(1,0,rows);
 preferences_layout(w,&root,"Wallpaper and startup");
}
static void draw_preferences(unsigned w){
 const KwNode display[]={
  OPTION(S_LANG,KW_SWITCH+next_prefs.language,next_prefs.language?"Language: Japanese":"Language: English"),
  OPTION(S_THEME,KW_SECONDARY,next_prefs.theme==KG_THEME_DARK?"Display: Dark":next_prefs.theme?"Display: High contrast":"Display: Classic")};
 const KwNode input[]={
  OPTION(S_SIZE,KW_SWITCH+next_prefs.large,next_prefs.large?"Text: Large":"Text: Standard"),
  OPTION(S_IME,KW_SECONDARY,next_prefs.ime==KI_ROMAJI?"Input: Romaji":next_prefs.ime==KI_KANA?"Input: JIS kana":"Input: IME off")};
 const KwNode bar[]={
  OPTION(S_TOP,KW_SECONDARY,next_prefs.taskbar&KG_BAR_TOP?"Taskbar: Top":"Taskbar: Bottom"),
  OPTION(S_TALL,KW_SECONDARY,next_prefs.taskbar&KG_BAR_LARGE?"Bar size: Large":"Bar size: Normal")};
 const KwNode actions[]={APPLY,CONTROL(S_BACK,KW_SECONDARY,"Boot settings",0)};
 const KwNode rows[]={KW_GRID(2,0,display),KW_GRID(2,0,input),KW_GRID(2,0,actions),
  CONTROL(S_OPTIONS,KW_SECONDARY,"Desktop and startup",0),KW_GRID(2,0,bar)};
 const KwNode root=KW_GRID(1,0,rows);
 preferences_layout(w,&root,"Desktop preferences");
}
static void preference_command(unsigned cmd){
 if(cmd==S_LANG&&!prefs_error)next_prefs.language^=1;
 if(cmd==S_THEME&&!prefs_error)next_prefs.theme=(next_prefs.theme+1)%3;
 if(cmd==S_SIZE&&!prefs_error)next_prefs.large^=1;
 if(cmd==S_IME&&!prefs_error)next_prefs.ime=(next_prefs.ime+1)%3;
 if(cmd==S_TOP&&!prefs_error)next_prefs.taskbar^=KG_BAR_TOP;
 if(cmd==S_TALL&&!prefs_error)next_prefs.taskbar^=KG_BAR_LARGE;
 if(cmd==S_OPTIONS){page=2;controls.focus=next_prefs.wallpaper==KG_WALL_BMP?S_BMP:next_prefs.wallpaper==KG_WALL_GRID?S_GRID:next_prefs.wallpaper?S_SOLID:S_WALL;return;}
 if(cmd==S_OPTIONS_BACK){page=1;controls.focus=S_OPTIONS;return;}
 if((cmd==S_WALL||cmd==S_SOLID||cmd==S_GRID||cmd==S_BMP)&&!prefs_error)
  next_prefs.wallpaper=cmd==S_WALL?KG_WALL_GRADIENT:cmd==S_SOLID?KG_WALL_SOLID:cmd==S_GRID?KG_WALL_GRID:KG_WALL_BMP;
 if(cmd==S_KEYS&&!prefs_error)next_prefs.keyboard^=1;
 if(cmd==S_SPEED&&!prefs_error)next_prefs.mouse=(next_prefs.mouse+1)%3;
 if(cmd==S_DATE&&!prefs_error)next_prefs.date=(next_prefs.date+1)%3;
 if(cmd==S_TIME&&!prefs_error)next_prefs.time^=1;
 if(cmd==S_START&&!prefs_error)next_prefs.startup=(next_prefs.startup+1)%KG_APP_COUNT;
 if(cmd==S_APPLY&&!prefs_error&&preferences_dirty()){
  int e=kg_preferences_save(&next_prefs,&prefs_revision);
  if(e>=0){prefs=next_prefs;prefs_error=kg_preferences_load(&prefs,&prefs_revision);kg_preferences_changed();}
  kg_notify(e<0?KG_NOTICE_SAVE_FAILED:KG_NOTICE_SAVED);
  status=e>=0?"Preferences saved / IME for new apps":e==-116?"Desktop preferences changed / reload":"Preference save failed / original kept";
 }
 if(cmd==S_BACK){page=0;controls.focus=S_PREFS;status="Changes take effect after reboot";}
}
enum {D_OPEN=550,D_PREV,D_NEXT,D_ADD,D_BACK,D_ROW,D_ROW2,D_ROW3,D_NAME,D_CPU,D_RAM,D_MODE,D_SAVE,D_RESET,D_CANCEL};
#define DOS_FILE "DOSCFG.TXT"
static DosList programs;
static unsigned char config[DOS_LIMIT],output[DOS_LIMIT];
static unsigned first,adding;
static K32Revision revision;
static K386Profile profile;
static char program[13],labels[3][48],memory[24];
static int config_error;
static const char *message;

static void dos_list(void){
 page=3;first=0;controls.focus=D_ROW;
 config_error=k32_io_revision(DOS_FILE,0,&revision);
 if(!config_error&&revision.length>DOS_LIMIT)config_error=-27;
 if(!config_error&&revision.exists){
  K32Revision read;
  config_error=kg_state_read(DOS_FILE,config,revision.length,&read);
  if(!config_error&&(!read.exists||read.hash!=revision.hash))config_error=-116;
 }
 programs.count=0;
 if(!config_error){
  dos_records(config,revision.length,&programs,0,0,profile);
  dos_add(&programs,"KVTERM.COM");dos_add(&programs,"KSH.EXE");dos_add(&programs,"COUNTER.EXE");
 }
 message=config_error?KU("Cannot read DOSCFG.TXT"):KU("Live memory usage in Tasks (KiB)");
}
static void dos_select(const char *name){
 unsigned n=0;
 while(name[n]){program[n]=name[n];n++;}
 program[n]=0;
 profile=profile_read(config,revision.length,program);
 if(!profile.active)profile=(K386Profile){0,1,8,0};
}
static void dos_command(unsigned cmd){
 if(cmd==D_BACK){page=0;controls.focus=D_OPEN;return;}
 if(cmd==D_CANCEL){page=3;controls.focus=D_ROW;message=KU("Live memory usage in Tasks (KiB)");return;}
 if(config_error)return;
 if(cmd==D_PREV&&first>=3)first-=3;
 if(cmd==D_NEXT&&first+3<programs.count)first+=3;
 if(cmd==D_ADD||(cmd>=D_ROW&&cmd<=D_ROW3&&first+cmd-D_ROW<programs.count)){
  adding=cmd==D_ADD;page=4;
  dos_select(adding?"":programs.names[first+cmd-D_ROW]);
  controls.focus=adding?D_NAME:D_CPU;
  message=KU("Changes apply on next launch");
 }
 if(cmd==D_CPU)profile.priority=(profile.priority+1)%3;
 if(cmd==D_RAM)profile.mib=profile.mib%8+1;
 if(cmd==D_MODE)profile.mode=(profile.mode+1)%4;
 if((cmd==D_SAVE||cmd==D_RESET)&&dos_name(program)){
  K386Profile value=profile;value.active=cmd==D_SAVE;
  int n=dos_records(config,revision.length,0,output,program,value);
  int e=n<0?n:k32_io_save(DOS_FILE,output,(unsigned)n,&revision);
  kg_notify(e<0?KG_NOTICE_SAVE_FAILED:KG_NOTICE_SAVED);
  if(e>=0){dos_list();if(!config_error)message=KU("Saved for next launch");}
  else message=e==-27?KU("DOSCFG.TXT limit: 1023 bytes"):e==-116?KU("File changed. Reopen DOS settings"):KU("Save failed. Original kept");
 }
}
static void dos_key(unsigned c){
 unsigned n=k32_strlen(program);
 if(c>='a'&&c<='z')c-=32;
 if(c==8&&n)program[n-1]=0;
 else if(n<12&&((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.')){
  program[n]=(char)c;program[n+1]=0;
 }else return;
 dos_select(program);
}
static void draw_dos(unsigned w){
 int half=(w-20)/2,third=(w-24)/3;
 const char *const modes[]={"80 x 25","80 x 20","40 x 25","40 x 20"};
 kw_label(8,4,message,(w-16)/8,DESKTOP_COLOR_INK);
 if(page==3){
  for(unsigned i=0;i<3&&first+i<programs.count;i++){
   const char *name=programs.names[first+i];
   K386Profile p=profile_read(config,revision.length,name);
   if(p.active)k32_snprintf(labels[i],48,"%s   CPU %u   %u MiB   %s",name,p.priority,p.mib,modes[p.mode]);
   else k32_snprintf(labels[i],48,"%s   -",name);
   button(8,30+40*i,w-16,D_ROW+i,labels[i],0,0);
  }
  int q=(w-28)/4;
  button(8,150,q,D_PREV,"<",!first,0);
  button(12+q,150,q,D_NEXT,">",first+3>=programs.count,0);
  button(16+q*2,150,q,D_ADD,"New DOS",config_error,1);
  button(20+q*3,150,q,D_BACK,"Back",0,0);
 }else{
  button(8,30,w-16,D_NAME,*program?program:KU("Type NAME.EXE or NAME.COM"),!adding,0);
  button(8,70,half,D_CPU,profile.priority==0?"CPU Low":profile.priority==1?"CPU Normal":"CPU High",0,0);
  k32_snprintf(memory,sizeof memory,"EMS+XMS %u MiB",profile.mib);
  button(12+half,70,half,D_RAM,memory,0,0);
  button(8,110,w-16,D_MODE,modes[profile.mode],0,0);
  button(8,150,third,D_SAVE,"Save",!dos_name(program),1);
  button(12+third,150,third,D_RESET,"Reset",!profile.active,0);
  button(16+2*third,150,third,D_CANCEL,"Cancel",0,0);
 }
}
static int draw(void){
 unsigned w=kg_width(),h=kg_height(),dirty=modified();
 char label[32];
 kw_reset(&controls);
 kg_begin();kg_rect(0,0,w,h,DESKTOP_COLOR_SURFACE);
 if(page>=3)draw_dos(w);
 else if(page==2)draw_options(w);
 else if(page)draw_preferences(w);
 else {
 if(w>=450)kg_label(8,8,"Boot settings / A:",0x20344a);
 kw_add(&controls,(KwRect){(int)w-288,0,104,28},D_OPEN,KU("DOS apps"),KW_SECONDARY,0);
 unsigned half=(w-26)/2;
 button(8,30,half,S_XMS,next.xms?"XMS on":"XMS off",boot[0].error,0);
 button(18+half,30,half,S_EMS,next.ems?"EMS on":"EMS off",boot[0].error||!next.xms,0);
 button(8,70,40,S_LESS,"-",boot[0].error||next.files<=20,0);
 button(52,70,40,S_MORE,"+",boot[0].error||next.files>=60,0);
 k32_snprintf(label,sizeof label,"FILES=%u",next.files);
 if(kg_large_text()&&half>=94+16*k32_len(label)&&h>=216)kg_text_double(100,72,label,0x20344a);
 else kg_text(100,h<216?68:80,label,0x20344a);
 k32_snprintf(label,sizeof label,"BUFFERS=%u",next.buffers);button(18+half,70,half,S_BUFFERS,label,boot[0].error,0);
 button(8,110,half,S_FD98,next.fd98?"FD98 startup on":"FD98 startup off",boot[1].error,0);
 button(18+half,110,half,S_AUTO,"Apply AUTOEXEC",boot[1].error||!(dirty&2),1);
 button(8,150,half,S_CONFIG,"Apply CONFIG",boot[0].error||!(dirty&1),1);
 int quarter=(half-6)/2;
 button(18+half,150,quarter,S_RELOAD,"Reload",0,0);
 button(24+half+quarter,150,quarter,S_CLOSE,"Close",0,0);
 kw_add(&controls,(KwRect){(int)w-180,0,172,28},S_PREFS,KU("Desktop preferences"),KW_SECONDARY,0);
 if(h>=210)kw_label(8,194,status,(w-16)/8,0x20344a);
 }
 if(dialog){
  kg_begin();kg_rect(0,0,w,h,0xb4c2d0);
  unsigned y=(h-136)/2;
  kg_rect(12,y,w-24,136,0xffffff);
  kw_label(24,y+12,dialog==S_CONFIG?(!next.xms?"XMS off may stop KGUI32 after reboot":"EMS on may stop KGUI32 after reboot"):dialog==S_RELOAD?"Discard edits and reload?":"Discard unsaved settings?",(w-40)/8,0x20344a);
  kw_reset(&confirm_controls);
  kw_add(&confirm_controls,(KwRect){24,(int)y+79,114,36},S_OK,KU("OK"),KW_DANGER,0);
  kw_add(&confirm_controls,(KwRect){148,(int)y+79,114,36},S_CANCEL,KU("Cancel"),KW_SECONDARY,0);
 }
 int err=kw_paint(dialog?&confirm_controls:&controls);if(err)return err;
 stats.xms=next.xms;stats.ems=next.ems;stats.files=next.files;stats.buffers=next.buffers;stats.fd98=next.fd98;stats.dirty=dirty;
 stats.ready=(!boot[0].error?1:0)|(!boot[1].error?2:0);
 int e=kg_present();if(!e)stats.frames++;return e;
}
static int command(unsigned cmd){
 stats.control=cmd;
 if(cmd==S_CLOSE||cmd==S_RELOAD){
  if(modified()||preferences_dirty()){dialog=cmd;return 0;}
  if(cmd==S_CLOSE)return 1;
  reload();return 0;
 }
 if(cmd==S_AUTO){save(1);return 0;}
 if(boot[0].error&&cmd!=S_FD98)return 0;
 if(cmd==S_XMS){next.xms=!next.xms;if(!next.xms)next.ems=0;}
 if(cmd==S_EMS&&next.xms)next.ems=!next.ems;
 if(cmd==S_LESS&&next.files>20)next.files=next.files>60?60:next.files-1;
 if(cmd==S_MORE&&next.files<60)next.files=next.files<20?20:next.files+1;
 if(cmd==S_BUFFERS)next.buffers=next.buffers==8?16:8;
 if(cmd==S_FD98&&!boot[1].error)next.fd98=!next.fd98;
 if(cmd==S_CONFIG){if((old.xms&&!next.xms)||(!old.ems&&next.ems))dialog=cmd;else save(0);}
 return 0;
}
int main(void){
 controls.focus=S_XMS;confirm_controls.focus=S_CANCEL;
 if(kg_open("Settings",484,248)<0)return 1;
 if(kg_capabilities()<0||kg_subscribe(KG_INPUT_FLAGS|KG_INPUT_CLOSE|KG_INPUT_MODIFIERS)){kg_close();return 2;}
 reload();int redraw=1,closed=0;
 while(!closed){
  KgEvent e;int got=kg_poll(&e);
  if(got<0)break;
  if(got){
   int action=kw_panel_event(dialog?&confirm_controls:&controls,&e);
   unsigned cmd=action>0?(unsigned)action:0;
   if(e.type==KG_QUIT){
    if(modified()||preferences_dirty()){dialog=S_CLOSE;closing=1;}else closed=1;
   }else if(dialog){
    if(cmd==S_CANCEL||(e.type==KG_KEY&&e.key==27)){if(closing){kg_cancel_close();closing=0;}dialog=0;}
    else if(cmd==S_OK||(e.type==KG_KEY&&(e.key=='y'||e.key=='Y'))){
     unsigned confirm=dialog;dialog=0;
     if(confirm==S_CONFIG)save(0);
     if(confirm==S_RELOAD)reload();
     if(confirm==S_CLOSE)closed=1;
    }
   }else if(page>=3){
    if(e.type==KG_KEY&&e.key==27)cmd=page==3?D_BACK:D_CANCEL;
    if(page==4&&adding&&controls.focus==D_NAME&&e.type==KG_KEY)dos_key(e.key);
    if(cmd)dos_command(cmd);
   }else if(page){
    if(e.type==KG_KEY&&e.key==27)cmd=page==2?S_OPTIONS_BACK:S_BACK;
    if(cmd)preference_command(cmd);
   }else{
    if(cmd==D_OPEN)dos_list();
    if(cmd==S_PREFS||(e.type==KG_KEY&&(e.key=='p'||e.key=='P'))){
     page=1;controls.focus=S_LANG;status="Choose display, input, and language";
    }
    if(e.type==KG_KEY&&e.key==27)cmd=S_CLOSE;
    if(cmd>=S_XMS&&cmd<=S_CLOSE)closed=command(cmd);
   }
   if(!dialog)confirm_controls.focus=S_CANCEL;
   redraw=1;
  }
  if(redraw&&!closed){int e=draw();redraw=e==-22;if(e<0&&!redraw)break;}
  k32_wait(K32_WAIT_TIME,16);
 }
 return kg_close()?3:0;
}
