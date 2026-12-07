/*
 * UI task: the only task that touches LVGL. It takes new samples from the
 * queue, then lets LVGL do its redraw work, then sleeps until LVGL wants to
 * run again (max 20 ms so the touch input still feels quick).
 */
#include <stdlib.h>
#include <stdio.h>
#include "app.h"
#include "task.h"
#include "lvgl.h"
#include "ui/ui.h"
#include "display_port.h"

#define UI_STACK  16384   /* LVGL rendering needs a fair bit, PC build anyway */
#define UI_PRIO   (tskIDLE_PRIORITY + 2)

static QueueHandle_t ui_q;

static uint32_t tick_cb(void) { return board_millis(); }

static void ui_task(void *arg)
{
    (void)arg;
    lv_init();
    lv_tick_set_cb(tick_cb);
    display_port_init();
    ui_create();

    uint32_t start = board_millis();
    for (;;) {
        env_sample_t s;
        while (xQueueReceive(ui_q, &s, 0) == pdPASS)
            ui_show_sample(&s);

        uint32_t next = lv_timer_handler();
        if (next > 20) next = 20;
        if (next < 1) next = 1;
        vTaskDelay(pdMS_TO_TICKS(next));

        if (display_port_closed())
            exit(0);
        if (g_opts.run_seconds > 0 && board_millis() - start >= (uint32_t)g_opts.run_seconds * 1000u) {
            display_port_finish();
            fflush(stdout);
            exit(0);
        }
    }
}

void ui_task_start(QueueHandle_t q)
{
    ui_q = q;
    BaseType_t ok = xTaskCreate(ui_task, "ui", UI_STACK, NULL, UI_PRIO, NULL);
    configASSERT(ok == pdPASS);
}
