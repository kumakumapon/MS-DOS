#include "bank.h"
/* Swap a resident pair with its private bank. Both offsets stay below
 * 64 KiB. The chain link and public command envelope never participate.
 * Ordinary loads and stores avoid the implicit bus lock of a memory XCHG. */
void kbank_exchange(k16 segment,const KBankSpan *s,unsigned count){
 for(unsigned i=0;i<count;i++){
  unsigned local=(unsigned)s[i].local,far=s[i].offset,words=s[i].bytes/4;
  __asm__ volatile("pushw %%es; movw %w3,%%es; cld;"
                   "1: lodsl; movl %%es:(%%di),%%edx; movl %%edx,-4(%%si); stosl; loop 1b;"
                   "popw %%es"
                   : "+S"(local),"+D"(far),"+c"(words)
                   : "r"(segment) : "eax","edx","memory","cc");
 }
}
