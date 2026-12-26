static void free_terminal_pair(unsigned first){
 for(unsigned i=first;i<first+2;i++){discard_video(i);tasks[i].terminal_valid=0;}
 k32_free(tasks[first].terminal_pair);tasks[first].terminal_pair=0;
}
static void release_dos_tables(void){
 while(scene.dynamic>4){
  unsigned first=scene.dynamic-2;
  for(unsigned i=first;i<scene.dynamic;i++)if(!views[i].kind&&(views[i].state||scene.window[i+2].open))return;
  if(k32_call(GUI_CAPACITY,5,0))return;
  scene.dynamic=first;free_terminal_pair(first);
 }
}
static void reclaim(void);
static void launch_app(int act,const char *document){
 /* An app can finish between GUI timer events. Decide from the monitor's
  * current state rather than rejecting an available slot from the cache. */
 refresh();
 release_dos_tables();
 unsigned id=0;
 while(id<(unsigned)scene.slots&&(views[id].state==1||views[id].state==2||views[id].state==3||(views[id].state==4&&!views[id].owned)))id++;
 if(id==(unsigned)scene.slots){
  int grown=scene.dynamic&&id<K386_SLOT_LIMIT?reserve_windows(id+1):-16;
  if(!grown)grown=k32_call(GUI_CAPACITY,1,0);
  if(grown<0){
   if(grown==-8)reclaim();
   scene.action_result=grown;scene_damage(&scene,scene.window[0].r);
   scene_notice_set(&scene,grown==-8?GN_NO_MEMORY:GN_SLOTS_FULL);return;
  }
  sync_windows();
  if(id>=(unsigned)scene.slots)return;
 }
 const ShellApp *app=shell_app(act);if(!app)return;
 const char *path=document?document:app->command;
 for(unsigned i=0;i<128;i++){tasks[id].path[i]=path[i];if(!path[i])break;}
 tasks[id].error=session_command(id,GS_CREATE,0);scene.action_result=tasks[id].error;
 tasks[id].resume=!tasks[id].error&&resume_launch;
 if(!tasks[id].error){shell_record_launch(&scene,act);scene_focus(&scene,id+2);}
 else {
  scene_damage(&scene,scene.window[0].r);
  scene_notice_set(&scene,tasks[id].error==-2?GN_APP_MISSING:tasks[id].error==-8?GN_NO_MEMORY:GN_START_FAILED);
 }
 /* On refusal, release the speculative client page and host view.
  * Reclaim consults the monitor and will not trim a live peer. */
 refresh();
 if(scene.action_result==-8)reclaim();
}
static int open_using(const ShellDocument *d,const ShellApp *app){
 if(!app||!(app->types&(d->bitmap?2:1))||!shell_valid_document(d))return -22;
 char command[64];const char *program=app->command;unsigned n=0;
 while(*program)command[n++]=*program++;
 command[n++]=' ';command[n++]='@';command[n++]=d->volume?'A'+d->volume-1:'-';command[n++]=' ';
 for(unsigned i=0;i<KG_RECENT_PATH;i++){
  char ch=d->path[i];command[n++]=ch;
  if(!ch){scene.action_result=-16;launch_app(app->action,command);return scene.action_result;}
 }
 return -22;
}
static int launch_document(const ShellDocument *d){
 const ShellApp *app=shell_default(&scene,d->bitmap);
 if(app)return open_using(d,app);
 if(registry_handler(d->bitmap,1)){shell_choose(&scene,d);return 0;}
 return open_using(d,registry_handler(d->bitmap,0));
}
static void launch_recent(void){
 const ShellDocument *d=shell_document(&scene,scene.document_index);
 if(d&&shell_valid_document(d))launch_document(d);
}
enum { PINS_MAGIC=0x3150474b };
static void load_pins(void){
 u32 data[2]={0};
 pins_available=layout_available&&!kg_state_read(KG_PINS_FILE,data,sizeof data,&pins_revision);
 if(pins_available&&data[0]==PINS_MAGIC)shell_restore_settings(&scene,data[1]);
}
static void save_pins(void){
 if(!pins_available)return;
 u32 data[]={PINS_MAGIC,shell_settings(&scene)},hash=2166136261u;
 int e=k32_io_save(KG_PINS_FILE,data,sizeof data,&pins_revision);
 if(e>=0){
  for(unsigned i=0;i<sizeof data;i++)hash=(hash^((const u8 *)data)[i])*16777619u;
  pins_revision=(K32Revision){1,sizeof data,hash};
 }else scene_notice_set(&scene,GN_LAYOUT_SAVE_FAILED);
}
static void load_history(void){
 ShellHistory saved={0};
 history_available=!kg_state_read(KG_HISTORY_FILE,&saved,sizeof saved,&history_revision);
 if(!history_available||!history_revision.exists)return;
 history_available=shell_restore_history(&scene,&saved);
}
static void save_history(void){
 if(!scene.history_dirty||!history_available)return;
 ShellHistory saved={.version=1,.recent_apps=scene.history.recent_apps};
 for(unsigned i=0;i<saved.recent_apps;i++)saved.app_recent[i]=scene.history.app_recent[i];
 for(unsigned i=0;i<scene.history.document_count;i++){
  ShellDocument *doc=&scene.history.documents[i];
  if(!doc->volume)saved.documents[saved.document_count++]=*doc;
 }
 int e=k32_io_save(KG_HISTORY_FILE,&saved,sizeof saved,&history_revision);
 if(e>=0){
  u32 hash=2166136261u;const u8 *p=(const u8 *)&saved;
  for(unsigned i=0;i<sizeof saved;i++)hash=(hash^p[i])*16777619u;
  history_revision=(K32Revision){1,sizeof saved,hash};
  scene.history_dirty=0;
 }else scene_notice_set(&scene,GN_HISTORY_SAVE_FAILED);
}
static void collect_history(void){
 const volatile KgRecentDocument *docs=shared.legacy.documents;
 for(;;){
  unsigned serial=~0u,index=KG_RECENT_COUNT;
  for(unsigned i=0;i<KG_RECENT_COUNT;i++)if(docs[i].serial>history_serial&&docs[i].serial<serial){
   serial=docs[i].serial;index=i;
  }
  if(index==KG_RECENT_COUNT)return;
  ShellDocument doc={.volume=docs[index].volume,.bitmap=docs[index].bitmap};
  char destination[KG_RECENT_PATH];
  for(unsigned i=0;i<KG_RECENT_PATH;i++){doc.path[i]=docs[index].path[i];destination[i]=docs[index].destination[i];}
  if(docs[index].serial!=serial)return;
  history_serial=serial;
  if(destination[0]){if(shell_follow_move(&scene,doc.path,destination))save_history();}
  else shell_accept_document(&scene,&doc);
 }
}
static void follow_cursor(unsigned id){
 int cell=preferences.large?16:8;
 GuiWindow *w=&scene.window[id+2];int cols=(w->r.w-16)/cell,rows=(w->r.h-104)/(cell*2);
 int x=scene.task[id].scroll_x,y=scene.task[id].scroll_y;
 if((int)views[id].column<x)x=views[id].column;
 if((int)views[id].column>=x+cols)x=(int)views[id].column-cols+1;
 if((int)views[id].row<y)y=views[id].row;
 if((int)views[id].row>=y+rows)y=(int)views[id].row-rows+1;
 if(x!=scene.task[id].scroll_x||y!=scene.task[id].scroll_y){scene.task[id].scroll_x=x;scene.task[id].scroll_y=y;scene_damage(&scene,w->r);}
}
static void begin_run(unsigned id){
 tasks[id].editing=1;tasks[id].length=0;tasks[id].path[0]=0;
 GuiWindow *w=&scene.window[id+2];scene_damage(&scene,(Rect){w->r.x+8,w->r.y+70,w->r.w-16,72});
}
/* Never evict authoritative frames or live CPU contexts. Closed tail
 * windows can return to the inline table without allocating memory. */
