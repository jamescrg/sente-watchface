#include <pebble.h>

// ---------------------------------------------------------------- metrics --

#if defined(PBL_PLATFORM_EMERY)
  #define TIME_FONT_RES RESOURCE_ID_FONT_TIME_60
  #define TEMP_FONT_RES RESOURCE_ID_FONT_TEMP_35
  #define TIME_SIZE 60
  #define DATE_FONT_RES RESOURCE_ID_FONT_DATE_30
  #define DATE_SIZE 30
  #define TEMP_SIZE 35
  #define BIG 1
#elif defined(PBL_PLATFORM_GABBRO)
  #define TIME_FONT_RES RESOURCE_ID_FONT_TIME_76
  #define TEMP_FONT_RES RESOURCE_ID_FONT_TEMP_40
  #define TIME_SIZE 76
  #define DATE_FONT_RES RESOURCE_ID_FONT_DATE_36
  #define DATE_SIZE 36
  #define TEMP_SIZE 40
  #define BIG 1
#elif defined(PBL_PLATFORM_CHALK)
  #define TIME_FONT_RES RESOURCE_ID_FONT_TIME_53
  #define TEMP_FONT_RES RESOURCE_ID_FONT_TEMP_27
  #define TIME_SIZE 53
  #define TEMP_SIZE 27
  #define BIG 0
#else
  #define TIME_FONT_RES RESOURCE_ID_FONT_TIME_44
  #define TEMP_FONT_RES RESOURCE_ID_FONT_TEMP_26
  #define TIME_SIZE 44
  #define TEMP_SIZE 26
  #define BIG 0
#endif

// Vertical centres of each row, in thousandths of the screen height. Each layout comes in two
// forms: the usual one, and one that makes room for the alert line along the bottom.
typedef struct { int16_t time, date, weather, alerts; } Rows;
#if defined(PBL_ROUND)
static const Rows ROWS_WEATHER       = { 500, 270, 770, 0 };
static const Rows ROWS_WEATHER_ALERT = { 430, 215, 690, 860 };
static const Rows ROWS_PLAIN         = { 560, 300, 0, 0 };     // weather switched off
static const Rows ROWS_PLAIN_ALERT   = { 500, 260, 0, 830 };
#else
static const Rows ROWS_WEATHER       = { 480, 165, 816, 0 };
static const Rows ROWS_WEATHER_ALERT = { 358, 112, 650, 885 };
static const Rows ROWS_PLAIN         = { 610, 322, 0, 0 };
static const Rows ROWS_PLAIN_ALERT   = { 540, 250, 0, 885 };
#endif

// The battery joins the alert line below this percentage, and whenever it is on charge.
#define BATTERY_LOW 25

// A font plus where its capital letters sit inside a text box.
typedef struct {
  GFont font;
  int16_t top;   // box top -> top of capitals
  int16_t cap;   // height of capitals
} Face;

// Extra space either side of the colon in the time.
#define TIME_COLON_GAP (TIME_SIZE / 15 + 2)
// The font's colon sits on the baseline; raise it to the middle of the digits' height.
#define TIME_COLON_RISE ((TIME_SIZE * 9 + 50) / 100 - 1)

// Extra space between the letters of the date.
#define DATE_TRACKING PBL_IF_ROUND_ELSE(BIG ? 4 : 2, 3)

// Extra space between neighbouring digits of the time. A 1 carries its own space on its
// right, so pairs that start with any other digit get a little more to match.
#define TIME_TRACKING (TIME_SIZE / 30)
#define TIME_TRACKING_TIGHT_PAIR (TIME_SIZE / 14)

#define COL_TEXT   GColorWhite
#define COL_DIM    PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite)
#define COL_RULE   PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite)
#define COL_ALERT  PBL_IF_COLOR_ELSE(GColorSunsetOrange, GColorWhite)
#define COL_SUN    PBL_IF_COLOR_ELSE(GColorYellow, GColorWhite)
#define COL_MOON   PBL_IF_COLOR_ELSE(GColorPastelYellow, GColorWhite)
#define COL_CLOUD  PBL_IF_COLOR_ELSE(GColorWhite, GColorWhite)
#define COL_RAIN   PBL_IF_COLOR_ELSE(GColorVividCerulean, GColorWhite)
#define COL_FOG    PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite)

