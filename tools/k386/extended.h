#ifndef K386_EXTENDED_H
#define K386_EXTENDED_H
#include "abi.h"
#define K386_CAPACITY 15u
#define K386_CAPACITY_COMPACT4 0x104u
#define K386_CAPACITY_DYNAMIC 0x108u
#define K386_CAPACITY_GROW 0x109u
#define K386_CAPACITY_AUTO 0x10au
#define K386_CAPACITY_DOS 0x10bu
#define K386_CAPACITY_TRIM 0x120u /* add number of slots to retain */
#define K386_CAPACITY_PAIR 0x300u /* add desired even DOS capacity */
/* D39D K386_SCHEDULE key: flag | (zero-based slot << 4) | slices (1..8). */
#define K386_SCHEDULE_FOCUS 0x8000u
/* Address guard only. A K32HostView per slot would exceed the entire
 * PC-98 conventional memory region before reaching this value. */
enum { K386_SLOT_LIMIT=256, K386_DOS_LIMIT=K386_SLOT_LIMIT };
/* The D392 command mailbox remains the control envelope. D39D also exposes
 * the dynamic directory when a desktop has acquired it. */
typedef struct { k32 view,usage; } K386SlotRef;
typedef struct {
 char signature[8];k16 version,size,capacity,limit;
 k32 entries,legacy;
} K386Directory;
_Static_assert(sizeof(K386Directory)==24&&sizeof(K386SlotRef)==8,"dynamic directory ABI");
/* D38B discovers the stable four-slot producer. V1 records retain both offsets
 * and sizes; the second pair is stored in separately owned conventional RAM. */
typedef struct {
 char signature[8];k16 version,size,capacity,busy;
 k32 view[4],usage[4],frame[4];
} K386Extended;
extern K386Extended k386_extended;
int k386_bank_capacity(unsigned);
void api_dispatch_extended(void);
#endif
