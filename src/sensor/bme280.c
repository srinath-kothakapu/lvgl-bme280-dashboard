#include "bme280.h"

/* forced mode can take up to ~10 ms with x1 oversampling, give it 50 */
#define MEAS_TIMEOUT_MS 50

static uint16_t u16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static int16_t  s16le(const uint8_t *p) { return (int16_t)u16le(p); }

void bme280_parse_calib(const uint8_t c1[26], const uint8_t c2[7], bme280_calib_t *cal)
{
    cal->T1 = u16le(&c1[0]);
    cal->T2 = s16le(&c1[2]);
    cal->T3 = s16le(&c1[4]);
    cal->P1 = u16le(&c1[6]);
    cal->P2 = s16le(&c1[8]);
    cal->P3 = s16le(&c1[10]);
    cal->P4 = s16le(&c1[12]);
    cal->P5 = s16le(&c1[14]);
    cal->P6 = s16le(&c1[16]);
    cal->P7 = s16le(&c1[18]);
    cal->P8 = s16le(&c1[20]);
    cal->P9 = s16le(&c1[22]);
    /* c1[24] is 0xA0, unused */
    cal->H1 = c1[25];

    cal->H2 = s16le(&c2[0]);
    cal->H3 = c2[2];
    /* H4 and H5 are 12 bit and share register 0xE5. This is the part
     * everybody gets wrong the first time (me too). */
    cal->H4 = (int16_t)(((int8_t)c2[3] * 16) | (c2[4] & 0x0F));
    cal->H5 = (int16_t)(((int8_t)c2[5] * 16) | (c2[4] >> 4));
    cal->H6 = (int8_t)c2[6];
}

int32_t bme280_comp_temp(const bme280_calib_t *c, int32_t adc_T, int32_t *t_fine)
{
    int32_t var1 = ((((adc_T >> 3) - ((int32_t)c->T1 << 1))) * (int32_t)c->T2) >> 11;
    int32_t var2 = (((((adc_T >> 4) - (int32_t)c->T1) * ((adc_T >> 4) - (int32_t)c->T1)) >> 12)
                    * (int32_t)c->T3) >> 14;
    *t_fine = var1 + var2;
    return (*t_fine * 5 + 128) >> 8;
}

uint32_t bme280_comp_press(const bme280_calib_t *c, int32_t adc_P, int32_t t_fine)
{
    int64_t var1 = (int64_t)t_fine - 128000;
    int64_t var2 = var1 * var1 * (int64_t)c->P6;
    var2 = var2 + ((var1 * (int64_t)c->P5) * 131072);
    var2 = var2 + ((int64_t)c->P4 * 34359738368LL);
    var1 = ((var1 * var1 * (int64_t)c->P3) / 256) + ((var1 * (int64_t)c->P2) * 4096);
    var1 = ((((int64_t)1) << 47) + var1) * (int64_t)c->P1 / 8589934592LL;
    if (var1 == 0)
        return 0; /* avoid division by zero */

    int64_t p = 1048576 - adc_P;
    p = (((p * 2147483648LL) - var2) * 3125) / var1;
    var1 = ((int64_t)c->P9 * (p / 8192) * (p / 8192)) / 33554432;
    var2 = ((int64_t)c->P8 * p) / 524288;
    p = ((p + var1 + var2) / 256) + ((int64_t)c->P7 * 16);
    return (uint32_t)p;
}

uint32_t bme280_comp_hum(const bme280_calib_t *c, int32_t adc_H, int32_t t_fine)
{
    int32_t v = t_fine - 76800;
    v = (((((adc_H << 14) - ((int32_t)c->H4 << 20) - ((int32_t)c->H5 * v)) + 16384) >> 15)
         * (((((((v * (int32_t)c->H6) >> 10) * (((v * (int32_t)c->H3) >> 11) + 32768)) >> 10)
              + 2097152) * (int32_t)c->H2 + 8192) >> 14));
    v = v - (((((v >> 15) * (v >> 15)) >> 7) * (int32_t)c->H1) >> 4);
    if (v < 0) v = 0;
    if (v > 419430400) v = 419430400;
    return (uint32_t)(v >> 12);
}

static int wait_status_clear(bme280_dev_t *dev, uint8_t mask)
{
    uint8_t st;
    for (uint32_t t = 0; t < MEAS_TIMEOUT_MS; t++) {
        if (dev->read(dev->ctx, BME280_REG_STATUS, &st, 1) != 0)
            return BME280_E_BUS;
        if ((st & mask) == 0)
            return BME280_OK;
        dev->delay_ms(1);
    }
    return BME280_E_TIMEOUT;
}

int bme280_init(bme280_dev_t *dev)
{
    uint8_t id = 0;
    if (dev->read(dev->ctx, BME280_REG_ID, &id, 1) != 0)
        return BME280_E_BUS;
    if (id != BME280_CHIP_ID)
        return BME280_E_ID; /* 0x58 would be a BMP280, no humidity */

    if (dev->write(dev->ctx, BME280_REG_RESET, BME280_RESET_WORD) != 0)
        return BME280_E_BUS;
    dev->delay_ms(3);
    int rc = wait_status_clear(dev, BME280_STATUS_IM_UPDATE);
    if (rc) return rc;

    uint8_t c1[26], c2[7];
    if (dev->read(dev->ctx, BME280_REG_CALIB00, c1, sizeof c1) != 0 ||
        dev->read(dev->ctx, BME280_REG_CALIB26, c2, sizeof c2) != 0)
        return BME280_E_BUS;
    bme280_parse_calib(c1, c2, &dev->calib);

    /* ctrl_hum only takes effect after a write to ctrl_meas, so write it first */
    if (dev->write(dev->ctx, BME280_REG_CTRL_HUM, 0x01) != 0 ||  /* osrs_h x1 */
        dev->write(dev->ctx, BME280_REG_CONFIG, 0x00) != 0)      /* filter off */
        return BME280_E_BUS;
    return BME280_OK;
}

int bme280_read_forced(bme280_dev_t *dev, bme280_data_t *out)
{
    /* osrs_t x1 (001), osrs_p x1 (001), mode forced (01) -> 0b001_001_01 */
    if (dev->write(dev->ctx, BME280_REG_CTRL_MEAS, 0x25) != 0)
        return BME280_E_BUS;
    int rc = wait_status_clear(dev, BME280_STATUS_MEASURING);
    if (rc) return rc;

    /* burst read so all three values belong to the same measurement */
    uint8_t d[8];
    if (dev->read(dev->ctx, BME280_REG_DATA, d, sizeof d) != 0)
        return BME280_E_BUS;

    int32_t adc_P = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
    int32_t adc_T = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
    int32_t adc_H = ((int32_t)d[6] << 8) | d[7];

    int32_t t_fine;
    out->temp_centi_c = bme280_comp_temp(&dev->calib, adc_T, &t_fine);
    out->press_q24_8  = bme280_comp_press(&dev->calib, adc_P, t_fine);
    out->hum_q22_10   = bme280_comp_hum(&dev->calib, adc_H, t_fine);
    return BME280_OK;
}
