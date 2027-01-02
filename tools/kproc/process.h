/* Bounded process/IPC/stream policy. No DOS, CPU mode or physical pointers. */
#ifndef K32_PROCESS_MODEL_H
#define K32_PROCESS_MODEL_H
#include "../k38632/io.h"
#include "status.h"
#define K32_FEATURE_PROCESS 512u
enum {KP_INFO=32,KP_SPAWN,KP_WAIT,KP_CANCEL,KP_SEND,KP_RECEIVE,KP_PIPE,KP_READ,KP_WRITE,KP_CLOSE,KP_ALLOW_PEER};
enum {KP_QUEUED=1,KP_RUNNING,KP_DONE,KP_RECLAIMING,KP_FAULTED};
enum {KP_EXIT,KP_FAULT,KP_CANCELLED,KP_START_FAILED,KP_REPLACED};
/* The resident directory bounds CPU work and aggregate XMS usage. Real
 * process, mailbox and pipe storage is backed a page at a time on demand. */
enum {KP_PROCESSES=32,KP_FDS=16,KP_ENDPOINTS=64,KP_PIPES=32,KP_PIPE_BYTES=512,
 KP_MESSAGE_BYTES=64,KP_MESSAGES=16,KP_POOL=64,KP_PAGES=4};
/* Outside the range of negated 16-bit DOS errors. */
enum {KP_EXPAND=4,KP_STDERR=16,KP_NEED_SLOT=-65536};
typedef struct {unsigned token;unsigned char pipe,write,owner,diagnostic;} KpFd;
typedef struct {unsigned sender,bytes;} KpMessage;
typedef struct {
 unsigned token,parent,slot,generation,physical,epoch,state,cancel,code,reason,in,out;
 unsigned peer,bytes;
 unsigned char message[KP_MESSAGES],head,count,expand,wait;
} KpProcess;
typedef struct {unsigned short used,head,count,reserved;} KpPipe;
typedef struct {unsigned short handle,used;} KpPage;
typedef struct {
 unsigned serial;
 KpProcess task[KP_PROCESSES];
 KpFd fd[KP_ENDPOINTS];
 KpPipe pipe[KP_PIPES];
 KpMessage pool[KP_POOL];
 KpPage processes[KP_PAGES],pipes[KP_PAGES],messages[KP_PAGES];
} KpState;
_Static_assert(KP_PROCESSES==8*KP_PAGES&&KP_PIPES==8*KP_PAGES&&
 KP_POOL==16*KP_PAGES&&KP_MESSAGE_BYTES==64&&KP_PIPE_BYTES==512,"broker page layout");
_Static_assert(sizeof(KpProcess)==76&&sizeof(KpState)==3764&&
 __builtin_offsetof(KpState,fd)==2436&&__builtin_offsetof(KpState,pipe)==2948&&
 __builtin_offsetof(KpState,processes)==3716,"K32PROC3 observation ABI");
/* One page contains 8 process commands, 8 pipe rings, or 16 messages.
 * The DOS adapter uses XMS, the standalone policy tests a faultable heap. */
unsigned kp_alloc(unsigned kib);
int kp_free(unsigned handle);
int kp_transfer(unsigned handle,unsigned offset,void *data,unsigned n,int write);
void kp_status(KpState *,KpStatus *);
typedef struct {unsigned slot,generation,physical,epoch,state,code,fault;} KpIdentity;
typedef struct {
 void *context;
 int (*launch)(void *,const char *,unsigned,KpIdentity *);
 int (*inspect)(void *,unsigned,KpIdentity *);
 int (*cancel)(void *,unsigned);
} KpHost;
int kp_attach(KpState *,const KpIdentity *);
int kp_request(KpState *,unsigned,K32Io *,unsigned char *);
void kp_pump(KpState *,const KpHost *);
#endif
