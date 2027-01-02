#ifndef KGUI32_SHELL_UI_H
#define KGUI32_SHELL_UI_H
#include "scene.h"

enum { SHELL_CLOSED, SHELL_KUMA, SHELL_SEARCH, SHELL_SWITCH, SHELL_ABOUT, SHELL_RECENT, SHELL_REBOOT, SHELL_OPEN, SHELL_TASKS, SHELL_END, SHELL_NOTICES, SHELL_DESKTOP, SHELL_PACKAGES, SHELL_PACKAGE_CONFIRM, SHELL_APPS, SHELL_TXT, SHELL_BMP, SHELL_CSV };
enum { SHELL_ROWS=6, DOCUMENT_ITEM=2048 };
#include "registry.h"
void shell_choose(Scene *,const ShellDocument *);
Rect desktop_choice(unsigned);
int desktop_enabled(const Scene *,unsigned);
int shell_status_y(const Scene *);
Rect shell_taskbar(const Scene *);
Rect shell_button(const Scene *);
Rect shortcut_button(unsigned);
int shell_shortcut(const Scene *,unsigned);
Rect notice_button(const Scene *);
Rect resident_button(const Scene *);
int shell_resident(const Scene *,unsigned *);
void shell_badge_damage(Scene *);
unsigned shell_unread(const Scene *);
void shell_notice(Scene *,unsigned);
const ShellApp *shell_default(const Scene *,unsigned);
unsigned shell_settings(const Scene *);
void shell_restore_settings(Scene *,unsigned);
Rect shell_panel(const Scene *);
static inline unsigned shell_image_need(unsigned image){return image&&image<=4100?image+20:~0u;}
unsigned shell_image_room(const GuiStatus *,unsigned dos_kib,unsigned empty,unsigned grow,unsigned image);
unsigned shell_app_room(const GuiStatus *,unsigned dos_kib,unsigned empty,unsigned grow);
unsigned shell_block_share(const GuiStatus *);
Rect shell_row(unsigned row);
Rect switch_card(unsigned index);
void shell_context(Scene *,int id,int y);
Rect shell_close(const Scene *);
void shell_tasks(Scene *);
void shell_tree_order(Scene *);
void shell_packages(Scene *);
const char *shell_package_action(unsigned);
void shell_search(Scene *);
unsigned shell_count(const Scene *s);
int shell_item(const Scene *s, unsigned index);
const char *shell_label(const Scene *s, unsigned index);
void shell_record_launch(Scene *,int);
int shell_pinned(const Scene *,int);
const ShellDocument *shell_document(const Scene *,int);
int shell_accept_document(Scene *,const ShellDocument *);
int shell_follow_move(Scene *,const char *,const char *);
int shell_restore_history(Scene *,const ShellHistory *);
int shell_history_valid(const ShellHistory *);
void shell_timer(Scene *,unsigned modifiers);
int shell_key(Scene *s, const GuiEvent *e);
int shell_mouse(Scene *s, const GuiEvent *e, int down);
int shell_valid_document(const ShellDocument *);
#endif
