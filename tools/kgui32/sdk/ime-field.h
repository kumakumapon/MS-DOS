#ifndef KG_IME_FIELD_H
#define KG_IME_FIELD_H
#include "widgets.h"
#include "ime.h"
/* A field borrows the composing IME. The caller routes to the same field
 * until commit/cancel. A full field keeps both bytes and composition. */
int kw_ime_commit(KwInput *,KiIme *);
int kw_ime_key(KwInput *,KiIme *,const KgEvent *,const KiDictionary *,const KiDictionary *,unsigned page_rows);
#endif
