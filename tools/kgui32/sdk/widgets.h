/* SDK 2: pure input policy. Rendering is separate; no native/DOS pointers. */
#ifndef KGUI_WIDGETS_H
#define KGUI_WIDGETS_H
#include "protocol.h"
#include "i18n.h"
#include "../../desktop-style.h"
#define KW_VERSION 2
#define KW_INPUT_BYTES 64
typedef struct {int x,y,w,h;} KwRect;
typedef struct {char text[KW_INPUT_BYTES];unsigned length,cursor;} KwInput;
typedef struct {unsigned count,selected,top,rows,line_height;} KwList;
typedef struct {KwRect r;int dragging,offset;unsigned top,total,rows;} KwScroll;
typedef struct {unsigned current,count;} KwFocus;
/* One live group per panel. Add controls in tab order. Bounds and IDs
 * survive until the next layout. Labels are borrowed through kw_paint.
 * A null label registers an app-painted field or list. Zero means no focus. */
enum {KW_PANEL_LIMIT=24, KW_MOVED=-1};
typedef struct {KwRect bounds;const char *label;unsigned id;unsigned char role,disabled,field;} KwItem;
typedef struct {unsigned focus,count;int error;KwItem items[KW_PANEL_LIMIT];} KwPanel;
static inline void kw_reset(KwPanel *p){p->count=0;p->error=0;}
KwRect kw_cell(KwRect,unsigned columns,unsigned rows,unsigned index);
/* Choice controls keep the application value outside the view. A tab group
 * is a contiguous run of tabs in a panel. */
enum { KW_CHECKBOX=16, KW_TAB=18, KW_RADIO=24, KW_SWITCH=26 };
/* ID zero is a grid. One column stacks rows, one row arranges siblings.
 * Each grid owns a four-pixel gap. Nodes and labels belong to the caller. */
typedef struct KwNode {
 unsigned id;
 union {
  struct { unsigned char role,disabled; const char *label; };
  struct { unsigned char columns,count,padding; const struct KwNode *children; };
 };
} KwNode;
#define KW_GRID(cols,pad,items) {.children=(items),.columns=(cols),.count=sizeof(items)/sizeof *(items),.padding=(pad)}
/* Compose independent regions into one tab order. */
int kw_append(KwPanel *,KwRect,const KwNode *,const KuPair *,unsigned);
int kw_strip(KwPanel *,KwRect,const KwNode *,const KuPair *,unsigned);
#define KW_STRIP(panel,rect,node) kw_strip(panel,rect,node,ku_labels,sizeof ku_labels/sizeof *ku_labels)
#define KW_APPEND(panel,rect,node) kw_append(panel,rect,node,ku_labels,sizeof ku_labels/sizeof *ku_labels)
#define KW_ACTION(key,text,style,off) {.id=(key),.label=(text),.role=(style),.disabled=!!(off)}
int kw_layout(KwPanel *,KwRect,const KwNode *,const KuPair *,unsigned);
int kw_choice(KwPanel *,KwRect,unsigned,const char *,unsigned kind,int selected,int disabled);
int kw_add(KwPanel *,KwRect,unsigned,const char *,unsigned role,int disabled);
void kw_resolve(KwPanel *);
int kw_panel_event(KwPanel *,const KgEvent *);
int kw_paint(KwPanel *);
/* Sliders use a field from the panel and inclusive steps [0,last]. */
typedef struct {unsigned value,last;int dragging;} KwSlider;
int kw_slider_event(KwSlider *,KwPanel *,unsigned id,const KgEvent *);
void kw_draw_slider(KwRect,const KwSlider *,int focused);
int kw_confirm(KwPanel *,KwRect,unsigned accept,unsigned discard,unsigned cancel);
/* Table indices belong to the caller, so ordering never moves source data. */
typedef struct {KwList list;KwScroll scroll;KwRect body;unsigned column,descending;char headings[2][48];} KwTable;
typedef int (*KwCompare)(const void *,unsigned a,unsigned b,unsigned column);
void kw_table_layout(KwTable *,KwRect,unsigned line_height);
void kw_table_sort(KwTable *,unsigned *order,unsigned column,KwCompare,const void *);
int kw_table_event(KwTable *,const KgEvent *,int focused);
void kw_table_header(KwPanel *,KwRect,KwTable *,unsigned first_id,const char *,const char *);
void kw_table_selection(const KwTable *,int focused);
int kw_inside(KwRect,int,int);
int kw_focus(KwFocus *,const KgEvent *);
int kw_input(KwInput *,const KgEvent *);
int kw_insert(KwInput *,const char *,unsigned);
void kw_reveal(KwList *);
int kw_list_index(const KwList *,KwRect,const KgEvent *,unsigned);
int kw_context_row(KwList *,KwRect,const KgEvent *);
int kw_list(KwList *,KwRect,const KgEvent *);
int kw_scroll(KwScroll *,const KgEvent *);
int kw_button(unsigned,const KgEvent *);
int kw_dialog(const KgEvent *);
enum { KW_SECONDARY = DESKTOP_BUTTON_SECONDARY, KW_PRIMARY = DESKTOP_BUTTON_PRIMARY, KW_DANGER = DESKTOP_BUTTON_DANGER };
enum { KW_FOCUSED = DESKTOP_CONTROL_FOCUSED, KW_DISABLED = DESKTOP_CONTROL_DISABLED, KW_PRESSED = DESKTOP_CONTROL_PRESSED };
void kw_text(int,int,const char *,unsigned,u32);
void kw_readable(int,int,const char *,unsigned,u32);
void kw_draw_focus(KwRect);
int kw_draw_button(KwRect,unsigned,const char *,unsigned,unsigned);
void kw_draw_input(KwRect,const KwInput *,int);
void kw_draw_scroll(const KwScroll *);
int kw_progress_cancel(const KgEvent *,unsigned);
void kw_draw_progress(KwRect,const char *,unsigned,unsigned,unsigned);
void kw_draw_dialog(unsigned,unsigned,const char *,const char *);
#endif
