#include <pebble.h>
#include <string.h>
#include "sfx.h"

// Mut's Slides Time: a four-by-five grid of block digits, like numbered rings.
// The middle row is the time; the rows either side carry the date, weather, steps or
// battery; the top and bottom bands are warning tape with no digits on them.

#define ROWS 5
#define COLS 4
#define TIME_ROW 2
#define BT_ROW 1     // reads NOBT while the phone is out of reach
#define BATTERY_LOW 30   // battery digits turn orange at or below this percentage

enum {
  ROW_RANDOM, ROW_DAY, ROW_DATE, ROW_TEMP, ROW_STEPS, ROW_BATTERY, ROW_BLANK, ROW_YEAR, ROW_BATTERY_TEMP,
  ROW_KIND_COUNT
};
enum { STYLE_NONE, STYLE_BAR, STYLE_FRAME, STYLE_COUNT };
// When the mechanical sound is allowed to play. The sound switch itself turns it off entirely.
enum { SFX_MODE_MINUTE, SFX_MODE_HOUR, SFX_MODE_SCHEDULE, SFX_MODE_COUNT };
// The face behind the digits: the original plain black, the machined industrial plate, or
// the dark obsidian plate. Numeric values are stable, so saved settings keep their meaning.
enum { BACKDROP_NONE, BACKDROP_INDUSTRIAL, BACKDROP_DARK, BACKDROP_COUNT };
// Key 1 held an earlier settings layout; keys 2 and 3 are the temperature and its time.
// Key 5 had no sound options, key 6 added the on/off switch and volume, key 7 the conditions,
// key 8 the industrial column backdrop, key 9 the etched numerals, key 10 the inlay shade,
// and key 11 drops that shade now that the inlay is always drawn in its original colour.
// BACKDROP later became a three-way background choice; its byte and the layout are unchanged.
enum {
  PERSIST_TEMP = 2, PERSIST_STAMP = 3,
  PERSIST_SETTINGS = 5, PERSIST_SETTINGS_V2 = 6, PERSIST_SETTINGS_V3 = 7,
  PERSIST_SETTINGS_V4 = 8, PERSIST_SETTINGS_V5 = 9, PERSIST_SETTINGS_V6 = 10,
  PERSIST_SETTINGS_V7 = 11
};

typedef struct {
  uint8_t rows[ROWS];   // what each row shows (only the rows either side of the time are used)
  uint8_t style;        // how the time row is marked
  uint8_t animate;
  uint8_t day_first;    // 27 11 rather than 11 27
  uint8_t bt_alert;
  uint8_t accent;       // GColor8 argb
  uint8_t sfx_enabled;  // master switch: off means completely silent
  uint8_t sfx_volume;   // 0..100, speaker platforms only
  uint8_t sfx_mode;     // SFX_MODE_*: every spin, on the hour, or within a range of hours
  uint8_t sfx_start_hour, sfx_end_hour;   // inclusive, for SFX_MODE_SCHEDULE
  uint8_t backdrop;     // BACKDROP_*: plain black, industrial plate or dark plate
  uint8_t etched;       // digits cut into the plate rather than printed on it
} Settings;

// The layouts stored under earlier persist keys, kept so saved choices survive an upgrade.
typedef struct {
  uint8_t rows[ROWS];
  uint8_t style, animate, day_first, bt_alert, accent;
} SettingsV1;

typedef struct {
  uint8_t rows[ROWS];
  uint8_t style, animate, day_first, bt_alert, accent, sfx_enabled, sfx_volume;
} SettingsV2;

typedef struct {
  uint8_t rows[ROWS];
  uint8_t style, animate, day_first, bt_alert, accent, sfx_enabled, sfx_volume,
          sfx_mode, sfx_start_hour, sfx_end_hour;
} SettingsV3;

typedef struct {
  uint8_t rows[ROWS];
  uint8_t style, animate, day_first, bt_alert, accent, sfx_enabled, sfx_volume,
          sfx_mode, sfx_start_hour, sfx_end_hour, backdrop;
} SettingsV4;

typedef struct {
  uint8_t rows[ROWS];
  uint8_t style, animate, day_first, bt_alert, accent, sfx_enabled, sfx_volume,
          sfx_mode, sfx_start_hour, sfx_end_hour, backdrop, etched;
} SettingsV5;

// The last layout with the one-step-darker inlay option; it is a prefix of Settings plus
// one trailing byte, so upgrading copies the prefix and discards etch_shade.
typedef struct {
  uint8_t rows[ROWS];
  uint8_t style, animate, day_first, bt_alert, accent, sfx_enabled, sfx_volume,
          sfx_mode, sfx_start_hour, sfx_end_hour, backdrop, etched, etch_shade;
} SettingsV6;

// Each column is a ring of glyphs that spins as one piece. Rings that turn start together,
// each in a direction and for a distance picked at random, so they stop one after another.
// A ring always turns at least one full screen of rows so every glyph on show travels
// smoothly off and its replacement travels smoothly on.
#define STEPS_PER_ROW 4       // a ring moves in jumps of a quarter of a row, not a smooth glide
#define STEP_MS 30            // time per jump: a ring turns one row every 120 ms, at constant speed
#define MIN_FILLER 0          // random glyphs a ring passes through between the old ones and the new:
#define MAX_FILLER 4          // at least this many, at most this many
#define STRIP_MAX (ROWS + MAX_FILLER + ROWS)
#define FRAME_MS 30           // redraw interval while rings are spinning; a slow frame just jumps further

#define WEATHER_INTERVAL_MIN 30
#define WEATHER_RETRY_MIN 5
#define WEATHER_OVERDUE_SEC ((WEATHER_INTERVAL_MIN + 5) * 60)
#define WEATHER_STALE_SEC (3 * 60 * 60)

static Window *s_window;
static Layer *s_canvas;
static Settings s_settings;

static char s_cur[ROWS][COLS];      // what each cell shows once its ring is at rest

// A ring in motion: the glyphs passing the window, top to bottom, and how far it has to turn.
typedef struct {
  bool spinning;
  bool down;            // which way it is turning
  char strip[STRIP_MAX];
  uint8_t len;          // glyphs in the strip; the ring turns (len - ROWS) rows
  int32_t start;        // ms
} Ring;
static Ring s_rings[COLS];
static AppTimer *s_frame_timer;      // runs while any ring is spinning
static time_t s_epoch;               // launch time, so millisecond clocks fit in 32 bits
static bool s_sfx_playing;           // the current spin has sound, so play a click when it stops
static int s_last_hour = -1;         // hour seen on the previous minute tick, to spot an hour rollover

