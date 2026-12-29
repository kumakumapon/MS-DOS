#ifndef KGUI32_CLIENT_PROTOCOL_H
#define KGUI32_CLIENT_PROTOCOL_H
#include "../../k38632/elf.h"
#define KG_FEATURE 32u
#define KG_COMMANDS 40
#define KG_EVENTS 16
#define KG_INPUT_MOTION 1u
#define KG_INPUT_TAB 2u
#define KG_INPUT_CLOSE 4u
#define KG_INPUT_KEYS 8u
#define KG_CAP_ALL 15u
#define KG_INPUT_MODIFIERS 16u
#define KG_CAP_BITMAP 32u
#define KG_INPUT_LANGUAGE 32u
#define KG_INPUT_MENU 128u
#define KG_MENU_KEY 16384u
#define KG_CAP_LANGUAGE 64u
#define KG_CAP_SURFACES 128u
#define KG_CAP_WINDOWS 256u
#define KG_CAP_DRAW_V2 512u
#define KG_CAP_CHROME_INPUT 1024u
#define KG_INPUT_GESTURES 256u
#define KG_LANGUAGE_JA 0x80000000u
#define KG_LARGE_TEXT 0x40000000u
#define KG_CAP_SUPPORTED (KG_CAP_ALL|KG_INPUT_MODIFIERS)
#define KG_MOD_SHIFT 1u
#define KG_MOD_CTRL 2u
#define KG_MOD_ALT 4u
#define KG_INPUT_FLAGS (KG_INPUT_MOTION|KG_INPUT_TAB)
enum {KG_OPEN=1,KG_FRAME,KG_POLL,KG_CLOSE,KG_CAPABILITIES,KG_SUBSCRIBE,KG_CLIP_SET,KG_CLIP_GET,KG_CANCEL_CLOSE,KG_EDIT_DOCUMENT,KG_EDIT_STATUS,KG_SURFACE_CREATE,KG_SURFACE_UPLOAD,KG_SURFACE_STATUS,KG_SURFACE_DESTROY,KG_DATE,KG_PREFERENCES_CHANGED,KG_IMAGE_COPY_BEGIN,KG_IMAGE_COPY_DATA,KG_IMAGE_PASTE_INFO,KG_IMAGE_PASTE_DATA,KG_RECENT_DOCUMENT,KG_RECENT_MOVE,KG_IME_REPORT,KG_NOTIFY,KG_UI_FORMAT,KG_V2_SUBMIT,KG_V2_RESULT};
enum {KG_NOTICE_SAVED=1,KG_NOTICE_SAVE_FAILED,KG_NOTICE_COPIED,KG_NOTICE_COPY_FAILED,KG_NOTICE_CANCELLED};
enum {KG_IME_OFF=1,KG_IME_ROMAJI,KG_IME_KANA,KG_IME_COMPOSING=4,KG_IME_CANDIDATES=8};
enum {KG_RECT=1,KG_TEXT,KG_BUTTON,KG_BITMAP,KG_BITMAP_SCALE,KG_TEXT_DOUBLE,KG_LINE,KG_OUTLINE,KG_CLIP,KG_CLIP_RESET,KG_ROUND_RECT,KG_GRADIENT};
enum {KG_KEY=1,KG_MOUSE,KG_RESIZE,KG_FOCUS,KG_POINTER,KG_QUIT,KG_WINDOW_DISMISSED,KG_WHEEL,KG_DOUBLE_CLICK,KG_CONTEXT};
typedef struct {u32 op;int x,y,w,h;u32 color,id;char text[48];} KgDraw;
typedef struct {u32 type;int x,y;u32 key,width,height,seconds,control;} KgEvent;
typedef struct {
 u32 version,size,operation,slot,generation,token,revision,width,height,count;
 char title[32];KgDraw draw[KG_COMMANDS];KgEvent event;
} KgRequest;
/* The fixed public struct stays 3144 bytes. Status has no draw payload;
 * replies need the event/draw tail only for poll and clipboard reads. */
#define KG_REQUEST_HEADER 72u
/* Separate 1 KiB input and output buffers in the text clipboard page.
 * Explicitly tagged requests only. Legacy clients retain the first KiB. */
