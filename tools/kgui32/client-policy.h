#ifndef KGUI32_CLIENT_POLICY_H
#define KGUI32_CLIENT_POLICY_H
#include "sdk/protocol.h"
#include "surface.h"
typedef struct {
 u32 generation,token,revision,width,height,head,count,received,dropped,input_flags,cancelled;
 char title[32];KgEvent event[KG_EVENTS];
 u32 edit_pending,edit_namespace;int edit_result;char edit_name[13];u8 ime,has_frame;KgSurface surface,extra_surface;
} KgClient;
/* GUI_CLIENT_VIEW v2 is private to the loader and desktop. Keep the SDK's
 * frame layout and pass the cached identity in its first seven words. */
typedef struct {u32 version,size,operation,slot,generation,token,revision;} KgViewKey;
_Static_assert(sizeof(KgViewKey)==__builtin_offsetof(KgRequest,width),"view prefix");
static inline int kg_view_reuse(const KgClient *c,const KgViewKey *key,u32 owned_token){
 if(key->version==2&&owned_token&&key->token==owned_token&&
    key->generation==c->generation&&key->revision==c->revision&&
    !c->surface.pending&&!c->extra_surface.pending)return 1+c->ime;
 return 0;
}
#define KG_CLIENT_META 3200u
#define KG_CLIENT_COMMAND 3968u
_Static_assert(sizeof(KgClient)<=KG_CLIENT_COMMAND-KG_CLIENT_META,"client command storage cannot overlap metadata");
KgSurface *kg_client_surface(KgClient *,const KgRequest *);
int kg_validate(const KgRequest *,unsigned,unsigned);
int kg_policy(KgClient *,KgRequest *,u32,u32 *,unsigned,unsigned);
void kg_enqueue(KgClient *,const KgEvent *);
#endif
