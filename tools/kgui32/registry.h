#ifndef KG_REGISTRY_H
#define KG_REGISTRY_H
#include "scene.h"
#include "../k38632/io.h"
typedef struct {
 unsigned char action,icon,types,reserved;
 char name[20],japanese[24],command[20];
} ShellApp;
enum {REGISTRY_MAX=8+SHELL_APP_LIMIT*sizeof(ShellApp)};
/* Optional apps have stable IDs even when only the second is installed. */
enum {PKG_FIRST=SHELL_APP_LIMIT-2, PKG_COUNT=2};
/* KGA1 stays byte-for-byte compatible. Dynamic action numbers use the
 * previously reserved high byte internally, never on disk. */
static inline unsigned app_action(const ShellApp *a){return a->action+256u*a->reserved;}
typedef struct {
 ShellApp app;
 K32Io status;
 K32Package meta;
 unsigned key,pinned;
} PackageEntry;
unsigned registry_limit(void);
unsigned package_count(void);
unsigned package_flags(const Scene *,unsigned);
PackageEntry *registry_external(unsigned);
void registry_publish(PackageEntry *,unsigned);
void registry_describe(PackageEntry *,unsigned);
unsigned registry_key(unsigned);
unsigned registry_find(unsigned);
int registry_available(unsigned index);
void registry_packages(unsigned mask);
const ShellApp *registry_package(unsigned index);
const ShellApp *registry_nth(unsigned index);
unsigned registry_count(void);
const ShellApp *registry_at(unsigned index);
const ShellApp *shell_app(int action);
const ShellApp *registry_handler(unsigned bitmap,unsigned index);
int registry_install(const unsigned char *,unsigned);
void registry_load(void);
#endif
