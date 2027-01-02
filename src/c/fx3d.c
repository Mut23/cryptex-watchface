#include "fx3d.h"

// The 3D effect follows BraininaBowl/Pebble-Rotomotion-Public (GPL-3.0): its shader layer
// captures the framebuffer and re-maps every pixel so a flat face reads as a curved surface.
// Here it runs at the END of canvas_update() instead of in a separate layer: Cryptex draws
// everything in one layer, so a second layer would not be marked dirty on every spin frame.
//
// Only the top and bottom bands are warped. The middle stays flat so the time row remains
// readable and the per-frame cost fits inside the 30 ms animation budget. Row info is fetched
// once per row (the source row depends only on y), not once per pixel as in the original.

#define WARP_SPAN 40      // columns either side of the centre that get remapped
#define FLAT_BAND 26      // rows around the centre that stay flat

static uint8_t s_bg8;     // fill colour for out-of-range samples, 0b11RRGGBB
static uint8_t s_bg1;     // same on 1-bit panels (0 = black)

static uint8_t pixel_get(const GBitmapDataRowInfo *info, GBitmapFormat fmt, int x) {
  if (x < info->min_x || x > info->max_x) return fmt == GBitmapFormat1Bit ? s_bg1 : s_bg8;
  if (fmt == GBitmapFormat1Bit) return (info->data[x >> 3] >> (x & 7)) & 1;
  if (fmt == GBitmapFormat8Bit || fmt == GBitmapFormat8BitCircular) return info->data[x];
  return s_bg8;
}

static void pixel_set(const GBitmapDataRowInfo *info, GBitmapFormat fmt, int x, uint8_t v) {
  if (x < info->min_x || x > info->max_x) return;
  if (fmt == GBitmapFormat1Bit) {
    uint8_t mask = (uint8_t)(1 << (x & 7));
    if (v) info->data[x >> 3] |= mask;
    else info->data[x >> 3] &= (uint8_t)~mask;
  } else if (fmt == GBitmapFormat8Bit || fmt == GBitmapFormat8BitCircular) {
    info->data[x] = v;
  }
}

#if defined(PBL_COLOR)
// Weighted average on the 0b11RRGGBB palette's 2-bit channels. Used for the edge shading
// that makes the surface turn away from the light, as in Rotomotion's dropShadow.
static uint8_t blend8(uint8_t a, uint8_t b, int wa, int wb) {
  int total = wa + wb;
  int r = (((a >> 4) & 3) * wa + ((b >> 4) & 3) * wb + total / 2) / total;
  int g = (((a >> 2) & 3) * wa + ((b >> 2) & 3) * wb + total / 2) / total;
  int bl = ((a & 3) * wa + (b & 3) * wb + total / 2) / total;
  return (uint8_t)(0xC0 | (r << 4) | (g << 2) | bl);
}
#endif

void fx3d_apply(GContext *ctx, uint8_t mode, uint8_t shadow, uint8_t backdrop) {
  if (mode == FX3D_OFF || mode >= FX3D_COUNT) return;
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) return;
  GBitmapFormat fmt = gbitmap_get_format(fb);
  GRect bounds = gbitmap_get_bounds(fb);
  int w = bounds.size.w, h = bounds.size.h;
  if (w < 16 || h < 16) {
    graphics_release_frame_buffer(ctx, fb);
    return;
  }

  bool bw = (fmt == GBitmapFormat1Bit);
  // Match the plate colour so a curved edge never introduces a black block on the grey
  // industrial face (the user removed every such black block earlier).
  s_bg8 = (backdrop == 1) ? GColorDarkGray.argb : GColorBlack.argb;
  s_bg1 = 0;
  int half_w = w / 2, half_h = h / 2;
  int span = WARP_SPAN < half_w ? WARP_SPAN : half_w;

  for (int y = 0; y < h; y++) {
    // Inverse mapping: for each destination row, find the source row on the flat face.
    // The divisor yUse shrinks towards the top and bottom edges, which is what produces
    // the perspective compression of a cylinder.
    int yUse, ySet, yGet;
    if (y < half_h) {
      yUse = half_h - y;
      ySet = half_h - y - 1;
      if (mode == FX3D_BANNER) {
        yUse = -yUse;
        yGet = (ySet != 0) ? ySet - half_h / ySet : ySet;
      } else {
        yGet = (yUse != 0) ? ySet - half_h / yUse : ySet;
      }
    } else {
      yUse = h - y;
      ySet = y;
      yGet = (yUse != 0) ? ySet + half_h / yUse : ySet;
    }
    if (yUse == 0 || ySet < 0 || ySet >= h) continue;
    if (ySet > half_h - FLAT_BAND && ySet < half_h + FLAT_BAND) continue;

    GBitmapDataRowInfo dst = gbitmap_get_data_row_info(fb, ySet);
    bool src_ok = (yGet >= 0 && yGet < h);
    GBitmapDataRowInfo src = src_ok ? gbitmap_get_data_row_info(fb, yGet) : dst;
    uint8_t fill = bw ? s_bg1 : s_bg8;

    // Work from the centre outwards on both sides, so the warp never samples a pixel it
    // has already overwritten in this same frame.
    for (int d = 1; d < span; d++) {
      int useL = half_w - d, useR = half_w + d;
      int s = (d * 3) / yUse;   // signed: banner's upper half has a negative divisor
      int getL, getR;
      switch (mode) {
        case FX3D_CYLINDER: getL = useL - s + 1; getR = useR + s - 1; break;
        case FX3D_INVERTED: getL = useL + s - 1; getR = useR - s + 1; break;
        default:            getL = useL + s;     getR = useR - s;     break;  // banner
      }
      uint8_t cL = src_ok ? pixel_get(&src, fmt, getL) : fill;
      uint8_t cR = src_ok ? pixel_get(&src, fmt, getR) : fill;

#if defined(PBL_COLOR)
      if (shadow && !bw) {
        if (ySet < 19 || ySet > h - 19) {
          cL = blend8(cL, s_bg8, 1, 2); cR = blend8(cR, s_bg8, 1, 2);
        } else if (ySet < 25 || ySet > h - 25) {
          cL = blend8(cL, s_bg8, 3, 1); cR = blend8(cR, s_bg8, 3, 1);
        }
      }
#else
      (void)shadow;
#endif
      pixel_set(&dst, fmt, useL, cL);
      pixel_set(&dst, fmt, useR, cR);
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}