static bool s_connected;
static BatteryChargeState s_battery;
static int s_temp;
static time_t s_temp_stamp;   // 0 = no reading

// ------------------------------------------------------------------ glyphs --

// Block letters three cells wide and five tall, stored at twice that resolution (6x10) so a
// few letters can carry finer detail. Each byte is one row, bit 5 the leftmost column.
#define GLYPH_ROWS 10
#define GLYPH_COLS 6
static const uint8_t DIGITS[10][GLYPH_ROWS] = {
  {0b111111, 0b111111, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b111111, 0b111111},   // 0
  {0b111100, 0b111100, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b111111, 0b111111},   // 1
  {0b111111, 0b111111, 0b000011, 0b000011, 0b111111, 0b111111, 0b110000, 0b110000, 0b111111, 0b111111},   // 2
  {0b111111, 0b111111, 0b000011, 0b000011, 0b001111, 0b001111, 0b000011, 0b000011, 0b111111, 0b111111},   // 3
  {0b110011, 0b110011, 0b110011, 0b110011, 0b111111, 0b111111, 0b000011, 0b000011, 0b000011, 0b000011},   // 4
  {0b111111, 0b111111, 0b110000, 0b110000, 0b111111, 0b111111, 0b000011, 0b000011, 0b111111, 0b111111},   // 5
  {0b111111, 0b111111, 0b110000, 0b110000, 0b111111, 0b111111, 0b110011, 0b110011, 0b111111, 0b111111},   // 6
  {0b111111, 0b111111, 0b000011, 0b000011, 0b000011, 0b000011, 0b000011, 0b000011, 0b000011, 0b000011},   // 7
  {0b111111, 0b111111, 0b110011, 0b110011, 0b111111, 0b111111, 0b110011, 0b110011, 0b111111, 0b111111},   // 8
  {0b111111, 0b111111, 0b110011, 0b110011, 0b111111, 0b111111, 0b000011, 0b000011, 0b111111, 0b111111},   // 9
};
static const uint8_t LETTERS[26][GLYPH_ROWS] = {
  {0b111111, 0b111111, 0b110011, 0b110011, 0b111111, 0b111111, 0b110011, 0b110011, 0b110011, 0b110011},   // A
  {0b111100, 0b111100, 0b110011, 0b110011, 0b111100, 0b111100, 0b110011, 0b110011, 0b111100, 0b111100},   // B
  {0b111111, 0b111111, 0b110000, 0b110000, 0b110000, 0b110000, 0b110000, 0b110000, 0b111111, 0b111111},   // C
  {0b111100, 0b111100, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b111100, 0b111100},   // D
  {0b111111, 0b111111, 0b110000, 0b110000, 0b111100, 0b111100, 0b110000, 0b110000, 0b111111, 0b111111},   // E
  {0b111111, 0b111111, 0b110000, 0b110000, 0b111100, 0b111100, 0b110000, 0b110000, 0b110000, 0b110000},   // F
  {0b111111, 0b111111, 0b110000, 0b110000, 0b110011, 0b110011, 0b110011, 0b110011, 0b111111, 0b111111},   // G
  {0b110011, 0b110011, 0b110011, 0b110011, 0b111111, 0b111111, 0b110011, 0b110011, 0b110011, 0b110011},   // H
  {0b111111, 0b111111, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b111111, 0b111111},   // I
  {0b000011, 0b000011, 0b000011, 0b000011, 0b000011, 0b000011, 0b110011, 0b110011, 0b111111, 0b111111},   // J
  {0b110011, 0b110011, 0b110011, 0b110011, 0b111100, 0b111100, 0b110011, 0b110011, 0b110011, 0b110011},   // K
  {0b110000, 0b110000, 0b110000, 0b110000, 0b110000, 0b110000, 0b110000, 0b110000, 0b111111, 0b111111},   // L
  {0b110011, 0b111111, 0b111111, 0b111111, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011},   // M
  {0b110011, 0b111011, 0b111011, 0b111111, 0b111111, 0b110111, 0b110111, 0b110011, 0b110011, 0b110011},   // N
  {0b111111, 0b111111, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b111111, 0b111111},   // O
  {0b111111, 0b111111, 0b110011, 0b110011, 0b111111, 0b111111, 0b110000, 0b110000, 0b110000, 0b110000},   // P
  {0b111111, 0b111111, 0b110011, 0b110011, 0b110011, 0b110011, 0b110111, 0b110110, 0b111111, 0b111011},   // Q
  {0b111111, 0b111111, 0b110011, 0b110011, 0b111111, 0b111111, 0b111100, 0b110110, 0b110011, 0b110011},   // R
  {0b111111, 0b111111, 0b110000, 0b110000, 0b111111, 0b111111, 0b000011, 0b000011, 0b111111, 0b111111},   // S
  {0b111111, 0b111111, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100},   // T
  {0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b111111, 0b111111},   // U
  {0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b011110, 0b011110, 0b001100},   // V
  {0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b110011, 0b111111, 0b111111, 0b111111, 0b110011},   // W
  {0b110011, 0b110011, 0b110011, 0b110011, 0b001100, 0b001100, 0b110011, 0b110011, 0b110011, 0b110011},   // X
  {0b110011, 0b110011, 0b110011, 0b110011, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100, 0b001100},   // Y
  {0b111111, 0b111111, 0b000011, 0b000011, 0b001100, 0b001100, 0b110000, 0b110000, 0b111111, 0b111111},   // Z
};
static const uint8_t GLYPH_DASH[GLYPH_ROWS] = {0b000000, 0b000000, 0b000000, 0b000000, 0b111111, 0b111111, 0b000000, 0b000000, 0b000000, 0b000000};
static const uint8_t *glyph_for(char ch) {
  if (ch >= '0' && ch <= '9') return DIGITS[ch - '0'];
  if (ch >= 'A' && ch <= 'Z') return LETTERS[ch - 'A'];
  if (ch == '-') return GLYPH_DASH;
  return NULL;   // blank
}

