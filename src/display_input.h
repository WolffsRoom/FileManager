#ifndef FM_DISPLAY_INPUT_H
#define FM_DISPLAY_INPUT_H
#include <psp2/touch.h>
#include <psp2/ctrl.h>
#include "core/display_idle.h"
static inline bool DisplayWakeInput() {
	SceTouchData touch={};SceCtrlData pad={};
	return (sceTouchPeek(SCE_TOUCH_PORT_FRONT,&touch,1)>0 && touch.reportNum>0) ||
		(sceCtrlPeekBufferPositive(0,&pad,1)>0 && fm_display_controls_active(pad.buttons,pad.lx,pad.ly,pad.rx,pad.ry));
}
#endif
