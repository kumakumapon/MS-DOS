#include <assert.h>
#include <string.h>
#include "sdk/widgets.h"
unsigned ku_language;
static void layout_test(void){
 KwPanel p={.focus=1};
 KwNode row[]={{.id=1,.role=KW_RADIO+1,.label="A"},{.id=2,.role=KW_RADIO,.label="B",.disabled=1},{.id=3,.role=KW_RADIO,.label="C"}};
 KwNode stack[]={KW_GRID(3,0,row),{.id=4,.role=KW_SWITCH,.label="Switch"}};
 KwNode root=KW_GRID(1,4,stack);
 KuPair labels[]={{"Switch","Translated"}};
 KwRect r={0,0,328,100};
 ku_language=1;
 assert(!kw_layout(&p,r,&root,labels,1)&&p.count==4);
 assert(p.items[0].bounds.x==4&&p.items[3].bounds.w==320&&p.items[3].bounds.y==52);
 assert(!strcmp(p.items[3].label,"Translated"));
 KgEvent key={.type=KG_KEY,.key=259};
 assert(kw_panel_event(&p,&key)==3&&p.focus==3);
 key.key=258;assert(kw_panel_event(&p,&key)==1);
 key.key=9;assert(kw_panel_event(&p,&key)==KW_MOVED&&p.focus==3);
 ku_language=0;
 assert(!kw_layout(&p,r,&root,labels,1)&&p.focus==3&&!strcmp(p.items[3].label,"Switch"));
 assert(kw_layout(&p,(KwRect){0,0,48,80},&root,labels,1)<0&&!kw_panel_event(&p,&key));
 root.children=&root;root.count=1;
 assert(kw_layout(&p,r,&root,labels,1)<0);
}
static void panel_test(void){
 KwRect grid={8,12,329,75};
 KwRect a=kw_cell(grid,3,2,0),b=kw_cell(grid,3,2,1),c=kw_cell(grid,3,2,5);
 assert(a.x==8&&a.y==12&&a.x+a.w+4==b.x&&a.y+a.h+4==c.y);
 assert(c.x+c.w==337&&c.y+c.h==87);
 assert(!kw_cell(grid,3,2,6).w&&!kw_cell(grid,0,2,0).h&&!kw_cell(grid,3,0,0).w);
 assert(!kw_cell((KwRect){0,0,4,4},3,1,0).w);
 KwPanel p={0};
 KgEvent key={.type=KG_KEY,.key=9},click={.type=KG_MOUSE,.key=1};
 assert(!kw_panel_event(&p,&key));
 assert(kw_add(&p,a,0,"Zero",0,0)<0&&kw_add(&p,a,~0u,"Invalid",0,0)<0);
 assert(!kw_add(&p,a,33,0,0,0)&&kw_add(&p,a,33,"Duplicate",0,0)<0);
 assert(p.error<0&&!kw_panel_event(&p,&key));
 kw_reset(&p);assert(!p.error&&!kw_add(&p,a,33,0,0,0));
 assert(!kw_add(&p,b,14,"Pending",KW_PRIMARY,1));
 assert(!kw_add(&p,c,51,"Cancel",KW_SECONDARY,0));
 assert(kw_panel_event(&p,&key)==KW_MOVED&&p.focus==33);
 key.key=' ';assert(!kw_panel_event(&p,&key));
 key.key=9;assert(kw_panel_event(&p,&key)==KW_MOVED&&p.focus==51);
 key.control=KG_MOD_SHIFT;assert(kw_panel_event(&p,&key)==KW_MOVED&&p.focus==33);
 p.focus=0;assert(kw_panel_event(&p,&key)==KW_MOVED&&p.focus==51);
 key.key=13;assert(kw_panel_event(&p,&key)==51);
 key.key=' ';assert(kw_panel_event(&p,&key)==51);
 click.control=14;assert(!kw_panel_event(&p,&click)&&p.focus==51);
 click.control=0;click.x=a.x;click.y=a.y;
 assert(!kw_panel_event(&p,&click)&&p.focus==33);
 click.control=51;assert(kw_panel_event(&p,&click)==51);
 p.count--;kw_resolve(&p);assert(p.focus==33&&!kw_panel_event(&p,&click));
 p.items[0].disabled=1;kw_resolve(&p);assert(!p.focus);
 p.items[1].disabled=0;p.focus=33;kw_resolve(&p);assert(p.focus==14);
 kw_reset(&p);
 for(unsigned i=1;i<=KW_PANEL_LIMIT;i++)assert(!kw_add(&p,a,i,"Key",0,0));
 assert(kw_add(&p,a,99,"Overflow",0,0)<0&&p.count==KW_PANEL_LIMIT);
}
static int compare(const void *ctx,unsigned a,unsigned b,unsigned col){
 const int *scores=ctx;assert(col==1);
 return scores[a]-scores[b];
}
static void advanced_controls(void){
 KwPanel p={.focus=1};
 KwRect r={8,8,300,32};
 assert(!kw_choice(&p,kw_cell(r,4,1,0),1,"Edit",KW_TAB,1,0));
 assert(!kw_choice(&p,kw_cell(r,4,1,1),2,"Other",KW_TAB,0,1));
 assert(!kw_choice(&p,kw_cell(r,4,1,2),3,"Table",KW_TAB,0,0));
 assert(!kw_choice(&p,kw_cell(r,4,1,3),4,"Show",KW_CHECKBOX,0,0));
 KgEvent e={.type=KG_KEY,.key=259};
 assert(kw_panel_event(&p,&e)==3&&p.focus==3);
 assert(kw_panel_event(&p,&e)==KW_MOVED&&p.focus==3);
 e.key=258;assert(kw_panel_event(&p,&e)==1);
 e=(KgEvent){.type=KG_MOUSE,.control=2,.key=1};assert(!kw_panel_event(&p,&e)&&p.focus==1);
 e.control=4;assert(kw_panel_event(&p,&e)==4);
 e=(KgEvent){.type=KG_KEY,.key=' '};assert(kw_panel_event(&p,&e)==4);
 KwSlider slider={.last=3};
 assert(!kw_add(&p,(KwRect){10,48,112,32},5,0,0,0));
 e=(KgEvent){.type=KG_MOUSE,.key=1,.x=49,.y=62};
 assert(kw_slider_event(&slider,&p,5,&e)&&p.focus==5&&slider.value==1&&slider.dragging);
 e.type=KG_POINTER;e.x=900;assert(kw_slider_event(&slider,&p,5,&e)&&slider.value==3);
 e.x=-10;assert(kw_slider_event(&slider,&p,5,&e)&&!slider.value);
 e.key=0;assert(!kw_slider_event(&slider,&p,5,&e)&&!slider.dragging);
 e=(KgEvent){.type=KG_KEY,.key=261};
 assert(kw_slider_event(&slider,&p,5,&e)&&slider.value==3);
 e.key=258;assert(kw_slider_event(&slider,&p,5,&e)&&slider.value==2);
 e.key=260;assert(kw_slider_event(&slider,&p,5,&e)&&!slider.value);
 e.key=259;assert(kw_slider_event(&slider,&p,5,&e)&&slider.value==1);
 slider.dragging=1;e=(KgEvent){.type=KG_FOCUS};assert(!kw_slider_event(&slider,&p,5,&e)&&!slider.dragging);
 slider.dragging=1;e.type=KG_RESIZE;assert(!kw_slider_event(&slider,&p,5,&e)&&!slider.dragging);
 KwTable table={.list={.count=5,.selected=2}};
 unsigned order[]={0,1,2,3,4};const int scores[]={4,3,1,3,2};
 kw_table_layout(&table,(KwRect){4,36,200,48},24);
 assert(table.list.rows==2&&table.list.top==1);
 kw_table_sort(&table,order,1,compare,scores);
 assert(!memcmp(order,(unsigned[]){2,4,1,3,0},sizeof order)&&table.list.selected==0);
 kw_table_sort(&table,order,1,compare,scores);
 assert(!memcmp(order,(unsigned[]){0,1,3,4,2},sizeof order)&&table.list.selected==4&&table.list.top==3);
 kw_table_sort(&table,order,0,compare,scores);
 assert(table.descending&&table.list.selected==4);
 kw_table_layout(&table,(KwRect){4,36,200,48},24);
 e=(KgEvent){.type=KG_MOUSE,.key=1,.x=12,.y=44};
 assert(!kw_table_event(&table,&e,0)&&table.list.selected==4);
 assert(kw_table_event(&table,&e,1)&&table.list.selected==3);
 kw_table_layout(&table,(KwRect){4,36,200,400},16);assert(table.list.rows==9);
}
int main(void){
 layout_test();panel_test();advanced_controls();
 KwInput input={0};KgEvent e={.type=KG_KEY,.key='b'};
 assert(kw_input(&input,&e)==2);e.key=260;assert(kw_input(&input,&e)==1);e.key='a';kw_input(&input,&e);
 assert(!strcmp(input.text,"ab")&&input.cursor==1);e.key=264;kw_input(&input,&e);assert(!strcmp(input.text,"a"));
 e.key=8;kw_input(&input,&e);assert(!input.length&&!input.cursor&&!input.text[0]);
 for(int i=0;i<80;i++){e.key='x';kw_input(&input,&e);}assert(input.length==63&&input.text[63]==0);
 input=(KwInput){0};assert(kw_insert(&input,"A\x93\xfa\x96\x7b",5)==2&&input.length==5);
 e.key=258;kw_input(&input,&e);assert(input.cursor==3);e.key=8;kw_input(&input,&e);assert(input.cursor==1&&input.length==3&&!memcmp(input.text,"A\x96\x7b",3));
 e.key=264;kw_input(&input,&e);assert(input.length==1&&input.cursor==1&&!strcmp(input.text,"A"));
 assert(!kw_insert(&input,"\x81",1)&&input.length==1);assert(!kw_insert(&input,"\n",1)&&input.length==1);
 char full[62];memset(full,'x',sizeof full);assert(kw_insert(&input,full,sizeof full)==2&&input.length==63);assert(!kw_insert(&input,"\x93\xfa",2)&&input.length==63);
 KwFocus f={.count=3};e.key=9;assert(kw_focus(&f,&e)&&f.current==1);kw_focus(&f,&e);kw_focus(&f,&e);assert(!f.current);e.control=KG_MOD_SHIFT;kw_focus(&f,&e);assert(f.current==2);e.control=0;
 KwList l={.count=100,.rows=5};e.key=263;kw_list(&l,(KwRect){0,0,80,80},&e);assert(l.selected==5&&l.top==1);
 e.key=261;kw_list(&l,(KwRect){0,0,80,80},&e);assert(l.selected==99&&l.top==95);
 l.count=0;kw_reveal(&l);assert(!l.selected&&!l.top);
 KwScroll s={.r={10,20,20,112},.total=100,.rows=5};
 e=(KgEvent){.type=KG_MOUSE,.x=15,.y=39,.key=1};assert(kw_scroll(&s,&e)&&s.dragging);
 e.type=KG_POINTER;e.x=-200;e.y=1000;assert(kw_scroll(&s,&e)&&s.top==95);
 e.key=0;assert(kw_scroll(&s,&e));assert(!s.dragging);
 e=(KgEvent){.type=KG_MOUSE,.x=15,.y=120,.key=1};kw_scroll(&s,&e);assert(s.top==95);
 s.total=2;s.top=0;e.y=40;kw_scroll(&s,&e);e.type=KG_POINTER;e.y=-100;kw_scroll(&s,&e);assert(!s.top);
 e=(KgEvent){.type=KG_FOCUS};kw_scroll(&s,&e);assert(!s.dragging);
 e=(KgEvent){.type=KG_MOUSE,.key=1,.control=900};assert(kw_dialog(&e));e.key=0;assert(!kw_dialog(&e));
 return 0;
}