// Draws a glyph w by h pixels with its top-left corner at (x, y), showing only the part
// between clip_top and clip_bot.
static void draw_glyph(GContext *ctx, char ch, int x, int y, int w, int h, int clip_top, int clip_bot) {
  const uint8_t *glyph = glyph_for(ch);
  if (!glyph) return;
  for (int r = 0; r < GLYPH_ROWS; r++) {
    int top = y + (r * h + GLYPH_ROWS / 2) / GLYPH_ROWS;
    int bot = y + ((r + 1) * h + GLYPH_ROWS / 2) / GLYPH_ROWS;
    if (top < clip_top) top = clip_top;
    if (bot > clip_bot) bot = clip_bot;
    if (bot <= top) continue;
    uint8_t bits = glyph[r];
    for (int c = 0; c < GLYPH_COLS;) {
      if (!(bits & (0x20 >> c))) { c++; continue; }
      int start = c;
      while (c < GLYPH_COLS && (bits & (0x20 >> c))) c++;
      int left = (start * w + GLYPH_COLS / 2) / GLYPH_COLS, right = (c * w + GLYPH_COLS / 2) / GLYPH_COLS;
      graphics_fill_rect(ctx, GRect(x + left, top, right - left, bot - top), 0, GCornerNone);
    }
  }
}

#if defined(PBL_COLOR)
// Etched / inlaid numerals to match the machined plate, in three clean layers. Light falls from
// the top-left: the dark wall of the groove is a black copy shifted 1 px up-left, the lit lip is
// a light-grey copy shifted 1 px down-right, and the coloured inlay is drawn last in its own
// original colour at the true position. No tooling striations inside the groove. `ink` comes
// from cell_ink(), so white digits, yellow/orange battery digits and the time-row accent all
// keep their colour. Only the colour platforms have the greys needed for the bevel.
#define ETCH_OFFSET 1
static void draw_glyph_etched(GContext *ctx, char ch, int x, int y, int w, int h,
                              int clip_top, int clip_bot, GColor ink) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  draw_glyph(ctx, ch, x - ETCH_OFFSET, y - ETCH_OFFSET, w, h, clip_top, clip_bot);
  graphics_context_set_fill_color(ctx, GColorLightGray);
  draw_glyph(ctx, ch, x + ETCH_OFFSET, y + ETCH_OFFSET, w, h, clip_top, clip_bot);
  graphics_context_set_fill_color(ctx, ink);
  draw_glyph(ctx, ch, x, y, w, h, clip_top, clip_bot);
}
#endif

// ----------------------------------------------------------------- content --

// What a row shows once the fixed rows are accounted for.
static int row_kind(int row) {
  // The outer bands show warning tape rather than digits, but stay random fillers so a
  // spinning strip still has glyphs to carry through the three visible rows.
  if (row == 0 || row == ROWS - 1) return ROW_RANDOM;
  int kind = s_settings.rows[row];
  return kind < ROW_KIND_COUNT ? kind : ROW_RANDOM;
}

static bool phone_lost_row(int row) {
  return row == BT_ROW && !s_connected && s_settings.bt_alert;
}

static bool temperature_shown(void) {
  for (int r = 0; r < ROWS; r++) {
    if (r == TIME_ROW) continue;
    if (row_kind(r) == ROW_TEMP || row_kind(r) == ROW_BATTERY_TEMP) return true;
  }
  return false;
}

// Fills a row with `text`. Every format below yields one character per column, so the grid
// stays full; anything shorter is right-aligned and padded with zeros.
static void put(char *row, const char *text) {
  int len = strlen(text);
  if (len > COLS) { text += len - COLS; len = COLS; }
  memset(row, '0', COLS - len);
  memcpy(row + COLS - len, text, len);
}

// Whether a cell holds a random digit (as opposed to the time or a piece of information).
static bool random_cell(int r) {
  return r != TIME_ROW && !phone_lost_row(r) && row_kind(r) == ROW_RANDOM;
}

static int steps_today(void) {
#if defined(PBL_HEALTH)
  time_t start = time_start_of_today(), now = time(NULL);
  if (health_service_metric_accessible(HealthMetricStepCount, start, now) & HealthServiceAccessibilityMaskAvailable) {
    return (int)health_service_sum_today(HealthMetricStepCount);
  }
#endif
  return -1;
}