enum { COND_CLEAR, COND_PARTLY, COND_CLOUDY, COND_FOG, COND_RAIN, COND_SNOW, COND_THUNDER, COND_NONE };
enum { PERSIST_TEMP = 1, PERSIST_COND, PERSIST_DAY, PERSIST_STAMP, PERSIST_SUN, PERSIST_SHOW_WEATHER,
       PERSIST_ALERT_PHONE, PERSIST_ALERT_QUIET, PERSIST_ALERT_BATTERY };

#define WEATHER_INTERVAL_MIN 30
#define WEATHER_RETRY_MIN 5
#define WEATHER_OVERDUE_SEC ((WEATHER_INTERVAL_MIN + 5) * 60)
#define WEATHER_STALE_SEC (3 * 60 * 60)

static Window *s_window;
static Layer *s_canvas;
static Face s_time_face, s_temp_face, s_date_face;

static char s_time_text[8];
static char s_date_text[32];
static bool s_connected;
static bool s_quiet;
static BatteryChargeState s_battery;

static int s_temp;
static int s_cond = COND_NONE;
static bool s_is_day = true;
static int32_t s_sun[4];   // sunrise, sunset today; sunrise, sunset tomorrow (epoch seconds, 0 = unknown)
static time_t s_weather_stamp;
static bool s_show_weather = true;
// Each alert can be switched off in settings.
static bool s_alert_phone = true, s_alert_quiet = true, s_alert_battery = true;

// ---------------------------------------------------------------- helpers --

static int text_width(const char *text, GFont font) {
  return graphics_text_layout_get_content_size(text, font, GRect(0, 0, 400, 120),
                                               GTextOverflowModeWordWrap, GTextAlignmentLeft).w;
}

// Draws text so its capitals are vertically centred on cy. align: -1 left of x, 0 centred on x, 1 right of x.
static int draw_text(GContext *ctx, const char *text, const Face *face, int x, int cy, int align, GColor color) {
  int w = text_width(text, face->font);
  int left = (align < 0) ? x : (align == 0) ? x - w / 2 : x - w;
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, face->font,
                     GRect(left, cy - face->cap / 2 - face->top, w + 4, face->top + face->cap * 2),
                     GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);
  return w;
}

static void stroke(GContext *ctx, GColor color, int width) {
  graphics_context_set_stroke_color(ctx, color);
  graphics_context_set_stroke_width(ctx, width);
}

// ---------------------------------------------------------- weather icons --

// Cloud silhouette, `grow` pixels fatter (or thinner, if negative) than nominal.
static void fill_cloud(GContext *ctx, int cx, int cy, int w, int grow, GColor color) {
  int h = w * 36 / 100;
  int r = h / 2;
  graphics_context_set_fill_color(ctx, color);
  graphics_fill_rect(ctx, GRect(cx - w / 2 + r, cy - grow, w - 2 * r, h + 2 * grow + 1), 0, GCornerNone);
  graphics_fill_circle(ctx, GPoint(cx - w / 2 + r, cy + r), r + grow);
  graphics_fill_circle(ctx, GPoint(cx + w / 2 - r, cy + r), r + grow);
  graphics_fill_circle(ctx, GPoint(cx - w * 17 / 100, cy + h / 10), w * 19 / 100 + grow);
  graphics_fill_circle(ctx, GPoint(cx + w * 9 / 100, cy - h / 5), w * 27 / 100 + grow);
}

// Outlined cloud whose flat base starts at cy. Anything already drawn behind it is masked out.
static void draw_cloud(GContext *ctx, int cx, int cy, int w, int sw) {
  fill_cloud(ctx, cx, cy, w, sw + 1, GColorBlack);
  fill_cloud(ctx, cx, cy, w, 0, COL_CLOUD);
  fill_cloud(ctx, cx, cy, w, -sw, GColorBlack);
}

