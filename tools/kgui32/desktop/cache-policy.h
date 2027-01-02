#pragma once
/* Optional raster copies live in the desktop heap. Keep space for live
 * frames when XMS is tight or broken into small extents. A 256 KiB
 * recovery margin avoids repeated rebuilds around either threshold. */
enum { CACHE_NORMAL=448*1024, CACHE_SMALL=192*1024 };
static inline unsigned cache_budget(unsigned previous,unsigned free_kib,unsigned largest_kib){
 unsigned room=largest_kib<free_kib?largest_kib:free_kib;
 if(room<1024||(!previous&&room<1280))return 0;
 if(room<2048||(previous<CACHE_NORMAL&&room<2304))return CACHE_SMALL;
 return CACHE_NORMAL;
}
/* Debounce transient gaps between closing and relaunching an application. */
static inline unsigned trim_delay(unsigned free_kib,unsigned largest,unsigned dos,unsigned slots){
 unsigned room=free_kib<largest?free_kib:largest;
 if(room<1024||dos<16)return 2;
 if(room<2048||dos<32)return 4;
 return slots>=8?8:30;
}
static inline int idle_tail_ready(unsigned *age,int unused,unsigned delay){
 if(!unused)*age=0;
 else if(++*age>=delay){*age=0;return 1;}
 return 0;
}
static inline int cache_older(unsigned now,unsigned a,unsigned b){
 return now-a>now-b;
}
