/*
 * Fake BME280 that answers on the register level.
 *
 * I don't have the hardware yet, so this stands in for the chip. The driver
 * talks to it through the same read/write functions it would use for I2C,
 * which means the register handling, burst read and calibration parsing all
 * get exercised, not just the maths.
 *
 * You set the "real" temperature/humidity/pressure, and the sim works out the
 * raw ADC values the chip would report for them.
 */
#ifndef BME280_SIM_H
#define BME280_SIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    uint8_t regs[256];
    double temp_c, hum_pct, press_pa;
    int busy_reads;      /* status reports "measuring" for this many reads */
    int fail_next;       /* next N bus accesses fail (to test error paths) */
    bool absent;         /* no chip on the bus at all */
    bool stuck_busy;     /* status never leaves "measuring" */
    int fail_reg;        /* any access to this register fails, -1 = off */
} bme280_sim_t;

void bme280_sim_init(bme280_sim_t *sim);
void bme280_sim_set_env(bme280_sim_t *sim, double temp_c, double hum_pct, double press_pa);

/* same signatures as bme280_read_fn / bme280_write_fn, ctx = bme280_sim_t* */
int bme280_sim_read(void *ctx, uint8_t reg, uint8_t *buf, size_t len);
int bme280_sim_write(void *ctx, uint8_t reg, uint8_t val);

#endif
