/*
 * BME280 dashboard - LVGL + FreeRTOS, PC build.
 *
 *   sensor task (prio 3) --queue--> ui task (prio 2)     LVGL, display, touch
 *                        \-queue--> logger task (prio 1)  CSV to stdout
 *
 * Options:
 *   --seconds N     stop after N seconds (needed for the headless build)
 *   --heater C      start with the simulated heater at +C degC
 *   --interval MS   sample interval, default 1000
 *   --shots DIR     headless: save screenshots of both screens to DIR at the end
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "task.h"

app_options_t g_opts = { .run_seconds = 0, .heater_c = 0.0f, .interval_ms = 1000, .shot_dir = NULL };

static void usage(const char *prog)
{
    fprintf(stderr, "usage: %s [--seconds N] [--heater C] [--interval MS] [--shots DIR]\n", prog);
    exit(2);
}

static void parse_args(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (i + 1 >= argc) usage(argv[0]);
        if (!strcmp(argv[i], "--seconds"))       g_opts.run_seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--heater"))   g_opts.heater_c = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--interval")) g_opts.interval_ms = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shots"))    g_opts.shot_dir = argv[++i];
        else usage(argv[0]);
    }
#ifdef DASHBOARD_HEADLESS
    if (g_opts.run_seconds <= 0) {
        fprintf(stderr, "headless build needs --seconds\n");
        exit(2);
    }
#endif
}

int main(int argc, char **argv)
{
    parse_args(argc, argv);

    settings_init(g_opts.interval_ms);
    board_init(g_opts.heater_c);

    /* UI queue is short on purpose, the UI only needs the newest values.
     * The logger gets a longer one so a slow stdout doesn't lose lines. */
    QueueHandle_t ui_q  = xQueueCreate(4, sizeof(env_sample_t));
    QueueHandle_t log_q = xQueueCreate(16, sizeof(env_sample_t));
    configASSERT(ui_q && log_q);

    sensor_task_start(ui_q, log_q);
    ui_task_start(ui_q);
    logger_task_start(log_q);

    vTaskStartScheduler();
    return 1; /* only gets here if there wasn't enough heap for the idle task */
}

/* FreeRTOS hooks */
void vApplicationMallocFailedHook(void)
{
    fprintf(stderr, "FreeRTOS heap is full\n");
    abort();
}
