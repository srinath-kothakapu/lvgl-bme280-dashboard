/*
 * Small BME280 driver (temperature, humidity, pressure).
 *
 * Doesn't know anything about the MCU. You give it two functions to read and
 * write registers over I2C and one to wait, and it does the rest. That way the
 * same code runs against the real chip and against the simulated one.
 *
 * Compensation uses the integer formulas from the Bosch datasheet
 * (BST-BME280-DS002, section 4.2.3 / 8.2), so no float is needed on the MCU.
 */
#ifndef BME280_H
#define BME280_H

#include <stdint.h>
#include <stddef.h>

#define BME280_I2C_ADDR      0x76
#define BME280_CHIP_ID       0x60

#define BME280_REG_CALIB00   0x88   /* 0x88..0xA1, 26 bytes */
#define BME280_REG_ID        0xD0
#define BME280_REG_RESET     0xE0
#define BME280_REG_CALIB26   0xE1   /* 0xE1..0xE7, 7 bytes */
#define BME280_REG_CTRL_HUM  0xF2
#define BME280_REG_STATUS    0xF3
#define BME280_REG_CTRL_MEAS 0xF4
#define BME280_REG_CONFIG    0xF5
#define BME280_REG_DATA      0xF7   /* 0xF7..0xFE, 8 bytes, read in one go */

#define BME280_STATUS_MEASURING 0x08
#define BME280_STATUS_IM_UPDATE 0x01
#define BME280_RESET_WORD       0xB6

/* return 0 on success, anything else is an error */
typedef int  (*bme280_read_fn)(void *ctx, uint8_t reg, uint8_t *buf, size_t len);
typedef int  (*bme280_write_fn)(void *ctx, uint8_t reg, uint8_t val);
typedef void (*bme280_delay_fn)(uint32_t ms);

typedef struct {
    uint16_t T1; int16_t T2, T3;
    uint16_t P1; int16_t P2, P3, P4, P5, P6, P7, P8, P9;
    uint8_t  H1; int16_t H2; uint8_t H3; int16_t H4, H5; int8_t H6;
} bme280_calib_t;

typedef struct {
    bme280_read_fn  read;
    bme280_write_fn write;
    bme280_delay_fn delay_ms;
    void *ctx;
    bme280_calib_t calib;
} bme280_dev_t;

typedef struct {
    int32_t  temp_centi_c;   /* 2508 = 25.08 degC */
    uint32_t press_q24_8;    /* Pa in Q24.8, divide by 256 */
    uint32_t hum_q22_10;     /* %RH in Q22.10, divide by 1024 */
} bme280_data_t;

enum {
    BME280_OK = 0,
    BME280_E_BUS = -1,
    BME280_E_ID = -2,
    BME280_E_TIMEOUT = -3,
};

int bme280_init(bme280_dev_t *dev);

/* One forced-mode measurement, oversampling x1 for all three. */
int bme280_read_forced(bme280_dev_t *dev, bme280_data_t *out);

/* Parsing and compensation, public so they can be unit tested on the PC. */
void     bme280_parse_calib(const uint8_t c1[26], const uint8_t c2[7], bme280_calib_t *cal);
int32_t  bme280_comp_temp(const bme280_calib_t *cal, int32_t adc_T, int32_t *t_fine);
uint32_t bme280_comp_press(const bme280_calib_t *cal, int32_t adc_P, int32_t t_fine);
uint32_t bme280_comp_hum(const bme280_calib_t *cal, int32_t adc_H, int32_t t_fine);

#endif
