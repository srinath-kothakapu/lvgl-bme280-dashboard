#ifndef APP_H
#define APP_H

#include <stdint.h>
#include <stdbool.h>
#include "FreeRTOS.h"
#include "queue.h"

/* one reading, sent from the sensor task to the UI and logger by value */
typedef struct {
    uint32_t t_ms;
    float temp_c;
    float hum_pct;
    float press_hpa;
    bool ok;            /* false if the read failed, values are then old */
    bool temp_alarm;
    bool hum_alarm;
} env_sample_t;

typedef struct {
    float temp_alarm_c;
    float hum_alarm_pct;
    uint32_t interval_ms;
    bool fahrenheit;
} app_settings_t;

/* settings.c - shared between UI (writes) and sensor task (reads), mutex inside */
void settings_init(uint32_t interval_ms);
void settings_get(app_settings_t *out);
void settings_set(const app_settings_t *in);

/* board_sim.c - what a board file would be on real hardware */
void     board_init(float heater_c);
void     board_set_heater(float heater_c);
float    board_get_heater(void);
int      board_i2c_read(void *ctx, uint8_t reg, uint8_t *buf, size_t len);
int      board_i2c_write(void *ctx, uint8_t reg, uint8_t val);
void     board_delay_ms(uint32_t ms);
uint32_t board_millis(void);

void sensor_task_start(QueueHandle_t ui_q, QueueHandle_t log_q);
void logger_task_start(QueueHandle_t log_q);
void ui_task_start(QueueHandle_t ui_q);

/* command line options, only used on the PC build */
typedef struct {
    int run_seconds;        /* 0 = run until the window is closed */
    float heater_c;
    uint32_t interval_ms;
    const char *shot_dir;   /* headless: where to save screenshots */
} app_options_t;
extern app_options_t g_opts;

#endif
