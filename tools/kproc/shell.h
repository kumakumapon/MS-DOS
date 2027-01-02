#ifndef KP_SHELL_PARSE_H
#define KP_SHELL_PARSE_H
enum {KP_SHELL_COMMANDS=5,KP_JOB_INITIAL=4};
typedef struct {char command[KP_SHELL_COMMANDS][128],input[13],output[13],diagnostic[13];unsigned count,append;} KpShell;
enum {KP_VARS=16};
typedef struct {char name[16],value[96];} KpVar;
typedef struct {KpVar vars[KP_VARS];} KpEnv;
enum {KP_HISTORY=16};
typedef struct {char lines[KP_HISTORY][128],draft[128];unsigned next,count,depth;} KpHistory;
void kp_remember(KpHistory *,const char *);
const char *kp_recall(KpHistory *,const char *,int older);
const char *kp_completion(const char *,unsigned);
int kp_set(KpEnv *,const char *);
int kp_expand(const KpEnv *,const char *,char out[128]);
int kp_resolve(const KpEnv *,KpShell *);
struct Pipeline;
typedef struct {
 unsigned token,done,code,reason,service,bytes,pending;
 char command[32];
 struct Pipeline *pipeline;
} KpJob;
int kp_match(const char *,const char *);
int kp_text(const unsigned char *,unsigned);
int kp_shell_parse(const char *,KpShell *);
int kp_job_slot(const KpJob *,unsigned);
int kp_job_target(const KpJob *,unsigned,const char *);

/* Private to a shell. Zero is an unused page, KP_SPOOL_END marks the last page.
 * One-based links allow an empty buffer to be all zeroes. */
enum {KP_SPOOL_PAGE=4096,KP_SPOOL_PAGES=256,KP_SPOOL_END=KP_SPOOL_PAGES+1};
typedef struct {
 unsigned short next[KP_SPOOL_PAGES+1];
 unsigned char data[KP_SPOOL_PAGES][KP_SPOOL_PAGE];
} KpSpool;
typedef struct {unsigned head,tail,bytes;} KpBuffer;
int kp_append(KpSpool *,KpBuffer *,const unsigned char *,unsigned);
void kp_discard(KpSpool *,KpBuffer *);
#endif
