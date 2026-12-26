#ifndef K32_SERVICES_H
#define K32_SERVICES_H
#include "elf.h"
#ifdef K32_GUI
#define K32_FEATURES 31
#else
#define K32_FEATURES 15
#endif
enum {K32_INFO=0xbfd000,K32_ALLOCS=64,K32_FILES=8};
typedef struct {u32 argc;char arg[8][64];u32 budget;} K32Args;
#ifdef K32_GUI
/* Only the dedicated desktop uses these arguments once, before it runs. */
extern K32Args *gui_startup_args;
#define loader_args (*gui_startup_args)
#else
extern K32Args loader_args;
#endif
/* Window page index of the first page and page count; 16 bits keep the resident task state small. */
typedef struct {u16 first,pages;} K32Allocation;
typedef struct {u32 base,limit;K32Allocation block[K32_ALLOCS];} K32Heap;
int k32_app_open(const char *path);
int k32_arguments(const u8 *tail,unsigned n,K32Args *out);
const char *k32_package_name(const char *);
int k32_filename(const char *in,unsigned n,char out[16]);
void k32_heap_init(K32Heap *h,u32 base,u32 limit);
int loader_span(u32 at,u32 n,u32 *physical);
u32 loader_physical(u32 at);
int k32_heap_find(K32Heap *h,u32 bytes,unsigned *slot,u32 *address,u32 *pages);
int k32_heap_release(K32Heap *h,u32 address,unsigned *slot);
int k32_user_access(const u8 *map,u32 at,u32 n,int write);
int k32_user_range(const u32 *map,u32 at,u32 n,int write);
#endif
