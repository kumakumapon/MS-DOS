#include "window-ui.h"
#include "text.h"

void kg_document_file(const char *app,const char *name,const char *work_path){
 int caps=kg_capabilities();
 if(caps<0||!(caps&KG_CAP_CHROME_INPUT))return;
 char title[32];
 unsigned n=kt_prefix(app,k32_len(app),sizeof title-1);
 kg_transport_copy(title,app,n);
 if(name[0]&&n+3<sizeof title){
  title[n++]=' ';title[n++]='/';title[n++]=' ';
  unsigned bytes=kt_prefix(name,k32_len(name),sizeof title-n-1);
  kg_transport_copy(title+n,name,bytes);n+=bytes;
 }
 title[n]=0;kg_window_file_title(title,work_path);
}
void kg_document_title(const char *app,const char *name){
 kg_document_file(app,name,0);
}
void kg_sheet_close(KgSheet *s){
 if(s->id)kg_window_destroy(s->id);
 s->id=s->view=0;
}
void kg_sheet_target(const KgSheet *s){
 if(s->id)kg_frame_target(s->id,s->width,s->height);
}
void kg_sheet_show(KgSheet *s,unsigned view,unsigned kind,const char *title,unsigned width,unsigned height){
 if(s->view!=view)kg_sheet_close(s);
 if(!s->capability){
  int caps=kg_capabilities();
  s->capability=caps>=0&&(caps&(KG_CAP_WINDOWS|KG_CAP_DRAW_V2))==(KG_CAP_WINDOWS|KG_CAP_DRAW_V2)?2:1;
 }
 if(s->capability==1)return;
 if(!s->id){
  /* Reserve the client encoder before publishing a visible child. */
  if(kg_frame_target(0,width,height)<0)return;
  kg_frame_default();
  KgWindowSpec spec={.kind=kind,.x=24,.y=38,.width=width,.height=height};
  unsigned length=kt_prefix(title,k32_len(title),sizeof spec.title-1);
  kg_transport_copy(spec.title,title,length);
  int id=kg_window_create(&spec);if(id<0)return;
  s->id=id;s->view=view;s->width=width;s->height=height;
 }
 kg_sheet_target(s);
}
int kg_sheet_event(KgSheet *s,KgEvent *e){
 unsigned window=kg_event_window();
 if(!window)return 1;
 if(window!=s->id)return 0;
 if(e->type==KG_RESIZE){s->width=e->width;s->height=e->height;}
 if(e->type==KG_WINDOW_DISMISSED){
  s->id=s->view=0;
  *e=(KgEvent){.type=KG_KEY,.key=27,.seconds=e->seconds};
 }
 return 1;
}
