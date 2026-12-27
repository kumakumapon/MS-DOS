#ifndef K32_PROCESS_STATUS_H
#define K32_PROCESS_STATUS_H
/* INT 2F D3A0h BX=4. Zero this record and set slot + generation.
 * Token stays zero if the slot is not attached or has changed owners.
 * A missing parent uses slot 256. wait is the last blocked KP operation,
 * bytes counts successful pipe transfers, messages is pending IPC. */
typedef struct {
 unsigned slot,generation,token,parent,parent_slot,wait,bytes,messages,code,reason;
} KpStatus;
_Static_assert(sizeof(KpStatus)==40,"process status ABI");
#endif
