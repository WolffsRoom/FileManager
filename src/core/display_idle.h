#ifndef FM_DISPLAY_IDLE_H
#define FM_DISPLAY_IDLE_H
#include <stdint.h>
static inline bool fm_display_controls_active(uint32_t buttons,uint8_t lx,uint8_t ly,uint8_t rx,uint8_t ry) {
	return buttons || lx<80 || lx>176 || ly<80 || ly>176 || rx<80 || rx>176 || ry<80 || ry>176;
}
static inline bool fm_display_idle_due(bool enabled,bool eligible,bool input,uint64_t now,uint64_t *since) {
	if(!enabled || !eligible || input || !*since || now<*since){*since=now;return false;}
	return now-*since>=30000000ULL;
}
#endif