static void draw_sun(GContext *ctx, int cx, int cy, int r, int ray_from, int ray_to, int sw) {
  stroke(ctx, COL_SUN, sw);
  graphics_draw_circle(ctx, GPoint(cx, cy), r);
  for (int i = 0; i < 8; i++) {
    int32_t a = TRIG_MAX_ANGLE * i / 8;
    int32_t s = sin_lookup(a), c = cos_lookup(a);
    graphics_draw_line(ctx,
      GPoint(cx + s * ray_from / TRIG_MAX_RATIO, cy - c * ray_from / TRIG_MAX_RATIO),
      GPoint(cx + s * ray_to / TRIG_MAX_RATIO, cy - c * ray_to / TRIG_MAX_RATIO));
  }
}

// Outlined crescent: most of a circle, closed by an arc of a second circle offset to the upper right.
static void draw_moon(GContext *ctx, int cx, int cy, int r, int sw) {
  int rb = r * 80 / 100;
  int d = r * 55 / 100 * 707 / 1000;   // offset along each axis (45 degrees)
  stroke(ctx, COL_MOON, sw);
  graphics_draw_arc(ctx, GRect(cx - r, cy - r, 2 * r + 1, 2 * r + 1), GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(98), DEG_TO_TRIGANGLE(352));
  graphics_draw_arc(ctx, GRect(cx + d - rb, cy - d - rb, 2 * rb + 1, 2 * rb + 1), GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(131), DEG_TO_TRIGANGLE(319));
}

// Whether the sun is up right now. Uses sunrise/sunset times when the phone has sent them,
// so the icon flips at the right moment even between weather updates.
static bool is_daytime(void) {
  if (!s_sun[0]) return s_is_day;
  int32_t now = time(NULL);
  return (now >= s_sun[0] && now < s_sun[1]) || (now >= s_sun[2] && now < s_sun[3]);
}

// Draws the current condition inside an s-by-s square centred on (cx, cy).
static void draw_weather_icon(GContext *ctx, int cx, int cy, int s) {
  int sw = 2;
  bool day = is_daytime();
  #define P(n) ((s) * (n) / 100)
  switch (s_cond) {
    case COND_CLEAR:
      if (day) draw_sun(ctx, cx, cy, P(19), P(31), P(46), sw);
      else draw_moon(ctx, cx, cy, P(36), sw);
      break;
    case COND_PARTLY:
      if (day) draw_sun(ctx, cx - P(15), cy - P(15), P(14), P(23), P(33), sw);
      else draw_moon(ctx, cx - P(16), cy - P(16), P(24), sw);
      draw_cloud(ctx, cx + P(8), cy + P(8), P(78), sw);
      break;
    case COND_CLOUDY:
      draw_cloud(ctx, cx, cy - P(2), P(96), sw);
      break;
    case COND_FOG: {
      draw_cloud(ctx, cx, cy - P(18), P(84), sw);
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_rect(ctx, GRect(cx - P(50), cy + P(2), P(100), P(50)), 0, GCornerNone);
      stroke(ctx, COL_FOG, sw);
      graphics_draw_line(ctx, GPoint(cx - P(40), cy + P(8)), GPoint(cx + P(40), cy + P(8)));
      graphics_draw_line(ctx, GPoint(cx - P(28), cy + P(24)), GPoint(cx + P(40), cy + P(24)));
      graphics_draw_line(ctx, GPoint(cx - P(40), cy + P(40)), GPoint(cx + P(20), cy + P(40)));
      break;
    }
    case COND_RAIN:
      draw_cloud(ctx, cx, cy - P(18), P(84), sw);
      stroke(ctx, COL_RAIN, sw);
      for (int i = -1; i <= 1; i++) {
        graphics_draw_line(ctx, GPoint(cx + i * P(22) + P(4), cy + P(26)),
                                GPoint(cx + i * P(22) - P(4), cy + P(44)));
      }
      break;
    case COND_SNOW: {
      draw_cloud(ctx, cx, cy - P(18), P(84), sw);
      static const int8_t flakes[5][2] = {{-22, 27}, {0, 27}, {22, 27}, {-11, 43}, {11, 43}};
      graphics_context_set_fill_color(ctx, COL_CLOUD);
      for (int i = 0; i < 5; i++) {
        graphics_fill_circle(ctx, GPoint(cx + P(flakes[i][0]), cy + P(flakes[i][1])), s >= 34 ? 2 : 1);
      }
      break;
    }
    case COND_THUNDER: {
      draw_cloud(ctx, cx, cy - P(18), P(84), sw);
      GPoint pts[] = {
        {P(4), P(2)}, {P(-12), P(28)}, {P(-1), P(28)}, {P(-7), P(50)},
        {P(14), P(20)}, {P(3), P(20)}, {P(10), P(2)},
      };
      GPath bolt = { .num_points = ARRAY_LENGTH(pts), .points = pts, .rotation = 0, .offset = GPoint(cx, cy) };
      stroke(ctx, GColorBlack, sw + 3);
      gpath_draw_outline(ctx, &bolt);
      graphics_context_set_fill_color(ctx, COL_SUN);
      gpath_draw_filled(ctx, &bolt);
      break;
    }
    default:
      stroke(ctx, COL_RULE, sw + 1);
      graphics_draw_line(ctx, GPoint(cx - P(18), cy), GPoint(cx + P(18), cy));
      break;
  }
  #undef P
}

