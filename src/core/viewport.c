#include "core/viewport.h"

#ifdef EB_RUNTIME_VIEWPORT
int eb_viewport_width = EB_VIEWPORT_DEFAULT_WIDTH;
int eb_viewport_height = EB_VIEWPORT_DEFAULT_HEIGHT;
#endif

bool viewport_size_valid(int w, int h) {
    return w >= SNES_WIDTH && w <= EB_VIEWPORT_MAX_WIDTH && (w - SNES_WIDTH) % 16 == 0 &&
           h >= SNES_HEIGHT && h <= EB_VIEWPORT_MAX_HEIGHT && (h - SNES_HEIGHT) % 16 == 0;
}

static int pending_w, pending_h; /* 0: nothing pending */

bool viewport_set(int w, int h) {
    if (!viewport_size_valid(w, h))
        return false;
#ifdef EB_RUNTIME_VIEWPORT
    eb_viewport_width = w;
    eb_viewport_height = h;
    return true;
#else
    return w == EB_VIEWPORT_WIDTH && h == EB_VIEWPORT_HEIGHT;
#endif
}

bool viewport_request(int w, int h) {
    if (!viewport_size_valid(w, h))
        return false;
    if (w == EB_VIEWPORT_WIDTH && h == EB_VIEWPORT_HEIGHT) {
        pending_w = pending_h = 0;
        return true;
    }
    pending_w = w;
    pending_h = h;
    return true;
}

bool viewport_apply_pending(void) {
    if (!pending_w)
        return false;
    bool changed = viewport_set(pending_w, pending_h);
    pending_w = pending_h = 0;
    return changed;
}

void viewport_requested(int *w, int *h) {
    *w = pending_w ? pending_w : EB_VIEWPORT_WIDTH;
    *h = pending_h ? pending_h : EB_VIEWPORT_HEIGHT;
}
