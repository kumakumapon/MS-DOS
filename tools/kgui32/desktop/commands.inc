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
  if(!grown){
   void *frame=desktop_alloc(4096);
   grown=k32_call(GUI_CAPACITY,1,(u32)frame);
   if(grown<0&&frame){
    k32_free(frame);frame=0;
    if(grown==-22)grown=k32_call(GUI_CAPACITY,1,0);
   }
   if(grown>0&&frame){frame_page[grown-1]=frame;gui_state.xms_slots++;}
  }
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
 unsigned before=k32_call(GUI_TICKS,0,0);
 tasks[id].error=session_command(id,GS_CREATE,0);scene.action_result=tasks[id].error;
 unsigned cost=((unsigned)k32_call(GUI_TICKS,0,0)-before)&0xffffff;
 gui_state.launch_count++;
 if(cost>gui_state.launch_max)gui_state.launch_max=cost;
 tasks[id].resume=tasks[id].error?0:resume_launch;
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
 if(!app||!shell_valid_document(d)||!(app->types&(1u<<d->bitmap)))return -22;
 char command[64];const char *program=app->command;unsigned n=0;
 while(*program)command[n++]=*program++;
 command[n++]=' ';command[n++]='@';command[n++]=d->volume?'A'+d->volume-1:'-';command[n++]=' ';
 for(unsigned i=0;i<KG_RECENT_PATH;i++){
  char ch=d->path[i];command[n++]=ch;
  if(!ch){scene.action_result=-16;launch_app(app_action(app),command);return scene.action_result;}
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
/* KGP1 is preserved until a nonlegacy pin or handler is selected. KGP2
 * stores IDs, never the scan order of files in the FAT directory. */
enum { PINS_MAGIC=0x3150474b, PINS_V2=0x3250474b };
static u32 *pin_buffer(void){return k32_alloc(4096);}
static void load_pins(void){
 if(!layout_available)return;
 unsigned data[2]={0};
 int e=kg_state_read(KG_PINS_FILE,data,sizeof data,&pins_revision);
 if(!e){
  pins_available=!pins_revision.exists||data[0]==PINS_MAGIC;
  if(pins_available)shell_restore_settings(&scene,data[1]);
  return;
 }
 if(e!=-22||k32_io_revision(KG_PINS_FILE,0,&pins_revision)<0)return;
 unsigned bytes=pins_revision.length;
 if(bytes<20||bytes>4096||bytes%4)return;
 u32 *buf=pin_buffer();if(!buf)return;
 if(!kg_state_read(KG_PINS_FILE,buf,bytes,&pins_revision)&&buf[0]==PINS_V2){
  pins_available=1;shell_restore_settings(&scene,buf[1]);
  for(unsigned i=0;i<3;i++){
   unsigned j=registry_find(buf[2+i]);
   if(buf[2+i]&&j>=SHELL_APP_LIMIT&&registry_at(j)){
    scene.preferred[i]=j+1;
    if(!shell_default(&scene,i))scene.preferred[i]=0;
   }
  }
  for(unsigned i=5;i<bytes/4;i++){
   unsigned j=registry_find(buf[i]);
   PackageEntry *p=registry_external(j-SHELL_APP_LIMIT);
   if(p&&registry_at(j))p->pinned=1;
  }
 }
 k32_free(buf);
}
static void save_pins(void){
 if(!pins_available)return;
 u32 *buf=pin_buffer();if(!buf){scene_notice_set(&scene,GN_NO_MEMORY);return;}
 unsigned n=5;
 buf[0]=PINS_V2;buf[1]=shell_settings(&scene);
 for(unsigned i=0;i<3;i++)buf[i+2]=scene.preferred[i]>SHELL_APP_LIMIT?registry_key(scene.preferred[i]-1):0;
 for(unsigned j=SHELL_APP_LIMIT;j<registry_limit();j++)
  if(registry_at(j)&&registry_external(j-SHELL_APP_LIMIT)->pinned)buf[n++]=registry_key(j);
 if(n==5&&!buf[2]&&!buf[3]&&!buf[4]){n=2;buf[0]=PINS_MAGIC;}
 int e=k32_io_save(KG_PINS_FILE,buf,n*4,&pins_revision);
 if(e>=0){
  u32 hash=2166136261u;
  for(unsigned i=0;i<n*4;i++)hash=(hash^((const u8 *)buf)[i])*16777619u;
  pins_revision=(K32Revision){1,n*4,hash};
 }else scene_notice_set(&scene,GN_LAYOUT_SAVE_FAILED);
 k32_free(buf);
}
static void load_history(void){
 ShellHistory saved={0};
 history_available=!kg_state_read(KG_HISTORY_FILE,&saved,sizeof saved,&history_revision);
 if(!history_available||!history_revision.exists)return;
 if(saved.version==2&&saved.recent_apps<=SHELL_MRU){
  unsigned n=0;
  for(unsigned i=0;i<saved.recent_apps;i++){
   unsigned slot=registry_find(saved.app_recent[i]);
   if(registry_at(slot))saved.app_recent[n++]=slot;
  }
  saved.version=1;saved.recent_apps=n;
 }
 history_available=shell_restore_history(&scene,&saved);
}
static void save_history(void){
 if(!scene.history_dirty||!history_available)return;
 ShellHistory saved={.version=1,.recent_apps=scene.history.recent_apps};
 for(unsigned i=0;i<saved.recent_apps;i++){
  saved.app_recent[i]=registry_key(scene.history.app_recent[i]);
  if(saved.app_recent[i]>=SHELL_APP_LIMIT)saved.version=2;
 }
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
/* A quiet desktop can return the unused conventional client pages
 * without purging the live raster cache. The driver rechecks ownership. */
static void trim_owners(int idle){
 unsigned i;
 unsigned base=info.features&GUI_FOUR_SLOTS?4:2,keep=scene.slots;
 if(scene.dynamic){
  while(keep>base&&!views[keep-1].state&&!scene.window[keep+1].open&&!clients[keep-1].token)keep--;
  if(idle&&keep<scene.dynamic)keep=scene.dynamic;
  if(keep<scene.dynamic&&keep%2)keep++;
  if(keep<(unsigned)scene.slots&&k32_call(GUI_CAPACITY,3,keep)==(int)keep){
   for(i=keep;i<scene.dynamic;i+=2)if(i>=4)free_terminal_pair(i);
   if(capture>keep)capture=0;
   if(closing_slot>keep)closing_slot=0;
   for(i=keep;i<(unsigned)scene.slots;i++){
    /* A disappearing owner may have published a surface before the first
     * complete frame. Never lose its allocations when moving the table. */
    drop_child_owner(i);discard_video(i);
    if(frame_page[i]){k32_free(frame_page[i]);frame_page[i]=0;gui_state.xms_slots--;}
    discard_pixels(image_pixels[i]);discard_pixels(extra_pixels[i]);
    images[i]=extra_images[i]=(KgImage){0};
    views[i]=(GuiSessionView){0};clients[i]=(KgRequest){0};
    tasks[i]=(TaskState){0};
    scene.task[i].task_group=scene.task[i].space_of=scene.task[i].placement=0;
   }
   if(idle)gui_state.auto_trimmed+=scene.slots-keep;
   scene_trim(&scene,keep);
   if(idle)scene_damage(&scene,(Rect){0,0,info.width,info.height});
  }else if(idle)return;
 }
 /* Shrink after a large release without invalidating a live view on failure. */
 unsigned target=scene.slots<=4?4:(unsigned)scene.slots;
 if(scene.window!=scene.inline_window&&(target==4||target*2<=scene.reserved_windows-2))
  (void)resize_windows(target);
}
/* Only shrink a vacant suffix. Live child IDs and their cache indexes
 * must stay stable. Retain the old allocation if the resize fails. */
static void trim_children(void){
 unsigned n=child_capacity;
 while(n>CHILD_INITIAL){
  unsigned i=n/2;
  while(i<n&&!children[i].id)i++;
  if(i<n)break;
  n/=2;
 }
 if(n<child_capacity)(void)resize_layers(OWNER_CAPACITY,n);
}
static void trim_idle_tail(void){
 static unsigned quiet,video_idle;
 unsigned delay=trim_delay(desktop_status.free_kib,desktop_status.largest_kib,gui_state.dos_largest_kib,scene.slots);
 int safe=!exit_pending&&!scene.shell_page&&!scene.drag&&!scene.resize&&!capture&&!child_capture;
 /* Only drop shared scratch between frames after the last video view disappears. */
 int unused=safe&&(video_stage||video_pixels);
 for(int i=0;unused&&i<scene.slots;i++)if(video_cache[i])unused=0;
 if(idle_tail_ready(&video_idle,unused,2)){
  unsigned pages=(video_stage?(sizeof *video_stage+4095)/4096:0)+(video_pixel_bytes+4095)/4096;
  if(free_video_scratch())gui_state.scratch_pages+=pages;
 }
 if(idle_tail_ready(&quiet,safe&&(scene.dynamic>4||child_capacity>CHILD_INITIAL),delay)){
  release_dos_tables();
  trim_children();
 }
 static unsigned age,tail,generation;
 unsigned last=scene.slots-1;
 if(last!=tail||views[last].generation!=generation){
  age=0;tail=last;generation=views[last].generation;
 }
 if(idle_tail_ready(&age,scene.dynamic&&last>=scene.dynamic&&!views[last].state&&
   !scene.window[last+2].open&&!clients[last].token&&safe,delay)){
  trim_owners(1);
  if((unsigned)scene.slots<=last)gui_state.last_trim_delay=delay;
 }
}
/* Never evict authoritative frames or live CPU contexts. Closed tail
 * windows can return to the inline table without allocating memory. */
static void reclaim(void){
 release_dos_tables();
 while(evict_canvas()){}
 free_video_scratch();
 trim_children();
 trim_owners(0);
 scene_damage(&scene,(Rect){0,0,info.width,info.height});
}
/* Only the desktop receives package authority. Hold the exact state shown
 * at confirmation so an intervening disk change cannot be acknowledged. */
static K32Io packages[PKG_COUNT];
/* Discover the APPS directory once per mounted disk. Refresh statuses
 * before each confirmation without changing a running desktop's actions. */
static void discover_packages(void){
 char *ids=k32_alloc(4096);if(!ids)return;
 K32Io r={.version=1,.size=sizeof r,.operation=K32_IO_PACKAGE,.flags=6,.bytes=4096,.data=(u32)ids};
 int bytes=k32_io(&r);
 if(bytes>0&&bytes<=4096&&!(bytes%8)){
  unsigned n=bytes/8;
  PackageEntry *p=k32_alloc(n*sizeof *p);
  if(p){
   for(unsigned i=0;i<n;i++){
    p[i]=(PackageEntry){0};
    for(unsigned j=0;j<8;j++)p[i].status.name[j]=ids[i*8+j];
    registry_describe(p+i,i);
   }
   registry_publish(p,n);
  }else scene_notice_set(&scene,GN_NO_MEMORY);
 }
 k32_free(ids);
}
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
 for(unsigned i=0;i<package_count()-PKG_COUNT;i++){
  PackageEntry *p=registry_external(i);
  /* Never take over an EXE name reserved by the legacy distribution. */
  if(!registry_available(PKG_COUNT+i))continue;
  K32Package meta={0};
  K32Io r=k32_io_name(K32_IO_PACKAGE,p->status.name);
  r.data=(u32)&meta;r.bytes=sizeof meta;
  if(k32_io(&r)!=(int)sizeof meta){
   if(!(p->status.exists&1))p->status.exists=64;
   continue;
  }
  p->status=r;p->status.data=p->status.bytes=0;p->meta=meta;
  registry_describe(p,i);
 }

}
static int change_package(void){
 unsigned i=scene.package_index;
 if(!package_flags(&scene,i))return -22;
 refresh();
 const char *program=registry_package(i)->command;
 for(int id=0;id<scene.slots;id++){
  if(!views[id].state||views[id].state>3)continue;
  unsigned j=0;
  while(program[j]&&program[j]==views[id].program[j])j++;
  if(!program[j]&&!views[id].program[j])return -16;
 }
 K32Io r=i<PKG_COUNT?packages[i]:registry_external(i-PKG_COUNT)->status;r.flags=scene.package_operation;
 return k32_io(&r);
}
static void manage_packages(int apply){
 int result=apply?change_package():0;
 scan_packages();
 unsigned dirty=0;
 for(unsigned i=0;i<registry_limit();i++)if(!registry_at(i)){
  if(i<SHELL_APP_LIMIT){
   dirty|=scene.app_pins&(1u<<i);scene.app_pins&=~(1u<<i);
  }else{
   PackageEntry *p=registry_external(i-SHELL_APP_LIMIT);
   dirty|=p->pinned;p->pinned=0;
  }
 }
 for(unsigned i=0;i<3;i++)if(scene.preferred[i]&&!shell_default(&scene,i)){
  scene.preferred[i]=0;dirty=1;
 }
 if(dirty)save_pins();
 scene_damage(&scene,(Rect){0,40,48,scene.height-80});
 unsigned count=0;
 for(unsigned i=0;i<scene.history.recent_apps;i++){
  unsigned slot=scene.history.app_recent[i];
  if(registry_at(slot))scene.history.app_recent[count++]=slot;
 }
 if(count!=scene.history.recent_apps){
  scene.history.recent_apps=count;scene.history_dirty=1;save_history();
 }
 scene.action_result=result;
 scene.package_result=result<0?result:apply&&!package_flags(&scene,scene.package_index)&&scene.package_operation!=3?-5:apply;
 shell_packages(&scene);
}
static unsigned key_modifiers;
static void action(int act){
 unsigned id=scene.slot;
 int new_dos=act==ACT_MORE_DOS;
 if(act==ACT_NOTICE_INPUT)return;
 if(act==ACT_PACKAGES||act==ACT_PACKAGE_CHANGE){manage_packages(act==ACT_PACKAGE_CHANGE);return;}
 if(act==ACT_TASK_TREE||act==ACT_TASK_PRIORITY){
  if(act==ACT_TASK_PRIORITY&&id<(unsigned)scene.slots&&views[id].generation==scene.task_expected){
   int e=session_command(id,GS_PRIORITY,65535);
   if(e)scene_notice_set(&scene,GN_SESSION_FAILED);
  }
  tree_sample=0;refresh();return;
 }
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
 if(act==ACT_TRANSFER){launch_app(ACT_FILES,"KGFILES.EXE /LINK");return;}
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
