/*
 * "Board" for the PC build.
 *
 * On a real ESP32/STM32 this file would hold the I2C driver calls. Here the
 * I2C functions talk to the simulated BME280, and before every access the
 * room model below decides what the chip should "see".
 *
 * Room model: temperature and humidity drift slowly over a few minutes, the
 * pressure wanders a little, plus some noise. There is also a "heater" you can
 * turn up from the settings screen. It doesn't jump, it follows with a time
 * constant of a few seconds like a real room would (well, a very small room).
 */
#include <math.h>
#include <stdlib.h>
#include "app.h"
#include "task.h"
#include "bme280_sim.h"

#define HEATER_TAU_S 6.0

static bme280_sim_t chip;
static volatile float heater_target;
static double heater_now;
static uint32_t last_ms;

static double noise(double amp)
{
    /* cheap, good enough to make the chart look alive */
    return amp * ((rand() / (double)RAND_MAX) * 2.0 - 1.0);
}

static void update_room(void)
{
    uint32_t now = board_millis();
    double dt = (now - last_ms) / 1000.0;
    last_ms = now;
    double t = now / 1000.0;

    heater_now += (heater_target - heater_now) * (1.0 - exp(-dt / HEATER_TAU_S));

    double temp = 22.5 + 1.2 * sin(t / 90.0) + heater_now + noise(0.05);
    /* warmer air holds more water, so relative humidity drops when it heats */
    double hum  = 46.0 + 4.0 * sin(t / 70.0 + 1.0) - 1.8 * heater_now + noise(0.3);
    double pres = 101200.0 + 80.0 * sin(t / 300.0) + noise(3.0);
    if (hum < 5.0) hum = 5.0;

    bme280_sim_set_env(&chip, temp, hum, pres);
}

void board_init(float heater_c)
{
    srand(42);
    bme280_sim_init(&chip);
    heater_target = heater_c;
    heater_now = 0;
    last_ms = board_millis();
}

void  board_set_heater(float c) { heater_target = c; }
float board_get_heater(void)    { return heater_target; }

int board_i2c_read(void *ctx, uint8_t reg, uint8_t *buf, size_t len)
{
    (void)ctx;
    return bme280_sim_read(&chip, reg, buf, len);
}

int board_i2c_write(void *ctx, uint8_t reg, uint8_t val)
{
    (void)ctx;
    if (reg == 0xF4)
        update_room(); /* new measurement is about to start */
    return bme280_sim_write(&chip, reg, val);
}

void board_delay_ms(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms) ? pdMS_TO_TICKS(ms) : 1);
}

uint32_t board_millis(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}
