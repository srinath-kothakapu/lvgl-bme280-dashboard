/*
 * No window. LVGL draws into a normal RAM buffer, the same way it would on a
 * board before sending the pixels over SPI. Used in CI and to make the
 * screenshots in docs/. At the end of a timed run it saves both screens as
 * PPM files (simple format, any image viewer opens it).
 */
#include <stdio.h>
#include <stdint.h>
#include "lvgl.h"
#include "app.h"
#include "display_port.h"
#include "ui/ui.h"

static lv_display_t *disp;
static uint32_t fb[DISP_HOR_RES * DISP_VER_RES];   /* XRGB8888 */

static void flush_cb(lv_display_t *d, const lv_area_t *area, uint8_t *px)
{
    (void)area; (void)px;
    /* direct mode: LVGL already wrote into fb at the right place */
    lv_display_flush_ready(d);
}

void display_port_init(void)
{
    disp = lv_display_create(DISP_HOR_RES, DISP_VER_RES);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(disp, fb, NULL, sizeof fb, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(disp, flush_cb);
}

bool display_port_closed(void) { return false; }

static void save_ppm(const char *name)
{
    if (!g_opts.shot_dir) return;
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(disp);

    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", g_opts.shot_dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", DISP_HOR_RES, DISP_VER_RES);
    for (int i = 0; i < DISP_HOR_RES * DISP_VER_RES; i++) {
        uint8_t rgb[3] = { (uint8_t)(fb[i] >> 16), (uint8_t)(fb[i] >> 8), (uint8_t)fb[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    fprintf(stderr, "saved %s\n", path);
}

void display_port_finish(void)
{
    save_ppm("dashboard");
    ui_show_settings();
    save_ppm("settings");
    ui_show_dashboard();
}
