/* Shift-JIS byte policy shared by the desktop, clients and editor.
 * JIS X 0208 plus printable ASCII/JIS X 0201 kana; no CP932 extensions.
 * A double-byte glyph occupies two 8-pixel cells. Never split a character.
 */
#ifndef KG_TEXT_H
#define KG_TEXT_H
#include "../../filer/sjis.h"
#define KT_LINES 1u
#define KT_CRLF 2u
static inline unsigned kt_unit(const char *s,unsigned n){
 if(!n)return 0;
 unsigned c=(unsigned char)s[0];
 if((c>=32&&c<=126)||(c>=0xa1&&c<=0xdf))return 1;
 return sjis_lead(c)&&n>=2&&sjis_trail((unsigned char)s[1])?2:0;
}
static inline int kt_valid(const char *s,unsigned n,unsigned flags){
 for(unsigned i=0;i<n;){unsigned k=kt_unit(s+i,n-i);if(k){i+=k;continue;}
  if((flags&KT_LINES)&&(s[i]=='\n'||s[i]=='\t')){i++;continue;}
  if((flags&KT_CRLF)&&s[i]=='\r'&&i+1<n&&s[i+1]=='\n'){i++;continue;}
  return 0;
 }return 1;
}
static inline int kt_cstr(const char *s,unsigned capacity){
 unsigned n=0;while(n<capacity&&s[n])n++;
 return n<capacity&&kt_valid(s,n,0)?(int)n:-1;
}
static inline unsigned kt_floor(const char *s,unsigned n,unsigned at){
 if(at>n)at=n;
 unsigned i=0;while(i<at){unsigned k=kt_unit(s+i,n-i);if(!k)k=1;if(k>at-i)break;i+=k;}return i;
}
static inline unsigned kt_next(const char *s,unsigned n,unsigned at){
 if(at>=n)return n;
 unsigned k=kt_unit(s+at,n-at);return at+(k?k:1);
}
static inline unsigned kt_prev(const char *s,unsigned n,unsigned at){
 if(at>n)at=n;
 return at?kt_floor(s,n,at-1):0;
}
static inline unsigned kt_prefix(const char *s,unsigned n,unsigned capacity){
 if(capacity>n)capacity=n;
 return kt_floor(s,n,capacity);
}
static inline unsigned kt_glyph(unsigned code){
 char s[2];unsigned n;
 if(code>65535)return 0;
 if(code>255){s[0]=code>>8;s[1]=code;n=2;}else{s[0]=code;n=1;}
 return kt_unit(s,n)==n?n:0;
}
/* Width and wrapping match the ROM renderer. A line separator has no ink.
 * The byte count returned by kg_wrap_line excludes CR/LF. A single glyph
 * wider than the viewport is consumed so callers always make progress. */
enum { KG_FONT_ROM, KG_FONT_LARGE };
static inline unsigned kg_text_width(const char *s,unsigned n,unsigned font){
 unsigned width=0,cell=font==KG_FONT_LARGE?16:8;
 for(unsigned i=0;i<n&&s[i]&&s[i]!='\n'&&s[i]!='\r';){
  unsigned k=kt_unit(s+i,n-i);if(!k)k=1;
  if(width>~0u-cell*k)return ~0u;
  width+=cell*k;i+=k;
 }
 return width;
}
static inline unsigned kt_code(const char *p,unsigned n){
 return kt_unit(p,n)==2?((unsigned)(unsigned char)p[0]<<8)|(unsigned char)p[1]:(unsigned char)p[0];
}
static inline int kt_opening(unsigned c){
 return c=='('||c=='['||c=='{'||c==0xa2||(c>=0x8169&&c<=0x8179&&(c&1));
}
static inline int kt_closing(unsigned c){
 return c==','||c=='.'||c=='!'||c=='?'||c==')'||c==']'||c=='}'||
  c==0xa1||c==0xa3||c==0xa4||(c>=0x8141&&c<=0x8149)||c==0x815b||
  (c>=0x816a&&c<=0x817a&&!(c&1));
}
static inline unsigned kg_wrap_line(const char *s,unsigned n,unsigned pixels,unsigned font){
 unsigned cell=font==KG_FONT_LARGE?16:8,at=0,width=0,last_break=0,previous=0;
 while(at<n&&s[at]&&s[at]!='\r'&&s[at]!='\n'){
  unsigned k=kt_unit(s+at,n-at);if(!k)k=1;
  unsigned code=kt_code(s+at,n-at);
  if(at&&!kt_opening(previous)&&!kt_closing(code))last_break=at;
  if(k*cell>pixels-width)return last_break?last_break:at?at:k;
  width+=k*cell;at+=k;previous=code;
 }
 return at;
}
#endif
