#ifndef FM_SELECTION_HOLD_H
#define FM_SELECTION_HOLD_H
#include <stdint.h>

// Front-touch coordinates are twice the screen resolution. Cancel a hold
// after 12 screen pixels so scrolling cannot accidentally select a row.
struct SelectionHold {
    bool active = false;
    int id = -1, x = 0, y = 0;
    uint64_t started = 0;
    void Cancel() { active = false; }
    void Begin(int touchId, int px, int py, uint64_t now) {
        id = touchId; x = px; y = py; started = now; active = true;
    }
    bool Update(int count, int touchId, int px, int py, uint64_t now) {
        if (!active) return false;
        int64_t dx = (int64_t)px - x, dy = (int64_t)py - y;
        if (count != 1 || touchId != id || dx * dx + dy * dy > 24 * 24 || now < started) {
            Cancel(); return false;
        }
        if (now - started < 1000000) return false;
        Cancel(); return true;
    }
};
#endif
