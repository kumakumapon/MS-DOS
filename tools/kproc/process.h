/* Bounded process/IPC/stream policy. No DOS, CPU mode or physical pointers. */
#ifndef K32_PROCESS_MODEL_H
#define K32_PROCESS_MODEL_H
#include "../k38632/io.h"
#define K32_FEATURE_PROCESS 512u
enum {KP_INFO=32,KP_SPAWN,KP_WAIT,KP_CANCEL,KP_SEND,KP_RECEIVE,KP_PIPE,KP_READ,KP_WRITE,KP_CLOSE,KP_ALLOW_PEER};
enum {KP_QUEUED=1,KP_RUNNING,KP_DONE,KP_RECLAIMING};
enum {KP_EXIT,KP_FAULT,KP_CANCELLED,KP_START_FAILED,KP_REPLACED};
/* Root and child records share a pool, independent of physical slot IDs.
 * Message payloads are pooled too, so idle roots cost no private mailbox. */
enum {KP_PROCESSES=12,KP_FDS=10,KP_PIPES=6,KP_PIPE_BYTES=512,KP_MESSAGE_BYTES=64,KP_MESSAGES=8,KP_POOL=16};
/* Outside the range of negated 16-bit DOS errors. */
enum {KP_EXPAND=4,KP_NEED_SLOT=-65536};
typedef struct {unsigned token;unsigned short pipe,write;} KpFd;
typedef struct {unsigned sender,bytes;unsigned char data[KP_MESSAGE_BYTES];} KpMessage;
typedef struct {
 unsigned token,parent,slot,generation,physical,epoch,state,cancel,code,reason,in,out;
 char command[128];KpFd fd[KP_FDS];unsigned char message[KP_MESSAGES];unsigned peer;
 unsigned char head,count,expand,reserved;
} KpProcess;
typedef struct {unsigned used,head,count;unsigned char data[KP_PIPE_BYTES];} KpPipe;
typedef struct {unsigned serial;KpProcess task[KP_PROCESSES];KpPipe pipe[KP_PIPES];
 KpMessage pool[KP_POOL];
} KpState;
_Static_assert(sizeof(KpProcess)==272&&sizeof(KpState)==7564,"K32PROC2 state ABI");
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
