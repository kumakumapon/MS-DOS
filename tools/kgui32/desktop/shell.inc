static unsigned available_slots;
static void sample_memory(int timer){
 GuiStatus next;
 if(k32_call(GUI_STATUS,(u32)&next,sizeof next)){
  next.largest_kib=~0u;
  if(k32_call(GUI_STATUS,(u32)&next,GUI_STATUS_V1_BYTES))return;
 }
 if(next.free_kib<1024&&desktop_status.free_kib>=1024&&desktop_status.free_kib!=~0u&&!exit_pending)reclaim();
 trim_canvases(next.free_kib,next.largest_kib,timer);
 if(next.free_kib!=~0u&&gui_state.fragment_kib>gui_state.peak_gap)gui_state.peak_gap=gui_state.fragment_kib;
 gui_state.uptime_magic=0x3155474b;
 int block=k32_call(GUI_CAPACITY,7,0);
 unsigned dos=block<0?~0u:(unsigned)block,empty=0;
 for(int i=0;i<scene.slots;i++)empty+=!views[i].state&&!clients[i].token&&!scene.window[i+2].open;
 if(available_slots!=empty||dos!=gui_state.dos_largest_kib||next.free_kib!=desktop_status.free_kib||
    next.largest_kib!=desktop_status.largest_kib){
  available_slots=empty;
  if(scene.shell_page==SHELL_TASKS)scene_damage(&scene,(Rect){190,94,48,204});
 }
 unsigned estimate=shell_app_room(&next,dos,empty,scene.dynamic?K386_SLOT_LIMIT-scene.slots:0);
 if(scene.shell_page==SHELL_TASKS&&(dos!=gui_state.dos_largest_kib||estimate!=gui_state.estimated_apps||
    next.free_kib!=desktop_status.free_kib||next.largest_kib!=desktop_status.largest_kib))
  scene_damage(&scene,(Rect){16,298,568,54});
 if(next.minutes!=desktop_status.minutes||next.date!=desktop_status.date||
    next.free_kib!=desktop_status.free_kib||next.volume!=desktop_status.volume)scene_damage(&scene,status_rect);
 desktop_status=next;
 gui_state.memory_magic=0;
 gui_state.xms_free_kib=next.free_kib;gui_state.xms_largest_kib=next.largest_kib;
 gui_state.dos_largest_kib=dos;gui_state.estimated_apps=estimate;
 gui_state.memory_magic=0x314d474b;
}
static void memory_number(int x,int y,unsigned value){
 if(value==~0u)text(x,y,"--",ink());else number(x,y,value,ink());
}
static void draw_memory(void){
 if(scene.timeline){
  unsigned id=shell_item(&scene,scene.shell_selected);
  unsigned need=id<(unsigned)scene.slots&&views[id].state&&views[id].kind==1?shell_image_need(tasks[id].memory):~0u;
  text(316,304,"Gap KiB",ink());memory_number(380,304,desktop_status.largest_kib==~0u?~0u:gui_state.fragment_kib);
  text(440,304,"Need ~KiB",ink());memory_number(520,304,need);
 }
 else{
  ui_label(320,304,"96 KiB apps (est.) +",ink());
  memory_number(496,304,gui_state.estimated_apps);
 }
 ui_label(16,334,"DOS max",ink());memory_number(86,334,gui_state.dos_largest_kib);text(116,334,"KiB",ink());
 ui_label(160,334,"XMS max/free",ink());memory_number(276,334,desktop_status.largest_kib);
 text(320,334,"/",ink());memory_number(334,334,desktop_status.free_kib);text(380,334,"KiB",ink());
 unsigned share=shell_block_share(&desktop_status);
 box(416,338,120,9,hairline());
 if(share!=~0u){
  if(share)box(416,338,share*120/100,9,accent());
  number(548,334,share,ink());text(572,334,"%",ink());
 }else text(548,334,"--",ink());
}
static void draw_process(unsigned id,int y){
 const SceneSlot *t=scene.task+id;
 const KpStatus *p=&t->proc;
 const GuiSessionView *v=views+id;
 if(!v->state){
  if(t->reason){
   text(328,y,t->reason==2?"Fault":t->reason==6?"Ended":"Exit",ink());
   number(400,y,v->exit_code,ink());
  }
  return;
 }
 const char *state=v->state==4?"Fault":v->state==3?"Paused":p->wait==34?"Child wait":
  p->wait==36?"IPC full":p->wait==37?"IPC wait":p->wait==39?"Pipe read":
  p->wait==40?"Pipe write":t->idle_samples>=3?"No CPU":v->state==2?"Waiting":"Running";
 text(322,y,state,ink());
 if(p->token){
  text(322,y+16,"I/O",ink());number(354,y+16,p->bytes,ink());
  if(p->messages){text(419,y+16,"IPC",ink());number(448,y+16,p->messages,ink());}
 }
 if(t->task_generation&&v->state!=4)button(476,y+2,104,t->priority==0?"Low":t->priority==2?"High":"Normal");
}
static void draw_shell(void){
 if(!scene.shell_page)return;
 Rect r=shell_panel(&scene);if(!in_clip(r))return;
 keycap(r,panel(),ink());
 box(r.x,r.y,r.w,26,accent());
 Rect close=shell_close(&scene);
 chrome_icon(close.x+10,close.y+5,KG_ICON_CLOSE,16,color(7));
 const char *title=scene.shell_page==SHELL_DESKTOP?"Desktop":scene.shell_page==SHELL_TASKS?"Task manager":scene.shell_page==SHELL_END?(scene.task_fault?"Recover app?":"End task?"):scene.shell_page==SHELL_NOTICES?"Notifications":
  scene.shell_page==SHELL_PACKAGES?"HDD packages":scene.shell_page==SHELL_PACKAGE_CONFIRM?"Confirm change":
  scene.shell_page==SHELL_APPS?"App manager":scene.shell_page>=SHELL_TXT?"Default / tap again to clear":
  scene.shell_page==SHELL_OPEN?"Open with":scene.shell_page==SHELL_KUMA?"Kuma":scene.shell_page==SHELL_SEARCH?"Find apps":scene.shell_page==SHELL_SWITCH?"Switch windows":scene.shell_page==SHELL_RECENT?"Recent items":scene.shell_page==SHELL_REBOOT?"Restart computer":"About KGUI32";
 ui_label(r.x+8,r.y+5,title,color(7));
 if(scene.shell_page==SHELL_SWITCH){draw_switcher();return;}
 if(scene.shell_page==SHELL_APPS)desktop_button((Rect){160,34,116,26},KU("Packages P"),DESKTOP_BUTTON_SECONDARY);
 if(scene.shell_page==SHELL_KUMA)desktop_button((Rect){140,34,136,26},KU("Desktop D"),DESKTOP_BUTTON_SECONDARY);
 if(scene.shell_page==SHELL_DESKTOP){
  if(scene.active>=2)desktop_button((Rect){138,34,140,26},KU(scene.space?"Move to 1":"Move to 2"),DESKTOP_BUTTON_SECONDARY);
  static const char *const labels[]={"0 Restore","1 Maximize","2 Left","3 Right","4 Top left","5 Top right","6 Lower left","7 Lower right","8 Screen BMP","9 Window BMP"};
  for(unsigned i=0;i<10;i++){
   Rect b=desktop_choice(i);
   int enabled=desktop_enabled(&scene,i);
   keycap(b,enabled?paper():panel(),hairline());
   if(i<8){
    int x=b.x+7,y=b.y+13;
    box(x,y,26,18,hairline());
    box(x+1,y+1,24,16,paper());
    box(x+(i==0?5:i>=2&&(i&1)?14:2),y+(i==0?4:i>=6?10:2),
        i==0?16:i>=2?10:22,i==0?10:i>=4?6:14,enabled?accent():hairline());
   }
   text(b.x+(i<8?36:10),b.y+14,KU(labels[i]),enabled?ink():hairline());
  }
  return;
 }
 if(scene.shell_page==SHELL_ABOUT){
  ui_label(20,76,"KGUI32 32-bit protected desktop",ink());
  ui_label(20,102,info.bpp==2?"Cirrus 800x600 RGB565":"PEGC 640x400 indexed",ink());
  ui_label(20,130,"Alt+arrows: place window",ink());
  ui_label(20,154,"Alt+F4: close / Esc: back",ink());return;
 }
 unsigned count=shell_count(&scene);
 unsigned scale=1024;
 if(scene.shell_page==SHELL_TASKS){
  ui_label(20,67,"CPU ms / Memory KiB",ink());
  if(count>SHELL_ROWS){
   char page[8];task_ratio(page,1+scene.shell_top/SHELL_ROWS,1+(count-1)/SHELL_ROWS);
   text(180,67,page,ink());
  }
  desktop_button((Rect){156,34,132,26},KU(scene.timeline?"Live H":"History H"),DESKTOP_BUTTON_SECONDARY);
  desktop_button((Rect){320,34,110,26},KU("Test CPU"),DESKTOP_BUTTON_SECONDARY);
  desktop_button((Rect){438,34,102,26},KU("Stop test"),DESKTOP_BUTTON_SECONDARY);
  for(int j=0;j<scene.slots;j++)if(views[j].state){
   if(tasks[j].memory>scale)scale=tasks[j].memory;
   if(scene.timeline)for(unsigned k=0;k<tasks[j].meter.count;k++)
    if(tasks[j].meter.memory[k]>scale)scale=tasks[j].meter.memory[k];
  }
  desktop_button((Rect){16,298,120,28},KU("New DOS D"),DESKTOP_BUTTON_SECONDARY);
  desktop_button((Rect){144,298,148,28},KU("Free RAM M"),DESKTOP_BUTTON_SECONDARY);
  draw_memory();
  button(322,62,124,scene.tree?"Meters P":"Tree P");
  if(scene.tree)ui_label(470,67,"Priority +",ink());
  else{text(452,67,"KiB max",ink());number(518,67,scale,ink());}
 }
 if(scene.shell_page==SHELL_END){
  unsigned id=scene.task_target;
  number(20,67,id+1,ink());
  int current=scene.task[id].task_generation==scene.task_expected;
  text(48,67,current?views[id].program:KU("Ended"),ink());
  if(current&&scene.task_fault){ui_label(178,67,"Faulted",ink());number(250,67,views[id].fault,ink());}
 }
 if(scene.shell_page==SHELL_KUMA){button(16,62,92,"Recent");button(112,62,120,"Restart");button(236,62,76,"Manage");}
 if(scene.shell_page==SHELL_PACKAGES){
  const char *message=scene.package_result==-16?"Close this app first":scene.package_result<0?"Failed. Check HDD and retry":
   scene.package_result?"Package changes saved":package_count()==2&&!(scene.package[0]|scene.package[1])?"Requires a package HDD":"Choose a package";
  ui_label(18,68,message,ink());
  if(count==2){ui_label(20,190,"Manage apps on this HDD",ink());ui_label(20,216,"Ctrl+K finds installed apps",ink());}
 }else if(scene.shell_page==SHELL_PACKAGE_CONFIRM){
  const ShellApp *app=registry_package(scene.package_index);
  text(20,68,ku_language?app->japanese:app->name,ink());
  text(180,68,app->command,ink());
  PackageEntry *p=registry_external(scene.package_index-PKG_COUNT);
  if(p){
   K32Package *m=&p->meta;
   text(20,90,"APPS  KGP > EXE",ink());number(165,90,m->bytes,ink());text(233,90,"bytes",ink());
   text(20,112,"v",ink());number(32,112,m->installed,ink());text(118,112,">",ink());number(134,112,m->version,ink());
   text(222,112,"ABI",ink());number(258,112,m->abi,ink());
   ui_label(20,136,"Install trusted files only",ink());
  }else ui_label(20,106,"Work files will be kept",ink());
 }
 if(scene.shell_page>=SHELL_APPS){
  button(16,62,49,"All");button(67,62,49,"TXT");button(118,62,49,"BMP");button(169,62,49,"CSV");
  box(19+51*(scene.shell_page-SHELL_APPS),89,43,3,accent());
 }
 if(scene.shell_page==SHELL_NOTICES)ui_label(20,67,count?"Tap to mark as read":"No notifications",ink());
 if(scene.shell_page==SHELL_SEARCH){
  keycap((Rect){16,62,204,28},paper(),hairline());
  unsigned start=scene.shell_length>23?scene.shell_length-23:0;
  text(22,68,scene.shell_query+start,ink());
  box(22+8*(scene.shell_length-start),67,2,18,ink());
  if(!count)ui_label(20,103,"No matching apps",ink());
 }
 else if(scene.shell_page==SHELL_RECENT)ui_label(20,count?66:102,count?"Del: forget selected":"Nothing opened yet",ink());
 else if(scene.shell_page==SHELL_REBOOT)ui_label(20,66,"Review unsaved changes first",ink());
 if(count>SHELL_ROWS)button(224,62,88,"Next page");
 for(unsigned i=0;i<SHELL_ROWS&&i+scene.shell_top<count;i++){
  unsigned at=i+scene.shell_top;Rect row=shell_row(i);
  if(scene.shell_page==SHELL_PACKAGE_CONFIRM)row.y+=68;
  int item=shell_item(&scene,at);
  const char *label=shell_label(&scene,at);
  if(scene.shell_page==SHELL_PACKAGES){
   unsigned flags=package_flags(&scene,at);
   const ShellApp *app=registry_package(at);
   int focus=at==scene.shell_selected;
   u32 fg=focus?color(7):ink();
   keycap(row,focus?accent():paper(),hairline());
   text(row.x+8,row.y+8,ku_language?app->japanese:app->name,fg);
   const char *status=(flags&64)?"Invalid package":(flags&12)?"Recovery":(flags&16)?"Update available":(flags&1)?"Installed":flags?"Available":"Unavailable";
   ui_label(180,row.y+8,status,fg);continue;
  }
  if(scene.shell_page==SHELL_PACKAGE_CONFIRM&&at==1&&(package_flags(&scene,scene.package_index)&13)!=1)continue;
  if(scene.shell_page==SHELL_TASKS){
   int active=at==scene.shell_selected;
   at=item;
   if(at>=(unsigned)scene.slots)continue;
   GuiSessionView *v=&views[at];
   u32 fg=active?color(7):ink();
   keycap((Rect){16,row.y,222,32},active?accent():paper(),hairline());
   number(20,row.y,at+1,fg);
   unsigned depth=scene.tree?scene.task[at].tree_depth:0;
   if(depth){
    text(45,row.y,"+",fg);number(54,row.y,scene.task[at].proc.parent_slot+1,fg);
   }
   text(depth?82:46,row.y,v->state?v->program:KU("Free"),fg);
   if(v->state){
    if(!scene.tree&&scene.window[at+2].open)text(145,row.y,((const char*[]){"D1","D2","D3","D4"})[scene.task[at].space_of],fg);
    if(!scene.tree)ui_label(169,row.y,v->state==1?"Running":v->state==2?"Waiting":v->state==3?"Stopped":"Faulted",fg);
    if(!scene.tree&&!scene.window[at+2].open&&v->counter){
     text(20,row.y+16,"#",fg);number(34,row.y+16,v->counter,fg);
    }else{
     text(20,row.y+16,"CPU",fg);
     number(50,row.y+16,v->cpu_ticks/3072*10+v->cpu_ticks%3072*10/3072,fg);
    }
    if(!scene.tree){
    TaskMeter *m=&tasks[at].meter;
    int y=row.y+12;
    if(scene.timeline){
     box(328,y-9,80,24,paper());box(456,y-9,120,24,paper());
     for(unsigned k=0;k<m->count;k++){
      unsigned j=(m->next+TASK_SAMPLES-1-k)%TASK_SAMPLES;
      int cpu=m->load[j]*22/100,mem=(m->memory[j]*23+scale-1)/scale;
      if(m->load[j]!=255)box(404-4*k,y+14-cpu,3,1+cpu,accent());
      if(mem)box(570-6*k,y+15-mem,5,mem,ink());
     }
    }else{
     box(328,y,80,9,hairline());box(456,y,120,9,hairline());
     if(tasks[at].memory)box(456,y,(tasks[at].memory*120+scale-1)/scale,9,ink());
    }
    if(m->valid&&m->generation==v->generation){
     if(!scene.timeline&&m->percent)box(328,y,(m->percent*80+99)/100,9,accent());
     number(414,y-4,m->percent,ink());
    }else text(414,y-4,"--",ink());
    }
    text(121,row.y+16,"KiB",fg);
    number(151,row.y+16,tasks[at].memory,fg);
    if(!scene.tree&&v->kind==1&&tasks[at].memory){
     unsigned room=shell_image_room(&desktop_status,gui_state.dos_largest_kib,available_slots,
        scene.dynamic?K386_SLOT_LIMIT-scene.slots:0,tasks[at].memory);
     if(room!=~0u){text(192,row.y+16,"+",fg);number(201,row.y+16,room,fg);}
    }
   }
   if(scene.tree)draw_process(at,row.y);
   if(scene.task[at].task_generation)button(246,row.y+2,64,v->state==4?"Retry":"End");
   continue;
  }
  if(scene.shell_page==SHELL_NOTICES){
   unsigned note=scene.notices[at];
   button(246,row.y+2,64,"Delete");row.w=222;
   int focused=at==scene.shell_selected;
   keycap(row,focused?accent():paper(),hairline());
   u32 fg=focused?color(7):ink();
   if(!(note&128))box(row.x+4,row.y+12,6,7,fg);
   const char *msg=KU(notice_labels[note&127]);
   unsigned n=kt_prefix(msg,k32_len(msg),25);
   char line[26];for(unsigned j=0;j<n;j++)line[j]=msg[j];line[n]=0;
   text(row.x+14,row.y+(msg[n]?0:8),line,fg);
   if(msg[n])text(row.x+14,row.y+16,msg+n,fg);
   continue;
  }
  if(scene.shell_page==SHELL_APPS||scene.shell_page==SHELL_SEARCH||(scene.shell_page==SHELL_RECENT&&shell_document(&scene,item))){
   button(246,row.y+2,64,shell_pinned(&scene,item)?"Unpin":"Pin");row.w=222;
  }
  if(scene.shell_page==SHELL_END&&at<=scene.task_fault)row.w=222;
  if(scene.shell_page==SHELL_RECENT){button(174,row.y+2,64,"Forget");row.w=150;}
  const ShellApp *entry=scene.shell_page==SHELL_SEARCH||scene.shell_page==SHELL_RECENT||scene.shell_page>=SHELL_OPEN?shell_app(item):0;
  label=entry?(ku_language?entry->japanese:entry->name):KU(label);
  int selected=at==scene.shell_selected;
  keycap(row,selected?accent():paper(),selected?accent():hairline());
  int app=(scene.shell_page==SHELL_SEARCH||scene.shell_page==SHELL_APPS)&&!preferences.large;
  if(app)app_icon(row.x+6,row.y+4,item,KG_ICON_WINDOW);
  int left=app?36:10;
  if(scene.shell_page>=SHELL_TXT){
   text(row.x+6,row.y+8,entry==shell_default(&scene,scene.shell_page-SHELL_TXT)?"[x]":"[ ]",selected?color(7):ink());
   left=36;
  }
  char clipped[48];unsigned n=kt_prefix(label,k32_len(label),(row.w-left-4)/(preferences.large?16:8));
  for(unsigned j=0;j<n;j++)clipped[j]=label[j];
  clipped[n]=0;
  u32 fg=selected?color(7):ink();
  if(preferences.large)text_double(row.x+left,row.y,clipped,fg);
  else text(row.x+left,row.y+8,clipped,fg);
 }
}
static void draw_desktop_status(void){
 int y=status_rect.y;
 unsigned hour=desktop_status.minutes/60%24,min=desktop_status.minutes%60;
 char clock[]={"00:00"};
 char suffix[2]={0};
 if(preferences.time){suffix[0]=hour>=12?'P':'A';hour=hour%12;if(!hour)hour=12;}
 two_digits(clock,hour);two_digits(clock+3,min);
 char slots[8];task_ratio(slots,desktop_slots,scene.slots);
 text(96,y,clock,color(7));text(136,y,suffix,color(7));
 char ime[5]="IME-";
 if((desktop_ime&3)==KG_IME_ROMAJI){ime[0]='R';ime[1]='O';ime[2]='M';}
 if((desktop_ime&3)==KG_IME_KANA){ime[0]='J';ime[1]='I';ime[2]='S';}
 if(desktop_ime==KG_IME_OFF){ime[0]='O';ime[1]='F';ime[2]='F';}
 if(desktop_ime&KG_IME_COMPOSING)ime[3]='*';
 else if(desktop_ime&KG_IME_CANDIDATES)ime[3]='+';
 text(148,y,ime,color(9));text(185,y,slots,color(7));
 unsigned date=desktop_status.date,year=date>>16,month=date>>8&255,day=date&255;
 char label[16]="----/--/--";
 if(date){
  if(preferences.date==2){
   two_digits(label,day);label[2]='/';two_digits(label+3,month);label[5]='/';
   two_digits(label+6,year/100);two_digits(label+8,year);
  }else{
   two_digits(label,year/100);two_digits(label+2,year);
   label[4]=label[7]=preferences.date?'/':'-';two_digits(label+5,month);two_digits(label+8,day);
  }
 }
 text(96,y+16,label,color(7));
 if(desktop_status.free_kib!=~0u){
  two_digits(label,desktop_status.free_kib/1024);label[2]='M';label[3]=0;
  text(184,y+16,desktop_status.free_kib<10240?label+1:label,color(9));
 }else text(184,y+16,"--",color(9));
 text(216,y+16,"Vol",color(9));
 if(desktop_status.volume==100)text(244,y+16,"100%",color(7));
 else if(desktop_status.volume!=~0u){
  two_digits(label,desktop_status.volume);label[2]='%';label[3]=0;
  text(244,y+16,desktop_status.volume<10?label+1:label,color(7));
 }else text(244,y+16,"--",color(7));
 for(unsigned i=0;i<2;i++){
  int x=228+i*26,fill=drive_lamps&(1u<<i)?tone(KG_GOLD):tone(KG_STEEL);
  box(x+1,y+12,4,6,fill);box(x,y+13,6,4,fill);
  text(x+7,y,i?"HD":"FD",color(i==layout_available?7:9));
 }
}
static void update_status(const GuiEvent *event){
 unsigned slots=0;
 for(int i=0;i<scene.slots;i++)slots+=views[i].owned&&views[i].state>0&&views[i].state<4;
 unsigned ime=scene.active>=2&&clients[scene.active-2].token?(unsigned)clients[scene.active-2].event.x:0;
 if(slots!=desktop_slots||ime!=desktop_ime){desktop_slots=slots;desktop_ime=ime;scene_damage(&scene,status_rect);}
 if(event->type!=GUI_TIMER){
  /* Opening Task manager and using Free RAM must not show a stale sample. */
  if(scene.shell_page==SHELL_TASKS&&(event->type==GUI_KEY||event->type==GUI_BUTTON))sample_memory(0);
  return;
 }
 int counters=k32_call(GUI_DISK_ACTIVITY,0,0);
 if(counters>=0){
  unsigned lights=drive_lamps;
  for(unsigned i=0;i<2;i++){
   unsigned count=(unsigned)counters>>(16*i)&0x7fff;
   if(count!=drive_counts[i]){drive_counts[i]=count;drive_last[i]=event->ticks;lights|=1u<<i;}
   else if(((event->ticks-drive_last[i])&0xffffff)>=153600)lights&=~(1u<<i);
  }
  if(lights!=drive_lamps){drive_lamps=lights;scene_damage(&scene,(Rect){224,status_rect.y,52,18});}
 }
 if(((event->ticks-desktop_clock_poll)&0xffffff)<307200)return;
 desktop_clock_poll=event->ticks;
 trim_idle_tail();
 sample_memory(1);
}
static void bar_button(int x,int width,const char *label,int icon,int selected,int bottom){
 Rect bar=bottom?shell_taskbar(&scene):(Rect){0,status_rect.y,scene.width,32};
 int y=bar.y+(bar.h-32)/2;
 Rect r={x,bar.y+3,width,bar.h-6};
 if(!in_clip(r))return;
 unsigned hc=preferences.theme==KG_THEME_CONTRAST;
 u32 fill=hc?color(selected?7:0):tone(selected?KG_BLUE:KG_STEEL);
 u32 fg=hc&&selected?color(0):color(7);
 if(hc)keycap(r,fill,color(7));else pad(r,fill);
 if(icon>=0){chrome_icon(x+9,y+8,icon,16,hc?fg:tone(icon==KG_ICON_BEAR?KG_GOLD:KG_CYAN));x+=22;width-=22;}
 label=KU(label);
 Rect saved=clip;clip=intersect(clip,(Rect){x,y,width,32});
 text(x+(width-(int)k32_len(label)*8)/2,y+8,label,fg);clip=saved;
}

