#include "../registry.h"

unsigned launcher_count(void){
 return LAUNCHER_BUTTONS+!!shell_app(ACT_EXTRA);
}
Rect scene_launcher_button(unsigned index){
 if(index>=LAUNCHER_SEARCH&&shell_app(ACT_EXTRA))
  return (Rect){10+106*(int)(index-LAUNCHER_SEARCH),37,100,34};
 if(index==LAUNCHER_SEARCH)return (Rect){10,37,192,34};
 if(index==LAUNCHER_MEMO)return (Rect){208,37,114,34};
 return (Rect){10+(int)(index%2)*158,77+(int)(index/2)*36,154,34};
}
int scene_launcher_action(unsigned index){
 static const unsigned char actions[LAUNCHER_BUTTONS]={ACT_NONE,ACT_WORDS,ACT_CALCULATOR,ACT_CLOCK,
  ACT_SHELL,ACT_FILES,ACT_EDITOR,ACT_IMAGE,ACT_SHELL32,ACT_CALENDAR,ACT_NONE,ACT_MEMO};
 return index==LAUNCHER_BUTTONS?ACT_EXTRA:actions[index];
}
