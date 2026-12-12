#ifndef KGUI32_DESKTOP_PALETTE_H
#define KGUI32_DESKTOP_PALETTE_H
/* The 16 DOS colours and 216-entry client RGB cube keep their indices.
 * Only the KGUI32 driver uses the last 24 entries for the desktop. */
enum {
 KG_SLATE, KG_INK, KG_BLUE, KG_TEAL, KG_CORAL, KG_GOLD, KG_VIOLET,
 KG_MIST, KG_RULE, KG_FROST, KG_STEEL, KG_NIGHT, KG_CYAN, KG_SKY
};
static const unsigned kg_desktop_palette[]={
 0x17243e,0x243754,0x255cca,0x087e81,0xc44956,0xffca70,0x734abb,
 0xe9eff9,0xb3c4dd,0xf9fbff,0x384d6d,0x101a32,0x67e1db,
 /* Dusk, from the upper sky to the waterline. */
 0x183661,0x21457a,0x31548e,0x4966a2,0x6279b8,0x8787c4,
 0xb492c6,0xdc9cb8,0xffafa4,0xffc69f,0xffe3b2
};
_Static_assert(sizeof kg_desktop_palette/sizeof *kg_desktop_palette==256-232,"PEGC palette size");
#endif
