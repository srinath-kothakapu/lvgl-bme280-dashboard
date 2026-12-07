/* Window on the PC, mouse works as touch. Uses the SDL driver that comes with LVGL. */
#include "lvgl.h"
#include "display_port.h"

static bool closed;

static void delete_cb(lv_event_t *e) { (void)e; closed = true; }

void display_port_init(void)
{
    lv_display_t *disp = lv_sdl_window_create(DISP_HOR_RES, DISP_VER_RES);
    lv_sdl_window_set_title(disp, "BME280 dashboard (simulated)");
    lv_display_add_event_cb(disp, delete_cb, LV_EVENT_DELETE, NULL);
    lv_sdl_mouse_create();
}

bool display_port_closed(void) { return closed; }
void display_port_finish(void) { }
