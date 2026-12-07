/*
 * Two screens, 480x320 (a typical 3.5" SPI display):
 *
 *  dashboard - three value cards, a chart of the last 2 minutes, alarm state
 *  settings  - alarm limits, sample interval, units, and the simulated heater
 *
 * Settings take effect straight away, there is no "save" button. On a real
 * device I'd write them to flash after a few seconds without changes.
 */
#include <stdio.h>
#include "lvgl.h"
#include "ui.h"

#define CHART_POINTS   120
#define COL_TEMP       lv_color_hex(0xF0892A)
#define COL_HUM        lv_color_hex(0x3BA7E8)
#define COL_PRESS      lv_color_hex(0x9B8CF2)
#define COL_ALARM      lv_color_hex(0xE5484D)
#define COL_CARD       lv_color_hex(0x1E2430)
#define COL_BG         lv_color_hex(0x12161D)
#define COL_MUTED      lv_color_hex(0x8A93A3)

typedef struct {
    lv_obj_t *box, *value, *minmax;
    float min, max;
    bool have;
} card_t;

static lv_obj_t *scr_dash, *scr_set;
static card_t card_t_, card_h, card_p;
static lv_obj_t *chart, *status_lbl, *alarm_lbl;
static lv_chart_series_t *ser_t, *ser_h;
static lv_obj_t *lbl_temp_lim, *lbl_hum_lim, *lbl_heater;
static lv_obj_t *sl_temp, *sl_hum, *sl_heater, *dd_interval, *sw_f;

static const uint32_t intervals[] = { 500, 1000, 2000, 5000 };

static float to_unit(float c, bool f) { return f ? c * 9.0f / 5.0f + 32.0f : c; }
static const char *unit(bool f)       { return f ? "\xC2\xB0""F" : "\xC2\xB0""C"; }

/* ------------------------------------------------------------ dashboard -- */

static lv_obj_t *make_card(lv_obj_t *parent, card_t *c, const char *title, lv_color_t accent)
{
    c->box = lv_obj_create(parent);
    lv_obj_set_size(c->box, 148, 96);
    lv_obj_set_style_bg_color(c->box, COL_CARD, 0);
    lv_obj_set_style_border_color(c->box, accent, 0);
    lv_obj_set_style_border_width(c->box, 1, 0);
    lv_obj_set_style_border_side(c->box, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_radius(c->box, 8, 0);
    lv_obj_set_style_pad_all(c->box, 8, 0);
    lv_obj_remove_flag(c->box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *t = lv_label_create(c->box);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_color(t, COL_MUTED, 0);
    lv_obj_align(t, LV_ALIGN_TOP_LEFT, 0, 0);

    c->value = lv_label_create(c->box);
    lv_label_set_text(c->value, "--");
    lv_obj_set_style_text_font(c->value, &lv_font_montserrat_28, 0);
    lv_obj_align(c->value, LV_ALIGN_LEFT_MID, 0, 2);

    c->minmax = lv_label_create(c->box);
    lv_label_set_text(c->minmax, "");
    lv_obj_set_style_text_color(c->minmax, COL_MUTED, 0);
    lv_obj_set_style_text_font(c->minmax, &lv_font_montserrat_12, 0);
    lv_obj_align(c->minmax, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    return c->box;
}

static void track(card_t *c, float v)
{
    if (!c->have) { c->min = c->max = v; c->have = true; }
    if (v < c->min) c->min = v;
    if (v > c->max) c->max = v;
}

static void set_card_alarm(card_t *c, bool on)
{
    lv_obj_set_style_border_width(c->box, on ? 2 : 1, 0);
    lv_obj_set_style_border_side(c->box, on ? LV_BORDER_SIDE_FULL : LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(c->box, on ? COL_ALARM
        : (c == &card_t_ ? COL_TEMP : c == &card_h ? COL_HUM : COL_PRESS), 0);
}

static void open_settings_cb(lv_event_t *e) { (void)e; ui_show_settings(); }

static void build_dashboard(void)
{
    scr_dash = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_dash, COL_BG, 0);
    lv_obj_set_style_pad_all(scr_dash, 10, 0);
    lv_obj_remove_flag(scr_dash, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(scr_dash);
    lv_label_set_text(title, "Room monitor");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 2);

    status_lbl = lv_label_create(scr_dash);
    lv_label_set_text(status_lbl, "BME280  waiting...");
    lv_obj_set_style_text_color(status_lbl, COL_MUTED, 0);
    lv_obj_set_style_text_font(status_lbl, &lv_font_montserrat_12, 0);
    lv_obj_align_to(status_lbl, title, LV_ALIGN_OUT_RIGHT_BOTTOM, 12, -2);

    lv_obj_t *btn = lv_button_create(scr_dash);
    lv_obj_set_size(btn, 40, 32);
    lv_obj_align(btn, LV_ALIGN_TOP_RIGHT, 0, -2);
    lv_obj_add_event_cb(btn, open_settings_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *icon = lv_label_create(btn);
    lv_label_set_text(icon, LV_SYMBOL_SETTINGS);
    lv_obj_center(icon);

    lv_obj_t *row = lv_obj_create(scr_dash);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), 96);
    lv_obj_align(row, LV_ALIGN_TOP_LEFT, 0, 36);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_card(row, &card_t_, "Temperature", COL_TEMP);
    make_card(row, &card_h, "Humidity", COL_HUM);
    make_card(row, &card_p, "Pressure", COL_PRESS);

    chart = lv_chart_create(scr_dash);
    lv_obj_set_size(chart, 460, 140);
    lv_obj_align(chart, LV_ALIGN_TOP_LEFT, 0, 140);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, CHART_POINTS);
    lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_div_line_count(chart, 4, 6);
    /* temperature in 0.1 degC on the left axis, humidity in % on the right */
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, 150, 400);
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_SECONDARY_Y, 0, 100);
    lv_obj_set_style_bg_color(chart, COL_CARD, 0);
    lv_obj_set_style_border_width(chart, 0, 0);
    lv_obj_set_style_radius(chart, 8, 0);
    lv_obj_set_style_line_color(chart, lv_color_hex(0x2C3442), LV_PART_MAIN);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR); /* no dots, just lines */
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    ser_t = lv_chart_add_series(chart, COL_TEMP, LV_CHART_AXIS_PRIMARY_Y);
    ser_h = lv_chart_add_series(chart, COL_HUM, LV_CHART_AXIS_SECONDARY_Y);

    lv_obj_t *legend = lv_label_create(scr_dash);
    lv_label_set_recolor(legend, true);
    lv_label_set_text(legend, "#F0892A temp 15-40 \xC2\xB0""C#   #3BA7E8 humidity 0-100 %#   last 120 samples");
    lv_obj_set_style_text_font(legend, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(legend, COL_MUTED, 0);
    lv_obj_align(legend, LV_ALIGN_BOTTOM_LEFT, 0, 4);

    alarm_lbl = lv_label_create(scr_dash);
    lv_label_set_text(alarm_lbl, "");
    lv_obj_set_style_text_color(alarm_lbl, COL_ALARM, 0);
    lv_obj_set_style_text_font(alarm_lbl, &lv_font_montserrat_12, 0);
    lv_obj_align(alarm_lbl, LV_ALIGN_BOTTOM_RIGHT, 0, 4);
}

