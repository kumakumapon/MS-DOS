/* Private CPL3 command sheets and optional context popups. */
#ifndef KG_MENU_H
#define KG_MENU_H
#include "protocol.h"
#include "i18n.h"
#include "../../desktop-style.h"
#define KM_MAX 24u
#define KM_ITEM 24576u
#define KM_SECTION 24612u
#define KM_BACK 24608u
#define KM_PREV 24609u
#define KM_NEXT 24610u
#define KM_ROW_HEIGHT (DESKTOP_CONTROL_HEIGHT + DESKTOP_SPACE_SMALL)
#define KM_LARGE_ROW_HEIGHT 68u
typedef struct {const char *label;unsigned type,key,control;} KmItem;
typedef struct {const char *title;unsigned first,count;} KmSection;
typedef struct {const KmItem *items;unsigned count,open,enabled,selected,rows;const KuPair *labels;unsigned label_count,disabled,checked,keyboard,large;
 const KmSection *bar;
 unsigned section,offset;
 const char *caption;
} KmMenu;
/* Two additional groups follow the unfiltered All tab. */
typedef int (*KmHandler)(KmMenu *,KgEvent *,unsigned *);
void kg_menu_install(const KmSection *,KmHandler);
int kg_submit_frame(void);
/* Resolve a row before opening its popup. NULL keeps the app menu. */
void kg_menu_context(KmMenu *(*resolve)(const KgEvent *));
void kg_menu_bar(const KmSection groups[2]);
KmMenu km_page(const KmMenu *);
int km_bar_event(KmMenu *,KgEvent *,unsigned);
void km_layout(KmMenu *,unsigned);
/* 0: application event, 1: sheet owns event, 2: selected application command. */
int km_event(KmMenu *,KgEvent *,unsigned);
void km_draw(const KmMenu *);
void km_draw_bar(const KmMenu *);
void kg_menu(const KmItem *,unsigned);
void kg_menu_enable(unsigned);
void kg_menu_state(unsigned enabled,unsigned checked);
void kg_menu_labels(const KuPair *,unsigned);
#endif