// ----------------------------------------------------------------- alerts --

// Nothing is shown about the phone link, Quiet Time or the battery while all is well. When
// something needs attention its icon appears in a line along the bottom of the screen.

#define ALERT_SW 2
#define BT_HALF (BIG ? 12 : 10)   // half the height of the Bluetooth rune
#define BT_ARM (BIG ? 8 : 6)      // how far its arrowheads reach sideways
#define BATTERY_W (BIG ? 40 : 30)
#define BATTERY_H (BIG ? 20 : 15)
#define BATTERY_NIB (BIG ? 3 : 2)
#define BOLT_UNIT (BIG ? 3 : 2)
#define ALERT_GAP (BIG ? 14 : 10)

static bool phone_alert(void) { return s_alert_phone && !s_connected; }
static bool quiet_alert(void) { return s_alert_quiet && s_quiet; }
static bool battery_alert(void) {
  return s_alert_battery &&
         (s_battery.charge_percent < BATTERY_LOW || s_battery.is_charging || s_battery.is_plugged);
}

static bool any_alert(void) {
  return phone_alert() || quiet_alert() || battery_alert();
}

// Bluetooth rune, struck through: the phone is out of reach. Drawn from x; returns its width.
static int draw_no_phone(GContext *ctx, int x, int cy) {
  int half = BT_HALF, arm = BT_ARM;
  int bx = x + arm + 2;
  stroke(ctx, COL_ALERT, ALERT_SW);
  graphics_draw_line(ctx, GPoint(bx, cy - half), GPoint(bx, cy + half));
  graphics_draw_line(ctx, GPoint(bx, cy - half), GPoint(bx + arm, cy - half + arm));
  graphics_draw_line(ctx, GPoint(bx + arm, cy - half + arm), GPoint(bx - arm, cy + half - arm));
  graphics_draw_line(ctx, GPoint(bx, cy + half), GPoint(bx + arm, cy + half - arm));
  graphics_draw_line(ctx, GPoint(bx + arm, cy + half - arm), GPoint(bx - arm, cy - half + arm));
  stroke(ctx, GColorBlack, ALERT_SW + 4);
  graphics_draw_line(ctx, GPoint(bx - arm - 2, cy + half), GPoint(bx + arm + 2, cy - half));
  stroke(ctx, COL_ALERT, ALERT_SW);
  graphics_draw_line(ctx, GPoint(bx - arm - 2, cy + half), GPoint(bx + arm + 2, cy - half));
  return 2 * arm + 5;
}

// Quiet Time: a do-not-disturb sign.
static int draw_quiet(GContext *ctx, int x, int cy) {
  int r = BT_HALF - 1;
  GPoint c = GPoint(x + r + 1, cy);
  stroke(ctx, COL_DIM, ALERT_SW);
  graphics_draw_circle(ctx, c, r);
  graphics_draw_line(ctx, GPoint(c.x - r / 2, cy), GPoint(c.x + r / 2, cy));
  return 2 * r + 3;
}

static int battery_width(void) {
  bool charging = s_battery.is_charging || s_battery.is_plugged;
  return (charging ? 5 * BOLT_UNIT + 2 : 0) + BATTERY_W + BATTERY_NIB;
}