static void reclaim(void){
 release_dos_tables();
 while(evict_canvas()){}
 free_video_scratch();
 unsigned i=0;
 while(i<child_capacity&&!children[i].id)i++;
 if(i==child_capacity&&child_capacity>CHILD_INITIAL)(void)resize_layers(OWNER_CAPACITY,CHILD_INITIAL);
 unsigned base=info.features&GUI_FOUR_SLOTS?4:2,keep=scene.slots;
 if(scene.dynamic){
  while(keep>base&&!views[keep-1].state&&!scene.window[keep+1].open&&!clients[keep-1].token)keep--;
  if(keep<scene.dynamic&&keep%2)keep++;
  if(keep<(unsigned)scene.slots&&k32_call(GUI_CAPACITY,3,keep)==(int)keep){
   for(i=keep;i<scene.dynamic;i+=2)if(i>=4)free_terminal_pair(i);
   if(capture>keep)capture=0;
   if(closing_slot>keep)closing_slot=0;
   for(i=keep;i<(unsigned)scene.slots;i++){
    /* A disappearing owner may have published a surface before the first
     * complete frame. Never lose its allocations when moving the table. */
    drop_child_owner(i);discard_video(i);
    discard_pixels(image_pixels[i]);discard_pixels(extra_pixels[i]);
    images[i]=extra_images[i]=(KgImage){0};
    views[i]=(GuiSessionView){0};clients[i]=(KgRequest){0};
    tasks[i]=(TaskState){0};
    scene.task[i].task_group=scene.task[i].space_of=scene.task[i].placement=0;
   }
   scene_trim(&scene,keep);
  }
 }
 /* Shrink after a large release without invalidating a live view on failure. */
 unsigned target=scene.slots<=4?4:(unsigned)scene.slots;
 if(scene.window!=scene.inline_window&&(target==4||target*2<=scene.reserved_windows-2))
  (void)resize_windows(target);
 scene_damage(&scene,(Rect){0,0,info.width,info.height});
}
/* Only the desktop receives package authority. Hold the exact state shown
 * at confirmation so an intervening disk change cannot be acknowledged. */