#define KG_FILE_LINK 0x314c464bu
#define KG_CLIP_IMAGE_SIDE 128u
#define KG_CLIP_IMAGE_BYTES (2u*KG_CLIP_IMAGE_SIDE*KG_CLIP_IMAGE_SIDE)
_Static_assert(__builtin_offsetof(KgRequest,draw)==KG_REQUEST_HEADER,"compact request header preserves draw offset");
#define KG_RECENT_COUNT 6u
#define KG_RECENT_PATH 40u
typedef struct {u32 serial,volume,bitmap;char path[KG_RECENT_PATH],destination[KG_RECENT_PATH];} KgRecentDocument;
typedef struct {u16 images[2][KG_CLIP_IMAGE_BYTES/2];KgRecentDocument documents[KG_RECENT_COUNT];} KgDesktopShared;
enum {KG_WINDOW_CREATE=1,KG_WINDOW_DESTROY,KG_WINDOW_SET,KG_DRAW_START,KG_DRAW_PART,KG_DRAW_COMMIT,KG_DRAW_CANCEL,KG_WINDOW_DOCUMENT,KG_WINDOW_TITLE};
enum {KG_WINDOW_NORMAL=1,KG_WINDOW_DIALOG,KG_WINDOW_POPUP,KG_WINDOW_TOOLTIP};
enum {KG_V2_PACKET_BYTES=1024,KG_V2_FRAME_BYTES=8192,KG_V2_COMMANDS=256,KG_V2_SLOTS=40};
typedef struct {u32 op,window,value;} KgV2Header;
typedef struct {u32 kind;int x,y;u32 width,height;char title[32];} KgWindowSpec;
typedef struct {u16 op,bytes;short x,y,w,h;u32 color,id;} KgDrawRecord;
typedef struct {u32 ticket,generation,token,bytes;int result;} KgV2Mailbox;
typedef struct {KgV2Mailbox header;u32 packet[KG_V2_PACKET_BYTES/4];} KgV2Channel;
typedef struct {KgDesktopShared legacy;KgV2Channel channel[KG_V2_SLOTS];} KgDesktopSharedV2;
/* V3 publishes stable groups of four V2 channels. A zero pointer means the
 * desktop has not yet admitted this group. The V2 packet ABI is unchanged. */
enum {KG_CHANNEL_GROUP=4,KG_CHANNEL_GROUPS=64};
typedef struct {KgDesktopShared legacy;u32 groups[KG_CHANNEL_GROUPS];} KgDesktopSharedV3;
_Static_assert(sizeof(KgDrawRecord)==20,"draw record ABI");
static inline unsigned kg_request_bytes(unsigned op){return (op==KG_SURFACE_STATUS||op==KG_PREFERENCES_CHANGED||op==KG_IMAGE_COPY_BEGIN||op==KG_IMAGE_PASTE_INFO||op==KG_IMAGE_PASTE_DATA||op>=KG_IME_REPORT)?KG_REQUEST_HEADER:sizeof(KgRequest);}
static inline unsigned kg_input_bytes(const KgRequest *r){
 return kg_request_bytes(r->operation)+(r->operation==KG_V2_SUBMIT&&r->count<=KG_V2_PACKET_BYTES?r->count:0);
}
static inline unsigned kg_reply_bytes(unsigned op){return op==KG_POLL||op==KG_CLIP_GET||op==KG_IMAGE_PASTE_DATA?sizeof(KgRequest):KG_REQUEST_HEADER;}
static inline void kg_transport_copy(void *to,const void *from,unsigned bytes){
 unsigned words=bytes/4,tail=bytes&3;unsigned char *d=to;const unsigned char *s=from;
 __asm__ volatile("cld; rep movsl":"+D"(d),"+S"(s),"+c"(words)::"memory","cc");
 __asm__ volatile("rep movsb":"+D"(d),"+S"(s),"+c"(tail)::"memory","cc");
}
/* Native-only envelope. Identity comes from K32HOST, never a user request. */
typedef struct {u32 version,size,slot,generation,request,bytes,operation;int result;} KgPacket;
_Static_assert(sizeof(KgDraw)==76,"graphical draw ABI");
_Static_assert(sizeof(KgEvent)==32,"graphical event ABI");
_Static_assert(sizeof(KgRequest)==3144,"graphical request ABI");
_Static_assert(sizeof(KgPacket)==32,"native envelope ABI");
#endif
