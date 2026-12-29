#ifndef KG_DESKTOP_STATE_POLICY_H
#define KG_DESKTOP_STATE_POLICY_H
#include "../sdk/preferences.h"

/* Keep wallpaper access read-only and restricted to the original file.
 * The remaining entries use normal revision-checked state operations. */
static int gui_state_request(const K32Io *r){
 static const char names[][13]={KG_WALL_FILE,KG_PREFERENCES_FILE,KG_LAYOUT_FILE,KG_PINS_FILE,KG_HISTORY_FILE};
 unsigned first=r->operation==K32_IO_OPEN&&!r->flags?0:1;
 for(unsigned i=first;i<sizeof names/sizeof names[0];i++){
  unsigned j=0;while(names[i][j]&&r->name[j]==names[i][j])j++;
  if(!r->name[j]&&!names[i][j])return 1;
 }
 return 0;
}
#endif