static void build_row(char *row, int r, const struct tm *t) {
  static const char *const DAYS[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
  char text[16] = "";

  if (r == TIME_ROW) {
    int hour = t->tm_hour;
    if (!clock_is_24h_style()) hour = hour % 12 ? hour % 12 : 12;
    snprintf(text, sizeof(text), "%02d%02d", hour, t->tm_min);
    put(row, text);
    return;
  }
  if (phone_lost_row(r)) {
    put(row, "NOBT");
    return;
  }
  switch (row_kind(r)) {
    case ROW_DAY:    // FR27
      snprintf(text, sizeof(text), "%s%02d", DAYS[t->tm_wday], t->tm_mday);
      break;
    case ROW_DATE:   // 11 27 (two pairs in the four columns)
      if (s_settings.day_first) snprintf(text, sizeof(text), "%02d%02d", t->tm_mday, t->tm_mon + 1);
      else snprintf(text, sizeof(text), "%02d%02d", t->tm_mon + 1, t->tm_mday);
      break;
    case ROW_YEAR:
      snprintf(text, sizeof(text), "%04d", t->tm_year + 1900);
      break;
    case ROW_TEMP:   // 0041
      if (s_temp_stamp) snprintf(text, sizeof(text), "%04d", s_temp);
      else snprintf(text, sizeof(text), "----");
      break;
    case ROW_STEPS: {
      int steps = steps_today();
      if (steps < 0) snprintf(text, sizeof(text), "----");
      else if (steps > 9999) snprintf(text, sizeof(text), "%02dK%d", steps / 1000, steps % 1000 / 100);   // 12K4
      else snprintf(text, sizeof(text), "%d", steps);
      break;
    }
    case ROW_BATTERY:   // 0085, in yellow or orange
      snprintf(text, sizeof(text), "%04d", s_battery.charge_percent);
      break;
    case ROW_BATTERY_TEMP: {   // 8541: battery (yellow or orange) then temperature, two columns each
      int pct = s_battery.charge_percent > 99 ? 99 : s_battery.charge_percent;
      int temp = s_temp > 99 ? 99 : s_temp < -9 ? -9 : s_temp;
      if (s_temp_stamp) snprintf(text, sizeof(text), "%02d%02d", pct, temp);
      else snprintf(text, sizeof(text), "%02d--", pct);
      break;
    }
    case ROW_BLANK:
      memset(row, ' ', COLS);
      return;
    default:   // random digits: they change only when their ring spins, so keep what is there
      memcpy(row, s_cur[r], COLS);
      return;
  }
  put(row, text);
}

// --------------------------------------------------------------- animation --

static int32_t now_ms(void) {
  time_t seconds;
  uint16_t ms;
  time_ms(&seconds, &ms);
  return (int32_t)(seconds - s_epoch) * 1000 + ms;
}

// How many jumps a ring has made so far, out of the (len - ROWS) * STEPS_PER_ROW it will make.
static int spin_steps(const Ring *ring, int32_t now) {
  int total = (ring->len - ROWS) * STEPS_PER_ROW;
  int steps = (now - ring->start) / STEP_MS;
  return steps < 0 ? 0 : steps > total ? total : steps;
}

// Redraws while anything is spinning, and brings each ring to rest when its turn is over.
static void frame_tick(void *context) {
  s_frame_timer = NULL;
  int32_t now = now_ms();
  bool spinning = false;
  for (int c = 0; c < COLS; c++) {
    Ring *ring = &s_rings[c];
    if (!ring->spinning) continue;
    if (spin_steps(ring, now) >= (ring->len - ROWS) * STEPS_PER_ROW) ring->spinning = false;
    else spinning = true;
  }
  if (s_canvas) layer_mark_dirty(s_canvas);
  if (spinning) {
    s_frame_timer = app_timer_register(FRAME_MS, frame_tick, NULL);
  } else if (s_sfx_playing) {
    // The last ring has just locked in: one crisp mechanical detent click.
    s_sfx_playing = false;
    sfx_play_lock(s_settings.sfx_volume);
  }
}

// Sets ring c spinning from what it shows now to `next`, passing `filler` random glyphs on the way.
static void spin(int c, const char *next, bool down, int filler, int32_t start) {
  Ring *ring = &s_rings[c];
  char from[ROWS];
  for (int r = 0; r < ROWS; r++) from[r] = s_cur[r][c];   // a ring caught mid-turn restarts from its target
  // Top to bottom the strip is what comes into view first ... last. Turning downwards the new
  // glyphs arrive from above, so they sit at the top; turning upwards they sit at the bottom.
  const char *first = down ? next : from, *last = down ? from : next;
  int n = 0;
  for (int r = 0; r < ROWS; r++) ring->strip[n++] = first[r];
  for (int i = 0; i < filler; i++) ring->strip[n++] = '0' + rand() % 10;
  for (int r = 0; r < ROWS; r++) ring->strip[n++] = last[r];
  ring->len = n;
  ring->start = start;
  ring->down = down;
  ring->spinning = true;
}

// Whether the mechanical sound may play for a spin happening at time t. The master switch,
// the volume, Quiet Time and the chosen condition all have a say. `hour_turn` marks the one
// spin per hour that actually rolls the hour over; every other spin is a minute spin.
static bool sound_allowed(const struct tm *t, bool hour_turn) {
  if (!s_settings.sfx_enabled || s_settings.sfx_volume == 0 || quiet_time_is_active()) return false;
  switch (s_settings.sfx_mode) {
    case SFX_MODE_HOUR:   // only the spin at the top of the hour
      return hour_turn;
    case SFX_MODE_SCHEDULE: {   // that same hourly spin, but only inside the chosen hours
      // Without the hour_turn check this would fire on every minute spin in the range,
      // which is exactly the "plays every minute" behaviour the setting must avoid.
      if (!hour_turn) return false;
      int h = t->tm_hour, a = s_settings.sfx_start_hour, b = s_settings.sfx_end_hour;
      return a <= b ? (h >= a && h <= b) : (h >= a || h <= b);
    }
    default:   // SFX_MODE_MINUTE: every spin, which is once a minute
      return true;
  }
}

// Works out what every cell should show now and spins the rings where something changed.
static void refresh(bool launch, bool hour_turn) {
  time_t t_now = time(NULL);
  struct tm *t = localtime(&t_now);
  char next[ROWS][COLS];
  for (int r = 0; r < ROWS; r++) build_row(next[r], r, t);

  // Which rings have something new to show.
  bool turns[COLS];
  int turning = 0;
  for (int c = 0; c < COLS; c++) {
    turns[c] = launch;
    for (int r = 0; r < ROWS; r++) turns[c] |= next[r][c] != s_cur[r][c];
    if (turns[c]) turning++;
  }

  // Each turning ring gets a random direction and a different distance, so that they start
  // together but stop apart. When several turn, make sure they don't all go the same way.
  int32_t now = now_ms();
  int span = MAX_FILLER - MIN_FILLER + 1;   // 5, so stepping by 2 gives each ring a different distance
  int extra = rand() % span, first_down = -1, nth = 0;
  uint16_t spin_ms = 0;   // longest turn, so the mechanical sound lasts exactly as long
  for (int c = 0; c < COLS; c++) {
    if (!turns[c]) continue;
    bool down = rand() % 2;
    if (nth == 0) first_down = down;
    else if (nth == turning - 1 && turning > 1) {
      bool mixed = false;
      for (int k = 0; k < c; k++) mixed |= turns[k] && s_rings[k].down != first_down;
      if (!mixed) down = !first_down;
    }
    // a ring that turns brings fresh random digits round with it
    char column[ROWS];
    for (int r = 0; r < ROWS; r++) column[r] = random_cell(r) ? '0' + rand() % 10 : next[r][c];
    if (s_settings.animate) {
      spin(c, column, down, MIN_FILLER + (extra + nth * 2) % span, now);
      uint16_t dur = (uint16_t)((s_rings[c].len - ROWS) * STEPS_PER_ROW * STEP_MS);
      if (dur > spin_ms) spin_ms = dur;
    } else s_rings[c].down = down;
    for (int r = 0; r < ROWS; r++) s_cur[r][c] = column[r];
    nth++;
  }
  layer_mark_dirty(s_canvas);
  if (turning && s_settings.animate && !s_frame_timer) {
    s_frame_timer = app_timer_register(FRAME_MS, frame_tick, NULL);
  }
  // Sound follows the animation: the rolling / gear tracks run for the longest turn,
  // and frame_tick adds the locking click once the last ring stops. The chosen condition
  // (every spin / on the hour / scheduled hours), the switch and Quiet Time all apply.
  s_sfx_playing = false;
  if (turning && s_settings.animate && sound_allowed(t, hour_turn)) {
    sfx_play_spin(spin_ms, s_settings.sfx_volume);
    s_sfx_playing = true;
  }
}

// ------------------------------------------------------------------ canvas --

#if defined(PBL_COLOR)
// Black or white, whichever reads better on the accent colour.
static GColor on_accent(GColor accent) {
  return (accent.r * 3 + accent.g * 6 + accent.b >= 18) ? GColorBlack : GColorWhite;
}
#endif

// Whether column c of a row of the given kind is part of a battery level.
static bool battery_cell(int kind, int c) {
  return kind == ROW_BATTERY || (kind == ROW_BATTERY_TEMP && c < 2);
}

// The colour of a glyph while it is in row r of column c.
static GColor cell_ink(int r, int c, GColor accent) {
  if (r == TIME_ROW) {
    return s_settings.style == STYLE_BAR ? PBL_IF_COLOR_ELSE(on_accent(accent), GColorBlack) : GColorWhite;
  }
  if (phone_lost_row(r)) return PBL_IF_COLOR_ELSE(GColorSunsetOrange, GColorWhite);
  // The two outer bands show warning tape instead of digits, so cell_ink() is only
  // called for the three visible rows.
  // battery digits are yellow, or orange once the charge is low
  if (battery_cell(row_kind(r), c)) {
    return PBL_IF_COLOR_ELSE(s_battery.charge_percent > BATTERY_LOW ? GColorIcterine : GColorOrange, GColorWhite);
  }
  return GColorWhite;
}

// ------------------------------------------------ industrial column backdrop --

// Following Logograph's mechanical chassis: a brushed metal plate with four recessed
// vertical tread tracks, one under each column of digits. Both edges of a track are closed
// by the same continuous 1px line (black on colour plates, white on black-and-white), so
// each column reads as one uniform outline; a bright rail on the left and matching
// sprocket holes punched through both edges keep the machinery feel. The topmost and
// bottommost row bands plus the narrow outer margins beyond the two outer track lines
// carry yellow/black diagonal caution stripes as a warning frame.
// There is no 2px dark border, no corner rivets and no horizontal seams. The base (with
// the stripes) is drawn before the time highlight (so a solid bar still shows), the fine
// detail after it (so the rails and holes run unbroken through the striped bands too).

// Width in pixels of one diagonal stripe: 8px yellow, then 8px black, at 45 degrees.
#define HAZARD_STRIPE 8

#if defined(PBL_COLOR)
// One continuous industrial plate: sparse vertical brushing grain over the whole visible
// area, with no separate slot or tile faces. Written straight to the frame buffer so the
// 64-colour panel gets a fine machined texture without any image resources.
static void backdrop_plate_texture(GContext *ctx, GRect b) {
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) return;
  GBitmapFormat format = gbitmap_get_format(fb);
  if (format == GBitmapFormat8Bit || format == GBitmapFormat8BitCircular) {
    for (int py = 0; py < b.size.h; py++) {
      GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, b.origin.y + py);
      int from = b.origin.x, to = b.origin.x + b.size.w;
      if (from < info.min_x) from = info.min_x;
      if (to > info.max_x + 1) to = info.max_x + 1;
      for (int x = from; x < to; x++) {
        int px = x - b.origin.x;
        if (px % 7 == 0 && ((py + px) & 3) == 0) info.data[x] = GColorBlackARGB8;
        else if ((px & 15) == 3 && (py & 7) == 0) info.data[x] = GColorLightGrayARGB8;
      }
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}
#endif

// The whole face is one plate. No dark tiles, recessed slot fills or digit backplates:
// the industrial look comes only from the brushed grain and the machined line work in
// backdrop_detail(), so the digits sit directly on the background.
static void backdrop_base(GContext *ctx, GRect b) {
  int w = b.size.w, h = b.size.h;
  graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
  graphics_fill_rect(ctx, GRect(0, 0, w, h), 0, GCornerNone);

#if defined(PBL_COLOR)
  backdrop_plate_texture(ctx, b);
#else
  // Black and white has no greys: sparse white brushing ticks stand in for the grain.
  graphics_context_set_fill_color(ctx, GColorWhite);
  for (int py = 3; py < h - 3; py += 8) {
    int drift = (py / 8) & 7;
    for (int px = 2 + drift; px < w - 2; px += 20) {
      graphics_fill_rect(ctx, GRect(px, py, 2, 1), 0, GCornerNone);
    }
  }
#endif
}

// One pixel of caution tape, written straight to the frame buffer so the narrow stripes
// stay crisp without drawing thousands of rects.
static void hazard_pixel(GBitmapDataRowInfo *info, int x, bool yellow, bool eight_bit) {
#if defined(PBL_COLOR)
  if (eight_bit) info->data[x] = yellow ? GColorYellowARGB8 : GColorBlackARGB8;
#else
  (void)eight_bit;
  // Black-and-white panels have no yellow: white takes its place in the tape.
  if (yellow) info->data[x / 8] |= (1 << (x % 8));
  else info->data[x / 8] &= ~(1 << (x % 8));
#endif
}

// Caution tape frames the plate: 45-degree yellow/black diagonals on the top and bottom
// row bands, plus narrow vertical strips ONLY outside the two outer track lines. The whole
// span between the first bright rail and the last closed line belongs to the digit columns
// and stays plate grey - tape must not spill into the columns that show the digits. It is
// part of the plate, not a layer on top: backdrop_detail() then paints the closed column
// lines, bright rail and sprocket holes over it, so no line work is interrupted. One
// continuous stripe phase ((x + y) & 15) is used for all four sides, so corners join.
static void hazard_frame(GContext *ctx, GRect b, int y0, int row_h, int x0, int col_w) {
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) return;
#if defined(PBL_COLOR)
  GBitmapFormat format = gbitmap_get_format(fb);
  bool eight_bit = (format == GBitmapFormat8Bit || format == GBitmapFormat8BitCircular);
#else
  bool eight_bit = false;
#endif
  // The two horizontal bands: only the first and last row bands, clipped to the part left
  // visible by Quick View.
  const int starts[2] = { y0, y0 + (ROWS - 1) * row_h };
  for (int band = 0; band < 2; band++) {
    int from_y = starts[band], to_y = from_y + row_h;
    if (from_y < 0) from_y = 0;
    if (to_y > b.size.h) to_y = b.size.h;
    for (int py = from_y; py < to_y; py++) {
      GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, b.origin.y + py);
      int from = b.origin.x, to = b.origin.x + b.size.w;
      if (from < info.min_x) from = info.min_x;
      if (to > info.max_x + 1) to = info.max_x + 1;
      for (int x = from; x < to; x++) {
        bool yellow = ((((x - b.origin.x) + py) & (HAZARD_STRIPE * 2 - 1)) < HAZARD_STRIPE);
        hazard_pixel(&info, x, yellow, eight_bit);
      }
    }
  }
  // The two vertical strips stop at the outer track lines: sx - 1 of the first column is
  // the bright rail, sx + slot_w of the last column is its closed line (both are painted
  // later by backdrop_detail). On a 144px face those are x = 6 and x = 139, leaving ~7px
  // and ~5px of tape; everything from x = 7 to 138 stays the digit columns' plate.
  int rail_left = x0 - col_w / 4 + 1;
  int rail_right = x0 + (COLS - 1) * col_w - col_w / 4 + 2 + (col_w - 4);
  const int from_lx[2] = { 0, rail_right };
  const int to_lx[2] = { rail_left + 1, b.size.w };
  for (int side = 0; side < 2; side++) {
    for (int py = 0; py < b.size.h; py++) {
      GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, b.origin.y + py);
      int from = b.origin.x + from_lx[side], to = b.origin.x + to_lx[side];
      if (from < info.min_x) from = info.min_x;
      if (to > info.max_x + 1) to = info.max_x + 1;
      for (int x = from; x < to; x++) {
        bool yellow = ((((x - b.origin.x) + py) & (HAZARD_STRIPE * 2 - 1)) < HAZARD_STRIPE);
        hazard_pixel(&info, x, yellow, eight_bit);
      }
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}