void ui_show_sample(const env_sample_t *s)
{
    app_settings_t cfg;
    settings_get(&cfg);

    if (!s->ok) {
        lv_label_set_text(status_lbl, LV_SYMBOL_WARNING "  BME280 not responding");
        lv_obj_set_style_text_color(status_lbl, COL_ALARM, 0);
        return;
    }
    lv_label_set_text_fmt(status_lbl, "BME280 (sim)  every %lu ms",
                          (unsigned long)cfg.interval_ms);
    lv_obj_set_style_text_color(status_lbl, COL_MUTED, 0);

    track(&card_t_, s->temp_c);
    track(&card_h, s->hum_pct);
    track(&card_p, s->press_hpa);

    /* lv_label_set_text_fmt has no %f unless LV_USE_FLOAT, so snprintf */
    char buf[48];
    bool f = cfg.fahrenheit;
    snprintf(buf, sizeof buf, "%.1f %s", to_unit(s->temp_c, f), unit(f));
    lv_label_set_text(card_t_.value, buf);
    snprintf(buf, sizeof buf, "min %.1f  max %.1f", to_unit(card_t_.min, f), to_unit(card_t_.max, f));
    lv_label_set_text(card_t_.minmax, buf);

    snprintf(buf, sizeof buf, "%.1f %%", s->hum_pct);
    lv_label_set_text(card_h.value, buf);
    snprintf(buf, sizeof buf, "min %.1f  max %.1f", card_h.min, card_h.max);
    lv_label_set_text(card_h.minmax, buf);

    snprintf(buf, sizeof buf, "%.1f", s->press_hpa);
    lv_label_set_text(card_p.value, buf);
    snprintf(buf, sizeof buf, "hPa   %.1f - %.1f", card_p.min, card_p.max);
    lv_label_set_text(card_p.minmax, buf);

    set_card_alarm(&card_t_, s->temp_alarm);
    set_card_alarm(&card_h, s->hum_alarm);

    if (s->temp_alarm || s->hum_alarm) {
        snprintf(buf, sizeof buf, LV_SYMBOL_WARNING " %s%s%s", s->temp_alarm ? "too warm" : "",
                 s->temp_alarm && s->hum_alarm ? ", " : "", s->hum_alarm ? "too humid" : "");
        lv_label_set_text(alarm_lbl, buf);
    } else {
        lv_label_set_text(alarm_lbl, "");
    }

    lv_chart_set_next_value(chart, ser_t, (int32_t)(s->temp_c * 10.0f));
    lv_chart_set_next_value(chart, ser_h, (int32_t)s->hum_pct);
}

/* ------------------------------------------------------------- settings -- */