static void draw_command_bar(void){
  box(0,status_rect.y,info.width,32,preferences.theme==KG_THEME_CONTRAST?color(0):tone(KG_NIGHT));
  Rect kuma=shell_button(&scene);bar_button(kuma.x,kuma.w,"Kuma",KG_ICON_BEAR,1,0);draw_desktop_status();
  int dos=dos_slots(&scene);
  for(int i=0;i<dos;i++){
   char label[]="DOS 1";label[4]+=i;
   if(dos==2)bar_button(info.width-312+i*92,84,i?"New DOS 2":"New DOS 1",-1,0,0);
   else bar_button(info.width-360+i*56,52,label,-1,0,0);
  }
  Rect b=notice_button(&scene);
  if(b.x==280)bar_button(info.width-128,120,"Exit to DOS",-1,0,0);
  else bar_button(info.width-80,72,"DOS",-1,0,0);
  unsigned unread=shell_unread(&scene);
  char badge[]="!00";two_digits(badge+1,unread);
  bar_button(b.x,b.w,badge,-1,!!unread,0);
}
static void draw_taskbar(void){
 Rect bar=shell_taskbar(&scene);
 if(!in_clip(bar))return;
 int bottom=bar.y+bar.h;
 box(0,bar.y,bar.w,bar.h,preferences.theme==KG_THEME_CONTRAST?color(0):tone(KG_NIGHT));
 unsigned residents;
 int resident=shell_resident(&scene,&residents);
 for(int i=0;i<2;i++){
  int active=scene.active==i&&scene.window[i].open&&!scene.window[i].hidden;
  int width=i?66:resident?82:136;
  bar_button(6+i*146,width,i?"System":"Welcome",i||resident?-1:KG_ICON_BEAR,active,1);
  if(active)box(10+146*i,bottom-4,width-8,DESKTOP_ACTIVE_MARKER_HEIGHT,color(6));
 }
 Rect tray=resident_button(&scene);
 if(resident&&in_clip(tray)){
  char count[4];unsigned digits=task_digits(count,residents);
  unsigned hc=preferences.theme==KG_THEME_CONTRAST;
  Rect r={tray.x,tray.y+3,tray.w,tray.h-6};
  if(hc)keycap(r,color(0),color(7));else pad(r,tone(KG_TEAL));
  chrome_icon(tray.x+5,tray.y+(tray.h-16)/2,window_icon(resident-2),16,color(7));
  text(tray.x+36-4*digits,tray.y+(tray.h-16)/2,count,color(7));
  if(shell_unread(&scene))box(tray.x+18,tray.y+4,6,6,hc?color(7):tone(KG_GOLD));
 }
 unsigned occupied=0;
 for(int slot=0;slot<scene.slots;slot++)
  if(scene.window[slot+2].open)occupied|=1u<<scene.task[slot].space_of;
 for(unsigned i=0;i<4;i++){
  bar_button(221+i*20,18,((const char*[]){"1","2","3","4"})[i],-1,scene.space==i,1);
  if(occupied&(1u<<i))box(224+i*20,bottom-5,12,DESKTOP_ACTIVE_MARKER_HEIGHT,color(6));
 }
 int step=scene_task_step(&scene);
 for(int i=0;i<scene.slots;i++)if(scene.window[i+2].open&&scene.task[i].space_of==scene.space){
  unsigned group=scene.task[i].task_group;
  if(group&&group!=(unsigned)i+1)continue;
  char label[8]="DOS ";task_digits(label+4,i+1);
  const char *name=scene.task[i].graphical?clients[i].title:label;
  int active=task_active(&scene,i);
  if(!in_clip((Rect){300+task_position(&scene,i)*step,bar.y,step,bar.h}))continue;
  if(step<=8){
   box(300+task_position(&scene,i)*step,bar.y+4,step,bar.h-8,active?color(6):color(8));continue;
  }
  char grouped[40],short_name[4];
  int icon=step>=104?(int)window_icon(i):-1;
  if(step<80){
   task_digits(short_name,i+1);
   const char *digits=short_name;
   unsigned cols=(step-8)/8,len=k32_len(digits);
   if(cols<len){box(300+task_position(&scene,i)*step,bar.y+4,step-3,bar.h-8,active?color(6):color(8));continue;}
   unsigned n=kt_prefix(name,k32_len(name),cols-len);
   unsigned j=0;
   while(*digits)grouped[j++]=*digits++;
   for(unsigned k=0;k<n;k++)grouped[j++]=name[k];
   grouped[j]=0;name=grouped;
  }else if(group){
   unsigned count=0;for(int j=0;j<scene.slots;j++)count+=group==scene.task[j].task_group;
   if(count>1){
    const ShellApp *app=window_app(i);
    if(app)name=ku_language?app->japanese:app->name;
    unsigned cols=(step-18-(icon>=0?22:0))/8,n=kt_prefix(name,k32_len(name),cols>5?cols-5:0);
    for(unsigned j=0;j<n;j++)grouped[j]=name[j];
    grouped[n++]=' ';grouped[n++]='x';task_digits(grouped+n,count);
    name=grouped;
   }
  }
  int x=300+task_position(&scene,i)*step;
  bar_button(x,step-4,name,icon,active,1);
  if(scene.above==i+2)box(x+2,bar.y+3,step-8,3,tone(KG_GOLD));
  if(active)
   box(x+4,bottom-5,step-12,DESKTOP_ACTIVE_MARKER_HEIGHT,color(6));
 }
}
