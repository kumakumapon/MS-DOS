/* Single-line scratchpad. Never replace a pre-existing foreign or stale file. */
#include "../sdk/kgui.h"
#include "ui-notes.h"
#include "../../k38632/sdk/io.h"
#include "../sdk/text.h"
static char NOTE[]="KGNOTES.TXT";
static unsigned slot,automatic,edited;
static void select_note(unsigned i){
 slot=i;NOTE[6]=i?'0'+i:'S';
}
static K32Revision revision;
static char line[41];
static unsigned length,dirty,closing;
static const char *message="Type a note / Ctrl+S saves";
static int load(void){
 int e=k32_io_revision(NOTE,0,&revision);
 if(e<0||revision.length>40)return -1;
 if(!revision.exists)return 0;
 unsigned bytes;int h=k32_io_open(NOTE,0,&bytes);if(h<0)return -1;
 int n=k32_io_read(h,line,40);
 if(k32_io_close(h)<0||n!=(int)revision.length||bytes!=revision.length)return -1;
 unsigned hash=2166136261u;
 if(!kt_valid(line,n,0))return -1;
 for(int i=0;i<n;i++){
  hash=(hash^(unsigned char)line[i])*16777619u;
 }
 length=n;return hash==revision.hash?0:-1;
}
static int save(void){
 if(!dirty)return 0;
 int e=k32_io_save(NOTE,line,length,&revision);
 if(e<0){message="Save failed - original kept";kg_notify(KG_NOTICE_SAVE_FAILED);return e;}
 revision=(K32Revision){1,length,2166136261u};
 for(unsigned i=0;i<length;i++)revision.hash=(revision.hash^(unsigned char)line[i])*16777619u;
 dirty=0;message="Saved in Work";kg_notify(KG_NOTICE_SAVED);return 0;
}
static void paint(void){
 unsigned w=kg_width(),h=kg_height(),step=(w-16)/3;
 kg_begin();kg_rect(0,0,w,h,0xf8f6ec);
 kg_text(12,12,NOTE,0x544113);
 kg_text(120,12,dirty?"*":" ",0x544113);
 kg_button(4,140,4,60,28,"Next");
 kg_button(5,204,4,72,28,automatic?"Auto on":"Auto");
 kg_button(6,280,4,80,28,"Find");
 kg_rect(8,38,w-16,32,0xffffff);
 unsigned max=(w-32)/8,first=length>max?length-max:0;
 if(kt_floor(line,length,first)!=first)first++;
 kg_text(14,46,line+first,0x183048);
 kg_rect(14+8*(length-first),46,2,16,0x1b638f);
 kg_label(12,82,closing?"Save changes before closing?":message,0x14354c);
 kg_button_color(1,8,110,step-3,32,KU("Save"),0x21578e);
 kg_button(2,8+step,110,step-3,32,closing?"Discard":"Clear");
 kg_button(3,8+2*step,110,step,32,closing?"Cancel":"Close");
 kg_present();
}
int main(void){
 if(kg_open("Quick Notes",384,160)<0)return 1;
 kg_subscribe(KG_INPUT_CLOSE);
 int locked=load()<0;
 if(locked){line[0]=0;length=0;message="File unavailable - read only";}
 paint();
 for(;;){
  KgEvent e;int n=kg_poll(&e);if(n<0)return 2;
  if(automatic&&dirty&&!closing&&(86400+e.seconds-edited)%86400>=10){
   if(save()<0)automatic=0;
   paint();
  }
  if(n){
   unsigned key=e.type==KG_KEY?e.key:0;
   unsigned id=e.type==KG_MOUSE&&(e.key&1)?e.control:key==19||key==13?1:key==27?3:0;
   if(e.type==KG_QUIT){if(!dirty)break;closing=1;kg_cancel_close();}
   else if(id==3){if(!dirty)break;closing^=1;}
   else if(!closing&&(id==4||key==14||id==6||key==6)){
    if(dirty)message="Save before switching";
    else{
     unsigned initial=slot;
     char needle[40];int search=id==6||key==6;
     int len=search?kg_clip_get(needle,sizeof needle):0;
     for(unsigned j=1;j<=10;j++){
      select_note((initial+j)%10);length=0;line[0]=0;
      locked=load()<0;line[length]=0;
      if(!search||j==10)break;
      int match=0;
      if(!locked&&len>0)for(unsigned i=0;i+(unsigned)len<=length;i++){
       int k=0;while(k<len&&line[i+k]==needle[k])k++;
       if(k==len){match=1;break;}
      }
      if(match)break;
     }
     message=locked?"Read only":slot==initial?"Clipboard text not found":"Ctrl+V pastes Shift-JIS";
    }
   }
   else if(!locked){
    edited=e.seconds;
    if(!closing&&id==5){automatic^=1;message=automatic?"Save after 10 seconds":"Manual save";}
    else if(!closing&&key==22){
     char buf[40];int size=kg_clip_get(buf,sizeof buf);
     if(size>0&&length+size<=40&&kt_valid(buf,size,0)){
      for(int i=0;i<size;i++)line[length++]=buf[i];
      dirty=1;
     }else message="Paste failed / 40 bytes max";
    }
    else
    if(id==1){if(save()>=0&&closing)break;closing=0;}
    else if(id==2){if(closing)break;length=0;dirty=1;}
    else if(!closing&&key==8&&length){length=kt_floor(line,length,length-1);dirty=1;}
    else if(!closing&&key>=32&&key<=126&&length<40){line[length++]=key;dirty=1;}
    line[length]=0;
   }
   paint();
  }
  k32_wait(K32_WAIT_TIME,40);
 }
 return kg_close()?3:0;
}