// Battery, with a bolt beside it while charging.
static int draw_battery(GContext *ctx, int x, int cy) {
  int sw = ALERT_SW, bw = BATTERY_W, bh = BATTERY_H, nib = BATTERY_NIB, u = BOLT_UNIT;
  bool charging = s_battery.is_charging || s_battery.is_plugged;
  int pct = s_battery.charge_percent;
  int left = x;

  if (charging) {
    GPoint pts[] = {
      {u, -3 * u}, {-2 * u, u / 2}, {0, u / 2}, {-u, 3 * u}, {2 * u, -u / 2}, {0, -u / 2},
    };
    GPath bolt = { .num_points = ARRAY_LENGTH(pts), .points = pts, .rotation = 0, .offset = GPoint(x + 2 * u, cy) };
    graphics_context_set_fill_color(ctx, COL_SUN);
    gpath_draw_filled(ctx, &bolt);
    stroke(ctx, COL_SUN, 1);
    gpath_draw_outline(ctx, &bolt);
    x += 5 * u + 2;
  }

  int iy = cy - bh / 2;
  GColor fill = PBL_IF_COLOR_ELSE(pct > 50 ? GColorGreen : pct >= BATTERY_LOW ? GColorChromeYellow : GColorSunsetOrange,
                                  GColorWhite);
  // the case itself turns red when the battery is low and not being charged
  graphics_context_set_fill_color(ctx, charging || pct >= BATTERY_LOW ? COL_DIM : COL_ALERT);
  graphics_fill_rect(ctx, GRect(x, iy, bw, bh), 3, GCornersAll);
  graphics_fill_rect(ctx, GRect(x + bw, cy - bh / 6, nib, bh / 3 + 1), 0, GCornerNone);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(x + sw, iy + sw, bw - 2 * sw, bh - 2 * sw), 1, GCornersAll);
  int pad = sw + 2;
  int inner = (bw - 2 * pad) * pct / 100;
  if (inner < 2 && pct > 0) inner = 2;
  graphics_context_set_fill_color(ctx, fill);
  graphics_fill_rect(ctx, GRect(x + pad, iy + pad, inner, bh - 2 * pad), 0, GCornerNone);
  return x + bw + nib - left;
}

// Draws whichever alerts are active as one group centred on cx.
static void draw_alerts(GContext *ctx, int cx, int cy) {
  int total = 0, count = 0;
  if (phone_alert()) { total += 2 * BT_ARM + 5; count++; }
  if (quiet_alert()) { total += 2 * (BT_HALF - 1) + 3; count++; }
  if (battery_alert()) { total += battery_width(); count++; }
  if (!count) return;
  total += (count - 1) * ALERT_GAP;
  int x = cx - total / 2;
  if (phone_alert()) x += draw_no_phone(ctx, x, cy) + ALERT_GAP;
  if (quiet_alert()) x += draw_quiet(ctx, x, cy) + ALERT_GAP;
  if (battery_alert()) draw_battery(ctx, x, cy);
}

// ------------------------------------------------------------ temperature --

// Width draw_temperature() will occupy for the current reading.
static int temperature_width(void) {
  if (s_cond == COND_NONE) return TEMP_SIZE * 2 / 3;
  char num[12];
  snprintf(num, sizeof(num), "%d", s_temp < 0 ? -s_temp : s_temp);
  int gap = TEMP_SIZE / 12;
  return (s_temp < 0 ? TEMP_SIZE / 4 + gap : 0) + text_width(num, s_temp_face.font) + gap + (TEMP_SIZE / 8) * 2 + 2;
}

