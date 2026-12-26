#ifndef KP_SHELL_PARSE_H
#define KP_SHELL_PARSE_H
enum {KP_SHELL_COMMANDS=5,KP_SHELL_JOBS=4};
typedef struct {char command[KP_SHELL_COMMANDS][128],input[13],output[13];unsigned count;} KpShell;
typedef struct {unsigned token,done,code,reason;char command[32];} KpJob;
int kp_shell_parse(const char *,KpShell *);
int kp_job_slot(const KpJob *);
int kp_job_target(const KpJob *,const char *);
#endif
