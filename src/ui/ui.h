#ifndef UI_H
#define UI_H

#include "app.h"

/* everything here must only be called from the UI task (LVGL is not thread safe) */
void ui_create(void);
void ui_show_sample(const env_sample_t *s);
void ui_show_dashboard(void);
void ui_show_settings(void);

#endif
