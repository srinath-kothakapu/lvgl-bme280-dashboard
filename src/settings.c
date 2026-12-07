#include "app.h"
#include "semphr.h"

static SemaphoreHandle_t lock;
static app_settings_t cur = {
    .temp_alarm_c = 30.0f,
    .hum_alarm_pct = 70.0f,
    .interval_ms = 1000,
    .fahrenheit = false,
};

void settings_init(uint32_t interval_ms)
{
    lock = xSemaphoreCreateMutex();
    configASSERT(lock);
    if (interval_ms)
        cur.interval_ms = interval_ms;
}

/* copy in and out under the mutex, so nobody ever sees half an update */
void settings_get(app_settings_t *out)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    *out = cur;
    xSemaphoreGive(lock);
}

void settings_set(const app_settings_t *in)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    cur = *in;
    if (cur.interval_ms < 200) cur.interval_ms = 200;
    xSemaphoreGive(lock);
}