// Right-aligned: the degree sign ends at `right`.
static void draw_temperature(GContext *ctx, int right, int cy) {
  if (s_cond == COND_NONE) {
    stroke(ctx, COL_RULE, BIG ? 4 : 3);
    graphics_draw_line(ctx, GPoint(right - TEMP_SIZE * 2 / 3, cy), GPoint(right - TEMP_SIZE / 3 - 3, cy));
    graphics_draw_line(ctx, GPoint(right - TEMP_SIZE / 3 + 1, cy), GPoint(right - 2, cy));
    return;
  }
  char num[12];
  int mag = s_temp < 0 ? -s_temp : s_temp;
  snprintf(num, sizeof(num), "%d", mag);

  int digits_w = text_width(num, s_temp_face.font);
  int minus_w = s_temp < 0 ? TEMP_SIZE / 4 : 0;
  int gap = TEMP_SIZE / 12;
  int ring_r = TEMP_SIZE / 8;
  int ring_sw = 2;
  int total = (minus_w ? minus_w + gap : 0) + digits_w + gap + ring_r * 2 + ring_sw;
  int x = right - total;

  if (minus_w) {
    int th = TEMP_SIZE / 9;
    graphics_context_set_fill_color(ctx, COL_TEXT);
    graphics_fill_rect(ctx, GRect(x, cy - th / 2, minus_w, th), 0, GCornerNone);
    x += minus_w + gap;
  }
  draw_text(ctx, num, &s_temp_face, x, cy, -1, COL_TEXT);
  x += digits_w + gap;
  GPoint ring = GPoint(x + ring_r + ring_sw / 2, cy - s_temp_face.cap / 2 + ring_r + ring_sw / 2);
  graphics_context_set_fill_color(ctx, COL_TEXT);
  graphics_fill_circle(ctx, ring, ring_r + ring_sw / 2);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_circle(ctx, ring, ring_r - (ring_sw + 1) / 2);
}

// ----------------------------------------------------------------- canvas --

// Extra space to leave after the digit at p, before the one that follows it.
static int time_tracking(const char *p) {
  if (!p[1]) return 0;
  return TIME_TRACKING + (*p == '1' ? 0 : TIME_TRACKING_TIGHT_PAIR);
}

// Width of a run of time digits, with the extra tracking between them.
static int time_part_width(const char *text) {
  int w = 0;
  for (const char *p = text; *p; p++) {
    char one[2] = { *p, 0 };
    w += text_width(one, s_time_face.font) + time_tracking(p);
  }
  return w;
}

// Draws a run of time digits from x, one at a time so they can be spaced out a little. The
// time font has a single weight, so each is emboldened by drawing it twice, one pixel apart.
static void draw_time_part(GContext *ctx, const char *text, int x, int cy) {
  for (const char *p = text; *p; p++) {
    char one[2] = { *p, 0 };
    draw_text(ctx, one, &s_time_face, x, cy, -1, COL_TEXT);
    draw_text(ctx, one, &s_time_face, x + 1, cy, -1, COL_TEXT);
    x += text_width(one, s_time_face.font) + time_tracking(p);
  }
}

// Hours, colon and minutes are drawn separately so the colon can have some air either side.
static void draw_time(GContext *ctx, int cx, int cy) {
  char hours[4] = "";
  const char *colon = strchr(s_time_text, ':');
  if (!colon) {
    draw_time_part(ctx, s_time_text, cx - time_part_width(s_time_text) / 2, cy);
    return;
  }
  memcpy(hours, s_time_text, colon - s_time_text);
  const char *minutes = colon + 1;
  int gap = TIME_COLON_GAP;
  int hours_w = time_part_width(hours), colon_w = text_width(":", s_time_face.font);
  int total = hours_w + gap + colon_w + gap + time_part_width(minutes) + 1;
  int x = cx - total / 2;
  draw_time_part(ctx, hours, x, cy);
  x += hours_w + gap;
  draw_time_part(ctx, ":", x, cy - TIME_COLON_RISE);
  x += colon_w + gap;
  draw_time_part(ctx, minutes, x, cy);
}

// The date in capitals, letter-spaced so the line spans more of the screen, centred on cx.
static void draw_date(GContext *ctx, int cx, int cy) {
  int total = 0;
  for (const char *p = s_date_text; *p; p++) {
    char one[2] = { *p, 0 };
    total += text_width(one, s_date_face.font) + (p[1] ? DATE_TRACKING : 0);
  }
  int x = cx - total / 2;
  for (const char *p = s_date_text; *p; p++) {
    char one[2] = { *p, 0 };
    draw_text(ctx, one, &s_date_face, x, cy, -1, COL_TEXT);
    x += text_width(one, s_date_face.font) + DATE_TRACKING;
  }
}

