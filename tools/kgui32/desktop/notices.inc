static char capture_name[12];
static const char *const notice_labels[]={
  [GN_SLOTS_FULL]="No free app slot. End a session.",
  [GN_START_FAILED]="App could not start. Try again.",
  [GN_APP_MISSING]="App missing. Check the boot disk.",
  [GN_WORKERS_STARTED]="CPU workers started.",
  [GN_WORKERS_STOPPED]="CPU workers stopped.",
  [GN_WORKER_FAILED]="Worker action failed. Check the slots.",
  [GN_SESSION_FAILED]="Session failed. Check the command.",
  [GN_APP_FAULTED]="App fault. Open Task manager to retry.",
  [GN_LAYOUT_SAVE_FAILED]="Window layout could not be saved.",
  [GN_HISTORY_SAVE_FAILED]="Recent items could not be saved.",
  [GN_DOCUMENT_PIN_LIMIT]="Unpin a document before adding another.",
  [GN_CAPTURE]="BMP saved in Work",
  [GN_CAPTURE_FAILED]="BMP save failed. Check Work space.",
  [GN_SAVED]="Saved successfully.",
  [GN_SAVE_FAILED]="Save failed. Check the app.",
  [GN_COPIED]="Copy completed.",
  [GN_COPY_FAILED]="Copy failed. Check the app.",
  [GN_CANCELLED]="Operation cancelled.",
  [GN_NO_MEMORY]="Not enough memory to start the app."
 };
static void draw_notice(void){
 if(!scene.notice)return;
 Rect r=scene_notice_rect(&scene);
 int success=scene.notice==GN_CAPTURE||scene.notice==GN_WORKERS_STARTED||scene.notice==GN_WORKERS_STOPPED||scene.notice==GN_SAVED||scene.notice==GN_COPIED||scene.notice==GN_CANCELLED;
 style_box(r.x,r.y,r.w,r.h,DESKTOP_COLOR_PAPER);
 style_outline(r.x,r.y,r.w,r.h,1,DESKTOP_COLOR_BORDER);
 style_box(r.x,r.y,DESKTOP_SPACE_SMALL,r.h,success?DESKTOP_COLOR_SUCCESS:DESKTOP_COLOR_DANGER);
 style_label(r.x+DESKTOP_SPACE_LARGE,r.y+(r.h-16)/2,KU(notice_labels[scene.notice]),DESKTOP_COLOR_INK);
 if(scene.notice==GN_CAPTURE)style_label(r.x+300,r.y+(r.h-16)/2,capture_name,DESKTOP_COLOR_INK);
 style_label(r.x+r.w-DESKTOP_SPACE_LARGE,r.y+(r.h-16)/2,"x",DESKTOP_COLOR_INK);
}
