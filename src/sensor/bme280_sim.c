#include "bme280_sim.h"
#include "bme280.h"
#include <string.h>

/*
 * Calibration words for the fake chip. T and P are the example values from
 * the BMP280 datasheet (same formulas as the BME280). The H values are typical
 * numbers I found in real BME280 dumps people posted.
 */
static const bme280_calib_t sim_cal = {
    .T1 = 27504, .T2 = 26435, .T3 = -1000,
    .P1 = 36477, .P2 = -10685, .P3 = 3024, .P4 = 2855, .P5 = 140,
    .P6 = -7, .P7 = 15500, .P8 = -14600, .P9 = 6000,
    .H1 = 75, .H2 = 362, .H3 = 0, .H4 = 324, .H5 = 0, .H6 = 30,
};

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8); }

static void load_calib(bme280_sim_t *s)
{
    uint8_t *c1 = &s->regs[BME280_REG_CALIB00];
    put16(&c1[0], sim_cal.T1);  put16(&c1[2], (uint16_t)sim_cal.T2); put16(&c1[4], (uint16_t)sim_cal.T3);
    put16(&c1[6], sim_cal.P1);  put16(&c1[8], (uint16_t)sim_cal.P2); put16(&c1[10], (uint16_t)sim_cal.P3);
    put16(&c1[12], (uint16_t)sim_cal.P4); put16(&c1[14], (uint16_t)sim_cal.P5);
    put16(&c1[16], (uint16_t)sim_cal.P6); put16(&c1[18], (uint16_t)sim_cal.P7);
    put16(&c1[20], (uint16_t)sim_cal.P8); put16(&c1[22], (uint16_t)sim_cal.P9);
    c1[25] = sim_cal.H1;

    uint8_t *c2 = &s->regs[BME280_REG_CALIB26];
    put16(&c2[0], (uint16_t)sim_cal.H2);
    c2[2] = sim_cal.H3;
    c2[3] = (uint8_t)(sim_cal.H4 >> 4);
    c2[4] = (uint8_t)((sim_cal.H4 & 0x0F) | ((sim_cal.H5 & 0x0F) << 4));
    c2[5] = (uint8_t)(sim_cal.H5 >> 4);
    c2[6] = (uint8_t)sim_cal.H6;
}

void bme280_sim_init(bme280_sim_t *s)
{
    memset(s, 0, sizeof *s);
    s->fail_reg = -1;
    s->regs[BME280_REG_ID] = BME280_CHIP_ID;
    load_calib(s);
    bme280_sim_set_env(s, 22.0, 45.0, 101325.0);
}

void bme280_sim_set_env(bme280_sim_t *s, double t, double h, double p)
{
    s->temp_c = t;
    s->hum_pct = h;
    s->press_pa = p;
}

/*
 * Going backwards from a physical value to the raw ADC value has no closed
 * form, but all three compensation functions are monotonic, so a binary
 * search over the ADC range is enough. 20 steps for 20 bit, fast enough.
 */
static int32_t find_adc_T(double t_c)
{
    int32_t lo = 0, hi = 0xFFFFF, tf;
    int32_t want = (int32_t)(t_c * 100.0);
    while (lo < hi) {
        int32_t mid = lo + (hi - lo) / 2;
        if (bme280_comp_temp(&sim_cal, mid, &tf) < want) lo = mid + 1; else hi = mid;
    }
    return lo;
}

static int32_t find_adc_P(double p_pa, int32_t t_fine)
{
    /* pressure goes DOWN when adc_P goes up */
    int32_t lo = 0, hi = 0xFFFFF;
    uint32_t want = (uint32_t)(p_pa * 256.0);
    while (lo < hi) {
        int32_t mid = lo + (hi - lo) / 2;
        if (bme280_comp_press(&sim_cal, mid, t_fine) > want) lo = mid + 1; else hi = mid;
    }
    return lo;
}

static int32_t find_adc_H(double h_pct, int32_t t_fine)
{
    int32_t lo = 0, hi = 0xFFFF;
    uint32_t want = (uint32_t)(h_pct * 1024.0);
    while (lo < hi) {
        int32_t mid = lo + (hi - lo) / 2;
        if (bme280_comp_hum(&sim_cal, mid, t_fine) < want) lo = mid + 1; else hi = mid;
    }
    return lo;
}

static void do_measurement(bme280_sim_t *s)
{
    int32_t t_fine;
    int32_t adc_T = find_adc_T(s->temp_c);
    bme280_comp_temp(&sim_cal, adc_T, &t_fine);
    int32_t adc_P = find_adc_P(s->press_pa, t_fine);
    int32_t adc_H = find_adc_H(s->hum_pct, t_fine);

    uint8_t *d = &s->regs[BME280_REG_DATA];
    d[0] = (uint8_t)(adc_P >> 12); d[1] = (uint8_t)(adc_P >> 4); d[2] = (uint8_t)((adc_P & 0xF) << 4);
    d[3] = (uint8_t)(adc_T >> 12); d[4] = (uint8_t)(adc_T >> 4); d[5] = (uint8_t)((adc_T & 0xF) << 4);
    d[6] = (uint8_t)(adc_H >> 8);  d[7] = (uint8_t)adc_H;
    s->busy_reads = 2; /* like the real chip, status says "measuring" for a bit */
}

int bme280_sim_read(void *ctx, uint8_t reg, uint8_t *buf, size_t len)
{
    bme280_sim_t *s = ctx;
    if (s->absent) return -1;
    if (s->fail_next > 0) { s->fail_next--; return -1; }
    if (s->fail_reg == reg) return -1;

    for (size_t i = 0; i < len; i++) {
        uint8_t r = (uint8_t)(reg + i);
        if (r == BME280_REG_STATUS)
            buf[i] = (s->busy_reads > 0 || s->stuck_busy) ? BME280_STATUS_MEASURING : 0;
        else
            buf[i] = s->regs[r];
    }
    if (reg == BME280_REG_STATUS && s->busy_reads > 0)
        s->busy_reads--;
    return 0;
}

int bme280_sim_write(void *ctx, uint8_t reg, uint8_t val)
{
    bme280_sim_t *s = ctx;
    if (s->absent) return -1;
    if (s->fail_next > 0) { s->fail_next--; return -1; }
    if (s->fail_reg == reg) return -1;

    switch (reg) {
    case BME280_REG_RESET:
        if (val == BME280_RESET_WORD) {
            s->regs[BME280_REG_CTRL_HUM] = 0;
            s->regs[BME280_REG_CTRL_MEAS] = 0;
            s->regs[BME280_REG_CONFIG] = 0;
        }
        break;
    case BME280_REG_CTRL_MEAS:
        s->regs[reg] = val;
        if ((val & 0x03) == 0x01 || (val & 0x03) == 0x02) {
            do_measurement(s);
            s->regs[reg] &= (uint8_t)~0x03; /* forced mode falls back to sleep */
        }
        break;
    case BME280_REG_CTRL_HUM:
    case BME280_REG_CONFIG:
        s->regs[reg] = val;
        break;
    default:
        break; /* read-only, ignore like the chip does */
    }
    return 0;
}