static K32Io packages[PKG_COUNT];
static void scan_packages(void){
 static unsigned present;
 for(unsigned i=0;i<PKG_COUNT;i++){
  K32Io r={.version=1,.size=sizeof r,.operation=K32_IO_PACKAGE,.offset=i};
  /* An extended distribution catalog keeps precedence over optional IDs. */
  scene.package[i]=0;
  if(!registry_available(i)||k32_io(&r)<0)continue;
  packages[i]=r;scene.package[i]=r.exists;
  /* A failed rescan does not constitute removal. Keep existing pins and
   * history until we can read the installed state again. */
  present=(present&~(1u<<i))|((r.exists&1)<<i);
 }
 registry_packages(present);
}
static int change_package(void){
 unsigned i=scene.package_index;
 if(i>=PKG_COUNT||!scene.package[i])return -22;
 refresh();
 const char *program=registry_package(i)->command;
 for(int id=0;id<scene.slots;id++){
  if(!views[id].state||views[id].state>3)continue;
  unsigned j=0;
  while(program[j]&&program[j]==views[id].program[j])j++;
  if(!program[j]&&!views[id].program[j])return -16;
 }
 K32Io r=packages[i];r.flags=scene.package_operation;
 return k32_io(&r);
}
static void manage_packages(int apply){
 int result=apply?change_package():0;
 scan_packages();
 unsigned pins=scene.app_pins;
 shell_restore_settings(&scene,shell_settings(&scene));
 if(pins!=scene.app_pins)save_pins();
 unsigned count=0;
 for(unsigned i=0;i<scene.history.recent_apps;i++){
  unsigned slot=scene.history.app_recent[i];
  if(registry_at(slot))scene.history.app_recent[count++]=slot;
 }
 if(count!=scene.history.recent_apps){
  scene.history.recent_apps=count;scene.history_dirty=1;save_history();
 }
 scene.action_result=result;
 scene.package_result=result<0?result:apply&&!scene.package[scene.package_index]&&scene.package_operation!=3?-5:apply;
 shell_packages(&scene);
}
static unsigned key_modifiers;
static void action(int act){
 unsigned id=scene.slot;
 int new_dos=act==ACT_MORE_DOS;
 if(act==ACT_NOTICE_INPUT)return;
 if(act==ACT_PACKAGES||act==ACT_PACKAGE_CHANGE){manage_packages(act==ACT_PACKAGE_CHANGE);return;}
 if(act==ACT_RECLAIM){refresh();reclaim();return;}
 if(act==ACT_TASK_RECOVER){
  refresh();
  if(id>=(unsigned)scene.slots||scene.task[id].task_generation!=scene.task_expected||views[id].state!=4)return;
  int e=session_command(id,GS_RECOVER,0);
  scene.action_result=tasks[id].error=e;
  if(e)scene_notice_set(&scene,e==-2?GN_APP_MISSING:e==-8?GN_NO_MEMORY:GN_START_FAILED);
  else {tasks[id].editing=tasks[id].resume=0;scene_focus(&scene,id+2);}
  refresh();return;
 }
 if(act==ACT_MORE_DOS){
  refresh();
  unsigned n=scene.dynamic?scene.dynamic:(unsigned)scene.slots;
  for(id=0;id<K386_DOS_LIMIT;id++)if(id>=(unsigned)scene.slots||(!views[id].state&&!scene.window[id+2].open&&!clients[id].token))break;
  if(id==K386_DOS_LIMIT||(id>=n&&!scene.dynamic)){scene_notice_set(&scene,GN_SLOTS_FULL);return;}
  while(id>=n){
   GuiTerminalView *pair=n>=4?desktop_alloc(2*sizeof *pair):0;
   if((n>=4&&!pair)||reserve_windows(n+2)||k32_call(GUI_CAPACITY,n,0)<0){
    if(pair)k32_free(pair);
    reclaim();scene_notice_set(&scene,GN_NO_MEMORY);return;
   }
   sync_windows();
   if(pair)tasks[n].terminal_pair=pair;
   scene.dynamic=n+=2;refresh();scene_damage(&scene,(Rect){0,0,info.width,info.height});
  }
  scene.slot=id;scene_focus(&scene,id+2);act=ACT_NEW;
 }
 if(act==ACT_PIN_CHANGED){save_pins();return;}
 if(act==ACT_HISTORY_CHANGED){save_history();return;}
 if(act==ACT_OPEN_WITH){
  open_using(&scene.pending_document,shell_app(scene.pending_action));return;
 }
 if(act==ACT_OPEN_RECENT){launch_recent();return;}
 if(act>=ACT_CALCULATOR){launch_app(act,0);return;}
 if(act==ACT_START||act==ACT_STOP){
  scene.action_result=k32_call(GUI_PROOF,act==ACT_START?1:2,0);
  if(scene.shell_page==SHELL_TASKS)scene_damage(&scene,shell_panel(&scene));
  scene_notice_set(&scene,scene.action_result<0?GN_WORKER_FAILED:act==ACT_START?GN_WORKERS_STARTED:GN_WORKERS_STOPPED);
  refresh();return;
 }
 if(act<ACT_NEW)return;
 if(act==ACT_SCROLL){tasks[id].following=0;return;}
 if(act==ACT_RUN){begin_run(id);return;}
 int was_editing=tasks[id].editing,old_error=tasks[id].error;
 if(act==ACT_KEY&&tasks[id].editing){
  unsigned k=scene.key;int n=tasks[id].length;
  if(k==27)tasks[id].editing=0;
  else if(k==8&&n)tasks[id].path[--n]=0;
  else if(k>=32&&k<=126&&n<127){tasks[id].path[n++]=k;tasks[id].path[n]=0;}
  else if(k==13&&n){
   tasks[id].error=session_command(id,GS_CREATE,0);
   if(!tasks[id].error)tasks[id].editing=0;
   else scene_notice_set(&scene,tasks[id].error==-2?GN_APP_MISSING:GN_SESSION_FAILED);
  }
  tasks[id].length=n;
  scene_damage(&scene,scene.window[id+2].r);
 }else if(act==ACT_NEW){
  if(!views[id].state&&!clients[id].token){
   const char *p="KSH.EXE";for(int i=0;i<8;i++)tasks[id].path[i]=p[i];
   tasks[id].error=session_command(id,GS_CREATE,0);
   if(new_dos&&tasks[id].error==-8){
    scene_close(&scene,id+2);refresh();reclaim();scene_notice_set(&scene,GN_NO_MEMORY);return;
   }
   if(tasks[id].error)scene_notice_set(&scene,tasks[id].error==-2?GN_APP_MISSING:GN_SESSION_FAILED);
  }
 }else {
  unsigned op=act==ACT_KEY?GS_KEY:act==ACT_END?GS_END:act==ACT_PAUSE?GS_PAUSE:act==ACT_RESUME?GS_RESUME:GS_RESTART;
  if(act==ACT_KEY&&scene.task[id].graphical){
   if(clients[id].token){KgEvent event={.type=KG_KEY,.key=scene.key,.control=scene.key==KG_MENU_KEY?0:key_modifiers};tasks[id].error=client_event(id,&event);}
  }else tasks[id].error=session_command(id,op,scene.key);
  if(act==ACT_KEY&&!scene.task[id].graphical)tasks[id].following=3;
  if(act==ACT_RESTART&&!tasks[id].error)scene.task[id].scroll_x=scene.task[id].scroll_y=0;
 }
 /* Enter in the desktop Run field is not a keystroke to the child. If a fast
  * child already printed, following its cursor here would scroll the newly
  * opened terminal away from its initial viewport. */
 refresh();if(act==ACT_KEY&&!was_editing&&!tasks[id].editing&&!scene.task[id].graphical)follow_cursor(id);
 GuiWindow *w=&scene.window[id+2];
 if(act==ACT_KEY&&!was_editing&&!tasks[id].editing){
  if(old_error!=tasks[id].error)scene_damage(&scene,(Rect){w->r.x,w->r.y+w->r.h-32,w->r.w,32});
 }else if(act==ACT_KEY&&tasks[id].editing)scene_damage(&scene,(Rect){w->r.x+8,w->r.y+70,w->r.w-16,72});
 else scene_damage(&scene,w->r);
}
static void input_focus(void){
 unsigned id=scene.active>=2?(unsigned)scene.active-2:0;
 unsigned on=0;
 if(scene.shell_page||(!scene.active&&(scene.help||scene.launcher_focus)))on=2;
 else if(scene.active>=2&&scene.window[scene.active].open&&!scene.window[scene.active].hidden)on=tasks[id].editing?2:views[id].owned?1:0;
 session_command(id,GS_FOCUS,on);
}