static void backdrop_detail(GContext *ctx, int h, int x0, int col_w) {
  GColor hi = PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite);
  // The continuous 1px line that closes each track on both edges: black on colour plates
  // (the same colour as the left inner bevel), white on black-and-white ones.
  GColor edge = PBL_IF_COLOR_ELSE(GColorBlack, GColorWhite);
  int slot_w = col_w - 4;
  // Double the old 2x2 punch and derive the pitch from the punch size and the width of the
  // track: a wider track gets a wider spacing, so the same fraction of the rail stays
  // punched on every screen instead of using one fixed pitch everywhere.
  int hole = 4;
  int pitch = (slot_w + hole) / 2;

  for (int c = 0; c < COLS; c++) {
    int sx = x0 + c * col_w - col_w / 4 + 2;
    // Both edges use the same closed line, so a column reads as one uniform outline.
    // The left edge also carries a bright rail. No 2px dark border, corner rivets or
    // horizontal seams: nothing else flanks or crosses a column.
    graphics_context_set_fill_color(ctx, hi);
    graphics_fill_rect(ctx, GRect(sx - 1, 0, 1, h), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, edge);
    graphics_fill_rect(ctx, GRect(sx + slot_w, 0, 1, h), 0, GCornerNone);
#if defined(PBL_COLOR)
    // Left inner bevel: the same black closed line as the right edge.
    graphics_fill_rect(ctx, GRect(sx, 0, 1, h), 0, GCornerNone);
#endif
    // Punched sprocket holes on BOTH edges: same 4x4 punch, same pitch and same phase,
    // mirrored about the centre of the track (left runs from sx-1 into the slot, right
    // from the right line back into it). Like a tread belt with matching teeth on both sides.
    graphics_context_set_fill_color(ctx, GColorBlack);
    for (int py = pitch / 2; py < h - hole; py += pitch) {
      graphics_fill_rect(ctx, GRect(sx - 1, py, hole, hole), 0, GCornerNone);
      graphics_fill_rect(ctx, GRect(sx + slot_w - hole + 1, py, hole, hole), 0, GCornerNone);
    }
  }
}

