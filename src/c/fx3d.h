#ifndef FX3D_H
#define FX3D_H

#include <pebble.h>

// A Rotomotion-style 3D surface effect, applied as a post-process to the finished frame.
// Numeric values are stable: they are stored in Settings and sent by the settings page.
enum { FX3D_OFF, FX3D_CYLINDER, FX3D_INVERTED, FX3D_BANNER, FX3D_COUNT };

// mode: FX3D_*; shadow: 0/1; backdrop: BACKDROP_* (chooses the out-of-range fill colour).
// Call at the very end of canvas_update(), after every glyph and plate line is drawn.
void fx3d_apply(GContext *ctx, uint8_t mode, uint8_t shadow, uint8_t backdrop);

#endif
