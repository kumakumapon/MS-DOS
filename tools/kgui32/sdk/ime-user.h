#ifndef KG_IME_USER_H
#define KG_IME_USER_H
#include "ime.h"
typedef struct {unsigned char data[KI_DICTIONARY];unsigned bytes,dirty;} KiUser;
/* A borrowed index into a validated dictionary, invalidated on edit. */
#define KI_USER_LIMIT 256
typedef struct {const unsigned char *reading,*first;unsigned key_bytes,word_bytes;} KiEntry;
unsigned ki_user_index(const KiUser *,KiEntry rows[KI_USER_LIMIT]);
void ki_user_init(KiUser *);
int ki_user_load(KiUser *,const void *,unsigned);
int ki_user_add(KiUser *,const char *,const char *);
int ki_user_remove(KiUser *,const char *);
int ki_user_view(const KiUser *,KiDictionary *);
#endif