// ------------------------------------------------------- dark obsidian backdrop --

// A second, much quieter face: charcoal-black frosted glass with a fine dithered grain.
// Unlike the industrial plate it has no bright rails, sprocket holes, seams or rivets -
// only a closed 1px line on both edges of each column, in dark grey so it stays subtle
// on the dark ground.
//
// Pebble's 64-colour palette has NO grey between GColorBlack (0,0,0) and GColorDarkGray
// (85,85,85) - each 2-bit channel only has 0/1/2/3. So "black-grey" cannot be one solid
// colour: GColorDarkGray alone is the same bright plate as the industrial backdrop.
// Dither the two instead. A coprime linear sequence (5, 7 mod 16) scatters dark grey over
// 5/16 of the pixels, which the eye averages to charcoal ~27/255; unlike a Bayer matrix
// at this low density it puts exactly 5 dots in EVERY row and drifts them each row, so
// no empty rows or horizontal stripes appear - this face deliberately avoids any
// horizontal line work.
#if defined(PBL_COLOR)
static void dark_plate_texture(GContext *ctx, GRect b) {
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) return;
  GBitmapFormat format = gbitmap_get_format(fb);
  if (format == GBitmapFormat8Bit || format == GBitmapFormat8BitCircular) {
    uint8_t grain = GColorDarkGrayARGB8;
    for (int py = 0; py < b.size.h; py++) {
      GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, b.origin.y + py);
      int from = b.origin.x, to = b.origin.x + b.size.w;
      if (from < info.min_x) from = info.min_x;
      if (to > info.max_x + 1) to = info.max_x + 1;
      for (int x = from; x < to; x++) {
        int px = x - b.origin.x;
        if (((px * 5 + py * 7) & 15) < 5) info.data[x] = grain;
      }
    }
  }
  graphics_release_frame_buffer(ctx, fb);
}
#endif

static void dark_backdrop_base(GContext *ctx, GRect b) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(0, 0, b.size.w, b.size.h), 0, GCornerNone);
#if defined(PBL_COLOR)
  // Lift the black base to charcoal with the dither; black-and-white panels only have two
  // colours and cannot show an intermediate grey, so they keep the plain black face.
  dark_plate_texture(ctx, b);
#endif
}

static void dark_backdrop_detail(GContext *ctx, int h, int x0, int col_w) {
  graphics_context_set_fill_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite));
  int slot_w = col_w - 4;
  for (int c = 0; c < COLS; c++) {
    int sx = x0 + c * col_w - col_w / 4 + 2;
    graphics_fill_rect(ctx, GRect(sx - 1, 0, 1, h), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(sx + slot_w, 0, 1, h), 0, GCornerNone);
  }
}

