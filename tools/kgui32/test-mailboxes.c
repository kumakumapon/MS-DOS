/* Exercise the GUI service through the same range and permission checks used
 * by the real-mode driver, with a flat mock of the desktop's private RAM. */
#include <assert.h>
#include <string.h>
#include "gui.h"
#include "sdk/protocol.h"
#include "../k38632/services.h"

u8 loader_map[1024];
static u8 ram[4096*1024];
int kg_image_clip_register(u32,unsigned);
int kg_v2_transport(KgRequest *,unsigned,u32,int);
int gui_copy(u32 at,void *buffer,unsigned bytes,int write){
 if(!k32_user_access(loader_map,at,bytes,write))return -14;
 if(write)memcpy(ram+(at-K32_BASE),buffer,bytes);
 else memcpy(buffer,ram+(at-K32_BASE),bytes);
 return 0;
}
static void publish(unsigned slot,u32 address){
 u32 field=K32_BASE+__builtin_offsetof(KgDesktopSharedV3,groups)+slot/KG_CHANNEL_GROUP*sizeof address;
 assert(!gui_copy(field,&address,sizeof address,1));
}
int main(void){
 memset(loader_map,7,sizeof loader_map);
 KgRequest request={.operation=KG_V2_SUBMIT,.width=1,.token=5,.count=sizeof(KgV2Header)};
 request.draw[0].op=KG_WINDOW_CREATE;
 assert(!kg_image_clip_register(K32_BASE,sizeof(KgDesktopSharedV2)));
 assert(!kg_v2_transport(&request,KG_V2_SLOTS-1,7,0));
 assert(kg_v2_transport(&request,KG_V2_SLOTS,7,0)==-38);
 memset(ram,0,sizeof ram);
 assert(!kg_image_clip_register(K32_BASE,sizeof(KgDesktopSharedV3)));
 unsigned slot=K386_SLOT_LIMIT-1;
 u32 first=K32_BASE+128*1024,last=K32_BASE+192*1024;
 assert(kg_v2_transport(&request,slot+1,7,0)==-22);
 assert(kg_v2_transport(&request,slot,7,0)==-11);
 publish(slot,~0u);
 assert(kg_v2_transport(&request,slot,7,0)==-14);
 publish(slot,last);
 loader_map[(last-K32_BASE)/4096+1]=5;
 assert(kg_v2_transport(&request,slot,7,0)==-14);
 loader_map[(last-K32_BASE)/4096+1]=7;
 publish(0,first);
 assert(!kg_v2_transport(&request,0,3,0));
 assert(!kg_v2_transport(&request,slot,7,0));
 assert(kg_v2_transport(&request,slot,7,0)==-11);
 KgV2Channel channel;
 u32 at=last+slot%KG_CHANNEL_GROUP*sizeof channel;
 assert(!gui_copy(at,&channel,sizeof channel,0));
 assert(channel.header.generation==7&&channel.packet[0]==KG_WINDOW_CREATE);
 request.operation=KG_V2_RESULT;
 assert(kg_v2_transport(&request,slot,7,0)==-11);
 channel.header.bytes=0;channel.header.result=42;
 assert(!gui_copy(at,&channel,sizeof channel,1));
 assert(!kg_v2_transport(&request,slot,7,0)&&request.height==42);
 assert(kg_v2_transport(&request,slot,8,0)==-116);
 publish(slot,0);
 assert(kg_v2_transport(&request,slot,7,0)==-11);
 assert(kg_v2_transport(&request,0,3,0)==-11);
 return 0;
}
