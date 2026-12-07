/*
 * Logger task: writes every sample as one CSV line to stdout. On a board this
 * would go out over UART. Lowest priority, it is fine if it runs late.
 */
#include <stdio.h>
#include "app.h"
#include "task.h"

#define LOGGER_STACK 2048
#define LOGGER_PRIO  (tskIDLE_PRIORITY + 1)

static QueueHandle_t log_q;

static void logger_task(void *arg)
{
    (void)arg;
    printf("t_ms,temp_c,hum_pct,press_hpa,ok,temp_alarm,hum_alarm\n");
    fflush(stdout);

    env_sample_t s;
    for (;;) {
        if (xQueueReceive(log_q, &s, portMAX_DELAY) == pdPASS) {
            printf("%lu,%.2f,%.1f,%.2f,%d,%d,%d\n", (unsigned long)s.t_ms, s.temp_c,
                   s.hum_pct, s.press_hpa, s.ok, s.temp_alarm, s.hum_alarm);
            fflush(stdout);
        }
    }
}

void logger_task_start(QueueHandle_t q)
{
    log_q = q;
    BaseType_t ok = xTaskCreate(logger_task, "logger", LOGGER_STACK, NULL, LOGGER_PRIO, NULL);
    configASSERT(ok == pdPASS);
}