static void canvas_update(Layer *layer, GContext *ctx) {
  // Lay out within whatever Timeline Quick View leaves visible.
  GRect b = layer_get_unobstructed_bounds(layer);
  int w = b.size.w, h = b.size.h;
  #define Y(n) (h * (n) / 1000)

  graphics_context_set_antialiased(ctx, true);

  bool alert = any_alert();
  const Rows *rows = s_show_weather ? (alert ? &ROWS_WEATHER_ALERT : &ROWS_WEATHER)
                                    : (alert ? &ROWS_PLAIN_ALERT : &ROWS_PLAIN);
  draw_time(ctx, w / 2, Y(rows->time));
  draw_date(ctx, w / 2, Y(rows->date));
  if (alert) draw_alerts(ctx, w / 2, Y(rows->alerts));
  if (!s_show_weather) return;

  // Weather sits under the date as one centred unit: icon, then temperature.
  int icon = TEMP_SIZE * 13 / 10;
  int gap = TEMP_SIZE * 52 / 100;
  int temp_w = temperature_width();
  int x0 = (w - (icon + gap + temp_w)) / 2;
  draw_weather_icon(ctx, x0 + icon / 2, Y(rows->weather), icon);
  draw_temperature(ctx, x0 + icon + gap + temp_w, Y(rows->weather));
  #undef Y
}

// ------------------------------------------------------------------ state --

static void expire_weather(void) {
  if (s_cond != COND_NONE && time(NULL) - s_weather_stamp > WEATHER_STALE_SEC) {
    s_cond = COND_NONE;
  }
}

static void request_weather(void) {
  if (!s_show_weather) return;
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) return;
  dict_write_uint8(iter, MESSAGE_KEY_REQUEST, 1);
  app_message_outbox_send();
}

static void update_time(struct tm *t) {
  strftime(s_time_text, sizeof(s_time_text), clock_is_24h_style() ? "%H:%M" : "%I:%M", t);
  if (!clock_is_24h_style() && s_time_text[0] == '0') {
    memmove(s_time_text, s_time_text + 1, strlen(s_time_text));
  }
  // "THU NOV 26" -- day number appended by hand so single digits get no padding
  char prefix[16];
  strftime(prefix, sizeof(prefix), "%a %b", t);
  snprintf(s_date_text, sizeof(s_date_text), "%s %d", prefix, t->tm_mday);
  for (char *p = s_date_text; *p; p++) {
    if (*p >= 'a' && *p <= 'z') *p -= 'a' - 'A';
  }
  s_quiet = quiet_time_is_active();   // no change event exists, so poll once a minute
  expire_weather();
  layer_mark_dirty(s_canvas);
}

static void tick_handler(struct tm *t, TimeUnits changed) {
  update_time(t);
  // Refresh on the half hour; if an update was missed, keep asking every few minutes.
  bool overdue = time(NULL) - s_weather_stamp > WEATHER_OVERDUE_SEC;
  if (t->tm_min % WEATHER_INTERVAL_MIN == 0 || (overdue && t->tm_min % WEATHER_RETRY_MIN == 0)) {
    request_weather();
  }
}

static void battery_handler(BatteryChargeState state) {
  s_battery = state;
  layer_mark_dirty(s_canvas);
}

static void connection_handler(bool connected) {
  s_connected = connected;
  layer_mark_dirty(s_canvas);
  if (connected) request_weather();
}

#ifndef PBL_PLATFORM_APLITE
static void unobstructed_changed(AnimationProgress progress, void *context) {
  layer_mark_dirty(s_canvas);
}
#endif