static void canvas_update(Layer *layer, GContext *ctx) {
  // Lay out within whatever Timeline Quick View leaves visible.
  GRect b = layer_get_unobstructed_bounds(layer);
  int w = b.size.w, h = b.size.h;

  // Glyphs are half a column wide, so the gaps between them match their width. Three rows
  // sit fully on screen; the top and bottom rows hang about a third off it. Round screens
  // shrink the grid so the three full rows fit inside the circle.
  int col_w = PBL_IF_ROUND_ELSE(w * 76 / 350, w * 34 / 144);
  int row_h = PBL_IF_ROUND_ELSE(h * 21 / 100, h * 40 / 168);
  int glyph_w = col_w / 2, glyph_h = row_h * 65 / 100;
  int pad = (row_h - glyph_h) / 2;
  int x0 = (w - ((COLS - 1) * col_w + glyph_w) + 1) / 2;
  int y0 = h / 2 - row_h / 2 - TIME_ROW * row_h;   // top of the top row's band

  graphics_context_set_antialiased(ctx, true);
  GColor accent = PBL_IF_COLOR_ELSE((GColor){ .argb = s_settings.accent }, GColorWhite);
  bool bar = s_settings.style == STYLE_BAR, frame = s_settings.style == STYLE_FRAME;
#if defined(PBL_COLOR)
  bool etched = s_settings.backdrop == BACKDROP_INDUSTRIAL && s_settings.etched;
#endif
  int time_top = y0 + TIME_ROW * row_h;

  if (s_settings.backdrop == BACKDROP_INDUSTRIAL) {
    backdrop_base(ctx, b);
    hazard_frame(ctx, b, y0, row_h, x0, col_w);
  }
  else if (s_settings.backdrop == BACKDROP_DARK) dark_backdrop_base(ctx, b);
  if (bar) {
    graphics_context_set_fill_color(ctx, accent);
    graphics_fill_rect(ctx, GRect(0, time_top, w, row_h), 0, GCornerNone);
  }
  if (s_settings.backdrop == BACKDROP_INDUSTRIAL) backdrop_detail(ctx, h, x0, col_w);
  else if (s_settings.backdrop == BACKDROP_DARK) dark_backdrop_detail(ctx, h, x0, col_w);

  int32_t now = now_ms();
  for (int c = 0; c < COLS; c++) {
    int x = x0 + c * col_w;
    const Ring *ring = &s_rings[c];
    // The glyphs in this column, top to bottom, and where the first one's band starts.
    char resting[ROWS];
    const char *strip = resting;
    int len = ROWS, strip_top = y0;
    if (ring->spinning) {
      strip = ring->strip;
      len = ring->len;
      int travel = (len - ROWS) * row_h;
      int moved = spin_steps(ring, now) * row_h / STEPS_PER_ROW;
      // Turning down, the strip starts with its tail in the window and slides down until its
      // head is; turning up, the reverse.
      strip_top = ring->down ? y0 - travel + moved : y0 - moved;
    } else {
      for (int r = 0; r < ROWS; r++) resting[r] = s_cur[r][c];
    }
    // A glyph takes the colour of whichever row it is passing through, so draw each row's
    // band separately, clipped to that band. The two outer bands are warning tape only:
    // their random digits are hidden, so nothing (not even a spinning glyph passing through)
    // is drawn over the caution stripes.
    for (int r = 0; r < ROWS; r++) {
      if (r == 0 || r == ROWS - 1) continue;
      int band_top = y0 + r * row_h, band_bot = band_top + row_h;
      GColor ink = cell_ink(r, c, accent);
      graphics_context_set_fill_color(ctx, ink);
      for (int i = 0; i < len; i++) {
        int gy = strip_top + i * row_h + pad;
        if (gy >= band_bot || gy + glyph_h <= band_top) continue;
#if defined(PBL_COLOR)
        if (etched) draw_glyph_etched(ctx, strip[i], x, gy, glyph_w, glyph_h, band_top, band_bot, ink);
        else draw_glyph(ctx, strip[i], x, gy, glyph_w, glyph_h, band_top, band_bot);
#else
        draw_glyph(ctx, strip[i], x, gy, glyph_w, glyph_h, band_top, band_bot);
#endif
      }
    }
  }

  if (frame) {
    int t = row_h >= 50 ? 3 : 2;
    graphics_context_set_fill_color(ctx, accent);
    graphics_fill_rect(ctx, GRect(0, time_top, w, t), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(0, time_top + row_h - t, w, t), 0, GCornerNone);
#if !defined(PBL_ROUND)
    graphics_fill_rect(ctx, GRect(0, time_top, t, row_h), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(w - t, time_top, t, row_h), 0, GCornerNone);
#endif
  }
}

// ------------------------------------------------------------------- state --

static void request_weather(void) {
  if (!temperature_shown() || !s_connected) return;
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) return;
  dict_write_uint8(iter, MESSAGE_KEY_REQUEST, 1);
  app_message_outbox_send();
}

static void tick_handler(struct tm *t, TimeUnits changed) {
  if (s_temp_stamp && time(NULL) - s_temp_stamp > WEATHER_STALE_SEC) s_temp_stamp = 0;
  // Refresh on the half hour; if an update was missed, keep asking every few minutes.
  bool overdue = time(NULL) - s_temp_stamp > WEATHER_OVERDUE_SEC;
  if (t->tm_min % WEATHER_INTERVAL_MIN == 0 || (overdue && t->tm_min % WEATHER_RETRY_MIN == 0)) {
    request_weather();
  }
  // Compare the hour ourselves rather than relying on tm_min == 0: a battery, Bluetooth or
  // settings refresh can also happen during the first minute of an hour, and only the tick
  // that actually rolls the hour over is the "hour spin" the sound conditions refer to.
  bool hour_turn = (s_last_hour >= 0 && t->tm_hour != s_last_hour);
  s_last_hour = t->tm_hour;
  refresh(false, hour_turn);
}

static void battery_handler(BatteryChargeState state) {
  s_battery = state;
  refresh(false, false);
}

static void connection_handler(bool connected) {
  bool lost = s_connected && !connected;
  s_connected = connected;
  if (lost && s_settings.bt_alert && !quiet_time_is_active()) vibes_double_pulse();
  refresh(false, false);
  if (connected) request_weather();
}

#ifndef PBL_PLATFORM_APLITE
static void unobstructed_changed(AnimationProgress progress, void *context) {
  layer_mark_dirty(s_canvas);
}
#endif

