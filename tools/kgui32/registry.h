#ifndef KG_REGISTRY_H
#define KG_REGISTRY_H
#include "scene.h"
typedef struct {
 unsigned char action,icon,types,reserved;
 char name[20],japanese[24],command[20];
} ShellApp;
enum {REGISTRY_MAX=8+SHELL_APP_LIMIT*sizeof(ShellApp)};
unsigned registry_count(void);
const ShellApp *registry_at(unsigned index);
const ShellApp *shell_app(int action);
const ShellApp *registry_handler(unsigned bitmap,unsigned index);
int registry_install(const unsigned char *,unsigned);
void registry_load(void);
#endif
