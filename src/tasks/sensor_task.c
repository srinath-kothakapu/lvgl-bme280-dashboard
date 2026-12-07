/*
 * Sensor task: reads the BME280 every interval_ms and sends the result to the
 * UI and the logger. Highest priority of the three, so the timing stays
 * steady even when the UI is busy redrawing the chart.
 */
#include "app.h"
#include "task.h"
#include "bme280.h"

#define SENSOR_STACK   2048
#define SENSOR_PRIO    (tskIDLE_PRIORITY + 3)
#define TEMP_HYST_C    0.5f
#define HUM_HYST_PCT   2.0f
#define MAX_FAILS      3

static QueueHandle_t ui_q, log_q;

static void send_drop_oldest(QueueHandle_t q, const env_sample_t *s)
{
    /* The UI only cares about recent values. If it fell behind, throw away
     * the oldest one instead of blocking the sensor task. */
    if (xQueueSend(q, s, 0) != pdPASS) {
        env_sample_t old;
        xQueueReceive(q, &old, 0);
        xQueueSend(q, s, 0);
    }
}

static void sensor_task(void *arg)
{
    (void)arg;
    bme280_dev_t dev = {
        .read = board_i2c_read, .write = board_i2c_write,
        .delay_ms = board_delay_ms, .ctx = NULL,
    };
    bool ready = false;
    int fails = 0;
    env_sample_t s = { 0 };
    TickType_t last = xTaskGetTickCount();

    for (;;) {
        app_settings_t cfg;
        settings_get(&cfg);

        if (!ready) {
            ready = (bme280_init(&dev) == BME280_OK);
            fails = 0;
        }

        bme280_data_t d;
        if (ready && bme280_read_forced(&dev, &d) == BME280_OK) {
            fails = 0;
            s.ok = true;
            s.temp_c = d.temp_centi_c / 100.0f;
            s.hum_pct = d.hum_q22_10 / 1024.0f;
            s.press_hpa = d.press_q24_8 / 25600.0f;

            /* alarm with hysteresis so it doesn't flicker around the limit */
            if (s.temp_c > cfg.temp_alarm_c) s.temp_alarm = true;
            else if (s.temp_c < cfg.temp_alarm_c - TEMP_HYST_C) s.temp_alarm = false;
            if (s.hum_pct > cfg.hum_alarm_pct) s.hum_alarm = true;
            else if (s.hum_pct < cfg.hum_alarm_pct - HUM_HYST_PCT) s.hum_alarm = false;
        } else {
            s.ok = false;
            if (++fails >= MAX_FAILS)
                ready = false; /* try a full init again next time */
        }
        s.t_ms = board_millis();

        send_drop_oldest(ui_q, &s);
        send_drop_oldest(log_q, &s);

        /* DelayUntil, not Delay, so the read time doesn't add up as drift */
        vTaskDelayUntil(&last, pdMS_TO_TICKS(cfg.interval_ms));
    }
}

void sensor_task_start(QueueHandle_t ui, QueueHandle_t log)
{
    ui_q = ui;
    log_q = log;
    BaseType_t ok = xTaskCreate(sensor_task, "sensor", SENSOR_STACK, NULL, SENSOR_PRIO, NULL);
    configASSERT(ok == pdPASS);
}