static void refresh_setting_labels(void)
{
    app_settings_t cfg;
    settings_get(&cfg);
    char buf[48];
    snprintf(buf, sizeof buf, "Temperature alarm above  %.0f %s",
             to_unit(cfg.temp_alarm_c, cfg.fahrenheit), unit(cfg.fahrenheit));
    lv_label_set_text(lbl_temp_lim, buf);
    snprintf(buf, sizeof buf, "Humidity alarm above  %.0f %%", cfg.hum_alarm_pct);
    lv_label_set_text(lbl_hum_lim, buf);
    snprintf(buf, sizeof buf, "Simulated heater  +%.0f \xC2\xB0""C", board_get_heater());
    lv_label_set_text(lbl_heater, buf);
}

static void setting_changed_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    app_settings_t cfg;
    settings_get(&cfg);

    if (obj == sl_temp)          cfg.temp_alarm_c = (float)lv_slider_get_value(sl_temp);
    else if (obj == sl_hum)      cfg.hum_alarm_pct = (float)lv_slider_get_value(sl_hum);
    else if (obj == dd_interval) cfg.interval_ms = intervals[lv_dropdown_get_selected(dd_interval)];
    else if (obj == sw_f)        cfg.fahrenheit = lv_obj_has_state(sw_f, LV_STATE_CHECKED);
    else if (obj == sl_heater)   board_set_heater((float)lv_slider_get_value(sl_heater));

    settings_set(&cfg);
    refresh_setting_labels();
}

static lv_obj_t *add_slider(lv_obj_t *parent, lv_obj_t **lbl, int min, int max, int val, lv_color_t c)
{
    *lbl = lv_label_create(parent);
    lv_obj_t *s = lv_slider_create(parent);
    lv_obj_set_width(s, LV_PCT(95));
    lv_slider_set_range(s, min, max);
    lv_slider_set_value(s, val, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s, c, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, c, LV_PART_KNOB);
    lv_obj_add_event_cb(s, setting_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);
    return s;
}

static void back_cb(lv_event_t *e) { (void)e; ui_show_dashboard(); }

static void build_settings(void)
{
    app_settings_t cfg;
    settings_get(&cfg);

    scr_set = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr_set, COL_BG, 0);
    lv_obj_set_style_pad_all(scr_set, 10, 0);

    lv_obj_t *btn = lv_button_create(scr_set);
    lv_obj_set_size(btn, 40, 32);
    lv_obj_align(btn, LV_ALIGN_TOP_LEFT, 0, -2);
    lv_obj_add_event_cb(btn, back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *icon = lv_label_create(btn);
    lv_label_set_text(icon, LV_SYMBOL_LEFT);
    lv_obj_center(icon);

    lv_obj_t *title = lv_label_create(scr_set);
    lv_label_set_text(title, "Settings");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 52, 2);

    lv_obj_t *col = lv_obj_create(scr_set);
    lv_obj_set_size(col, LV_PCT(100), 262);
    lv_obj_align(col, LV_ALIGN_TOP_LEFT, 0, 38);
    lv_obj_set_style_bg_color(col, COL_CARD, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_style_radius(col, 8, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(col, 6, 0);

    sl_temp = add_slider(col, &lbl_temp_lim, 20, 40, (int)cfg.temp_alarm_c, COL_TEMP);
    sl_hum  = add_slider(col, &lbl_hum_lim, 30, 90, (int)cfg.hum_alarm_pct, COL_HUM);

    lv_obj_t *row = lv_obj_create(col);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);

    lv_label_set_text(lv_label_create(row), "Sample every");
    dd_interval = lv_dropdown_create(row);
    lv_dropdown_set_options(dd_interval, "0.5 s\n1 s\n2 s\n5 s");
    lv_obj_set_width(dd_interval, 90);
    for (uint32_t i = 0; i < 4; i++)
        if (intervals[i] == cfg.interval_ms) lv_dropdown_set_selected(dd_interval, i);
    lv_obj_add_event_cb(dd_interval, setting_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_label_set_text(lv_label_create(row), "   \xC2\xB0""F");
    sw_f = lv_switch_create(row);
    if (cfg.fahrenheit) lv_obj_add_state(sw_f, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw_f, setting_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);

    sl_heater = add_slider(col, &lbl_heater, 0, 15, (int)board_get_heater(), COL_ALARM);
    lv_obj_t *hint = lv_label_create(col);
    lv_label_set_text(hint, "No hardware yet: the heater warms the simulated room so you can test the alarms.");
    lv_obj_set_width(hint, LV_PCT(100));
    lv_obj_set_style_text_color(hint, COL_MUTED, 0);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);

    refresh_setting_labels();
}

/* ---------------------------------------------------------------------- */

void ui_create(void)
{
    build_dashboard();
    build_settings();
    lv_screen_load(scr_dash);
}

void ui_show_dashboard(void) { lv_screen_load(scr_dash); }

void ui_show_settings(void)
{
    refresh_setting_labels();
    lv_screen_load(scr_set);
}