static void inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *temp = dict_find(iter, MESSAGE_KEY_TEMPERATURE);
  Tuple *cond = dict_find(iter, MESSAGE_KEY_CONDITION);
  Tuple *day = dict_find(iter, MESSAGE_KEY_IS_DAY);
  Tuple *show = dict_find(iter, MESSAGE_KEY_SHOW_WEATHER);
  if (show) {
    s_show_weather = show->value->int32 != 0;
    persist_write_bool(PERSIST_SHOW_WEATHER, s_show_weather);
    layer_mark_dirty(s_canvas);
  }
  Tuple *phone = dict_find(iter, MESSAGE_KEY_ALERT_PHONE);
  Tuple *quiet = dict_find(iter, MESSAGE_KEY_ALERT_QUIET);
  Tuple *batt = dict_find(iter, MESSAGE_KEY_ALERT_BATTERY);
  if (phone) persist_write_bool(PERSIST_ALERT_PHONE, s_alert_phone = phone->value->int32 != 0);
  if (quiet) persist_write_bool(PERSIST_ALERT_QUIET, s_alert_quiet = quiet->value->int32 != 0);
  if (batt) persist_write_bool(PERSIST_ALERT_BATTERY, s_alert_battery = batt->value->int32 != 0);
  if (phone || quiet || batt) layer_mark_dirty(s_canvas);
  if (!temp || !cond) return;
  s_temp = temp->value->int32;
  s_cond = cond->value->int32;
  if (s_cond < 0 || s_cond >= COND_NONE) s_cond = COND_CLOUDY;
  s_is_day = day ? day->value->int32 != 0 : true;
  s_weather_stamp = time(NULL);
  persist_write_int(PERSIST_TEMP, s_temp);
  persist_write_int(PERSIST_COND, s_cond);
  persist_write_bool(PERSIST_DAY, s_is_day);
  persist_write_int(PERSIST_STAMP, s_weather_stamp);

  static const uint32_t *sun_keys[4] = { &MESSAGE_KEY_SUNRISE, &MESSAGE_KEY_SUNSET,
                                         &MESSAGE_KEY_SUNRISE_NEXT, &MESSAGE_KEY_SUNSET_NEXT };
  for (int i = 0; i < 4; i++) {
    Tuple *sun = dict_find(iter, *sun_keys[i]);
    s_sun[i] = sun ? sun->value->int32 : 0;
  }
  if (!s_sun[0] || !s_sun[1] || !s_sun[2] || !s_sun[3]) memset(s_sun, 0, sizeof(s_sun));
  persist_write_data(PERSIST_SUN, s_sun, sizeof(s_sun));
  layer_mark_dirty(s_canvas);
}

// ----------------------------------------------------------------- window --

static Face custom_face(uint32_t res, int size) {
  // Fjalla One: digits are ~84% of the em tall and start ~19% down the box.
  return (Face){ fonts_load_custom_font(resource_get_handle(res)), (size * 19 + 50) / 100, size * 84 / 100 };
}

static void window_load(Window *window) {
  s_time_face = custom_face(TIME_FONT_RES, TIME_SIZE);
  s_temp_face = custom_face(TEMP_FONT_RES, TEMP_SIZE);
  #if BIG
  // Barlow Condensed SemiBold: capitals are 70% of the em tall and start 30% down the box.
  s_date_face = (Face){ fonts_load_custom_font(resource_get_handle(DATE_FONT_RES)), DATE_SIZE * 30 / 100, DATE_SIZE * 70 / 100 };
  #else
  s_date_face = (Face){ fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), 10, 14 };
  #endif

  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);

  time_t now = time(NULL);
  update_time(localtime(&now));
}

static void window_unload(Window *window) {
  layer_destroy(s_canvas);
  fonts_unload_custom_font(s_time_face.font);
  fonts_unload_custom_font(s_temp_face.font);
  #if BIG
  fonts_unload_custom_font(s_date_face.font);
  #endif
}

static void init(void) {
  if (persist_exists(PERSIST_SHOW_WEATHER)) s_show_weather = persist_read_bool(PERSIST_SHOW_WEATHER);
  if (persist_exists(PERSIST_ALERT_PHONE)) s_alert_phone = persist_read_bool(PERSIST_ALERT_PHONE);
  if (persist_exists(PERSIST_ALERT_QUIET)) s_alert_quiet = persist_read_bool(PERSIST_ALERT_QUIET);
  if (persist_exists(PERSIST_ALERT_BATTERY)) s_alert_battery = persist_read_bool(PERSIST_ALERT_BATTERY);
  if (persist_exists(PERSIST_STAMP)) {
    s_temp = persist_read_int(PERSIST_TEMP);
    s_cond = persist_read_int(PERSIST_COND);
    s_is_day = persist_read_bool(PERSIST_DAY);
    s_weather_stamp = persist_read_int(PERSIST_STAMP);
    persist_read_data(PERSIST_SUN, s_sun, sizeof(s_sun));
  }
  s_battery = battery_state_service_peek();
  s_connected = connection_service_peek_pebble_app_connection();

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
  app_message_open(128, 64);
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
  #ifndef PBL_PLATFORM_APLITE
  unobstructed_area_service_unsubscribe();
  #endif
  connection_service_unsubscribe();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