static bool read_setting(DictionaryIterator *iter, uint32_t key, uint8_t *out, int limit) {
  Tuple *tuple = dict_find(iter, key);
  if (!tuple) return false;
  int32_t value = tuple->value->int32;
  if (value < 0 || value >= limit) return false;
  *out = value;
  return true;
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  bool changed = false;
  changed |= read_setting(iter, MESSAGE_KEY_ROW_2, &s_settings.rows[1], ROW_KIND_COUNT);
  changed |= read_setting(iter, MESSAGE_KEY_ROW_4, &s_settings.rows[3], ROW_KIND_COUNT);
  changed |= read_setting(iter, MESSAGE_KEY_STYLE, &s_settings.style, STYLE_COUNT);
  changed |= read_setting(iter, MESSAGE_KEY_ANIMATE, &s_settings.animate, 2);
  changed |= read_setting(iter, MESSAGE_KEY_DAY_FIRST, &s_settings.day_first, 2);
  changed |= read_setting(iter, MESSAGE_KEY_BT_ALERT, &s_settings.bt_alert, 2);
  changed |= read_setting(iter, MESSAGE_KEY_SFX_ENABLED, &s_settings.sfx_enabled, 2);
  changed |= read_setting(iter, MESSAGE_KEY_SFX_VOLUME, &s_settings.sfx_volume, 101);
  changed |= read_setting(iter, MESSAGE_KEY_SFX_MODE, &s_settings.sfx_mode, SFX_MODE_COUNT);
  changed |= read_setting(iter, MESSAGE_KEY_SFX_START_HOUR, &s_settings.sfx_start_hour, 24);
  changed |= read_setting(iter, MESSAGE_KEY_SFX_END_HOUR, &s_settings.sfx_end_hour, 24);
  changed |= read_setting(iter, MESSAGE_KEY_BACKDROP, &s_settings.backdrop, BACKDROP_COUNT);
  changed |= read_setting(iter, MESSAGE_KEY_ETCHED, &s_settings.etched, 2);
  Tuple *accent = dict_find(iter, MESSAGE_KEY_ACCENT);
  if (accent) {
    s_settings.accent = GColorFromHEX(accent->value->int32).argb;
    changed = true;
  }
  if (changed) persist_write_data(PERSIST_SETTINGS_V7, &s_settings, sizeof(s_settings));

  Tuple *temp = dict_find(iter, MESSAGE_KEY_TEMPERATURE);
  if (temp) {
    s_temp = temp->value->int32;
    s_temp_stamp = time(NULL);
    persist_write_int(PERSIST_TEMP, s_temp);
    persist_write_int(PERSIST_STAMP, s_temp_stamp);
  }
  refresh(false, false);
}

// ------------------------------------------------------------------ window --

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);

  // Start from blank rings so everything spins into place.
  memset(s_cur, ' ', sizeof(s_cur));
  refresh(true, false);
}

static void window_unload(Window *window) {
  if (s_frame_timer) app_timer_cancel(s_frame_timer);
  s_frame_timer = NULL;
  s_sfx_playing = false;
  sfx_stop();
  layer_destroy(s_canvas);
  s_canvas = NULL;
}

static void load_settings(void) {
  s_settings = (Settings){
    .rows = { ROW_RANDOM, ROW_DAY, 0, ROW_BATTERY_TEMP, ROW_RANDOM },
    .style = STYLE_NONE,
    .animate = 1,
    .day_first = 0,
    .bt_alert = 1,
    .accent = GColorRedARGB8,
    .sfx_enabled = 1,
    .sfx_volume = 20,
    .sfx_mode = SFX_MODE_MINUTE,
    .sfx_start_hour = 9,
    .sfx_end_hour = 18,
    .backdrop = BACKDROP_INDUSTRIAL,
    .etched = 1,
  };
  Settings saved;
  if (persist_read_data(PERSIST_SETTINGS_V7, &saved, sizeof(saved)) == (int)sizeof(saved)) {
    s_settings = saved;
    return;
  }
  // Older layouts are prefixes of the current one: copy what they hold and keep the new
  // defaults, then write the upgraded record under the newest key. V6 had one extra trailing
  // byte (the inlay shade), so only its prefix is carried over.
  SettingsV6 v6;
  if (persist_read_data(PERSIST_SETTINGS_V6, &v6, sizeof(v6)) == (int)sizeof(v6)) {
    memcpy(&s_settings, &v6, sizeof(s_settings));
    persist_write_data(PERSIST_SETTINGS_V7, &s_settings, sizeof(s_settings));
    return;
  }
  SettingsV5 v5;
  if (persist_read_data(PERSIST_SETTINGS_V5, &v5, sizeof(v5)) == (int)sizeof(v5)) {
    memcpy(&s_settings, &v5, sizeof(v5));
    persist_write_data(PERSIST_SETTINGS_V7, &s_settings, sizeof(s_settings));
    return;
  }
  SettingsV4 v4;
  if (persist_read_data(PERSIST_SETTINGS_V4, &v4, sizeof(v4)) == (int)sizeof(v4)) {
    memcpy(&s_settings, &v4, sizeof(v4));
    persist_write_data(PERSIST_SETTINGS_V7, &s_settings, sizeof(s_settings));
    return;
  }
  SettingsV3 v3;
  if (persist_read_data(PERSIST_SETTINGS_V3, &v3, sizeof(v3)) == (int)sizeof(v3)) {
    memcpy(&s_settings, &v3, sizeof(v3));
    persist_write_data(PERSIST_SETTINGS_V7, &s_settings, sizeof(s_settings));
    return;
  }
  SettingsV2 v2;
  if (persist_read_data(PERSIST_SETTINGS_V2, &v2, sizeof(v2)) == (int)sizeof(v2)) {
    memcpy(&s_settings, &v2, sizeof(v2));
    persist_write_data(PERSIST_SETTINGS_V7, &s_settings, sizeof(s_settings));
    return;
  }
  SettingsV1 old;
  if (persist_read_data(PERSIST_SETTINGS, &old, sizeof(old)) == (int)sizeof(old)) {
    memcpy(&s_settings, &old, sizeof(old));
    persist_write_data(PERSIST_SETTINGS_V7, &s_settings, sizeof(s_settings));
  }
}

static void init(void) {
  load_settings();
  if (persist_exists(PERSIST_STAMP)) {
    s_temp = persist_read_int(PERSIST_TEMP);
    s_temp_stamp = persist_read_int(PERSIST_STAMP);
    if (time(NULL) - s_temp_stamp > WEATHER_STALE_SEC) s_temp_stamp = 0;
  }
  s_epoch = time(NULL);
  srand(s_epoch);
  struct tm *launch_t = localtime(&s_epoch);
  s_last_hour = launch_t ? launch_t->tm_hour : -1;
  s_battery = battery_state_service_peek();
  s_connected = connection_service_peek_pebble_app_connection();
  sfx_init();

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers){ .load = window_load, .unload = window_unload });
  window_stack_push(s_window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
#ifndef PBL_PLATFORM_APLITE
  unobstructed_area_service_subscribe((UnobstructedAreaHandlers){ .change = unobstructed_changed }, NULL);
#endif
  battery_state_service_subscribe(battery_handler);
  connection_service_subscribe((ConnectionHandlers){ .pebble_app_connection_handler = connection_handler });

  app_message_register_inbox_received(inbox_received);
  app_message_open(256, 64);
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
#ifndef PBL_PLATFORM_APLITE
  unobstructed_area_service_unsubscribe();
#endif
  connection_service_unsubscribe();
  window_destroy(s_window);
  sfx_deinit();
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
