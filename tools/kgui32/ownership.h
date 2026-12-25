#ifndef KG_OWNERSHIP_H
#define KG_OWNERSHIP_H
#ifdef K32_GUI
unsigned kg_owned(unsigned id);
u32 kg_generation(unsigned id);
void kg_claim(unsigned id,unsigned owner,u32 generation);
#else
/* Standalone session and video policy tests supply their own local owners. */
extern unsigned owned[];
extern u32 owned_generation[];
#define kg_owned(i) owned[i]
#define kg_generation(i) owned_generation[i]
#define kg_claim(i,o,g) (owned[i]=(o),owned_generation[i]=(g))
#endif
#endif
