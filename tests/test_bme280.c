/*
 * Tests for the BME280 driver. Runs on the PC, no hardware.
 *
 * 1. the integer compensation against the worked example in the datasheet
 * 2. the integer compensation against the floating point formulas from the
 *    datasheet, over the whole useful range
 * 3. the full driver (init + forced read) against the simulated chip
 * 4. the error paths
 *
 * Each test names the requirement in docs/requirements.md it covers.
 */
#include <stdio.h>
#include <math.h>
#include "bme280.h"
#include "bme280_sim.h"

static int failures, checks;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; \
    printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const bme280_calib_t cal = {
    .T1 = 27504, .T2 = 26435, .T3 = -1000,
    .P1 = 36477, .P2 = -10685, .P3 = 3024, .P4 = 2855, .P5 = 140,
    .P6 = -7, .P7 = 15500, .P8 = -14600, .P9 = 6000,
    .H1 = 75, .H2 = 362, .H3 = 0, .H4 = 324, .H5 = 0, .H6 = 30,
};

/* ---- floating point versions, copied from the datasheet, only used here ---- */
static double ref_temp(int32_t adc_T, int32_t *t_fine)
{
    double v1 = (adc_T / 16384.0 - cal.T1 / 1024.0) * cal.T2;
    double v2 = (adc_T / 131072.0 - cal.T1 / 8192.0) * (adc_T / 131072.0 - cal.T1 / 8192.0) * cal.T3;
    *t_fine = (int32_t)(v1 + v2);
    return (v1 + v2) / 5120.0;
}

static double ref_press(int32_t adc_P, int32_t t_fine)
{
    double v1 = t_fine / 2.0 - 64000.0;
    double v2 = v1 * v1 * cal.P6 / 32768.0;
    v2 = v2 + v1 * cal.P5 * 2.0;
    v2 = v2 / 4.0 + cal.P4 * 65536.0;
    v1 = (cal.P3 * v1 * v1 / 524288.0 + cal.P2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * cal.P1;
    if (v1 == 0.0) return 0;
    double p = 1048576.0 - adc_P;
    p = (p - v2 / 4096.0) * 6250.0 / v1;
    v1 = cal.P9 * p * p / 2147483648.0;
    v2 = p * cal.P8 / 32768.0;
    return p + (v1 + v2 + cal.P7) / 16.0;
}

static double ref_hum(int32_t adc_H, int32_t t_fine)
{
    double h = t_fine - 76800.0;
    h = (adc_H - (cal.H4 * 64.0 + cal.H5 / 16384.0 * h)) *
        (cal.H2 / 65536.0 * (1.0 + cal.H6 / 67108864.0 * h * (1.0 + cal.H3 / 67108864.0 * h)));
    h = h * (1.0 - cal.H1 * h / 524288.0);
    if (h > 100.0) h = 100.0;
    if (h < 0.0) h = 0.0;
    return h;
}

/* R1: datasheet worked example (BMP280 datasheet 3.12, same T/P formulas) */
static void test_datasheet_example(void)
{
    printf("datasheet example (R1)\n");
    int32_t t_fine;
    int32_t t = bme280_comp_temp(&cal, 519888, &t_fine);
    CHECK(t == 2508, "T = %d, expected 2508", t);
    CHECK(t_fine == 128422, "t_fine = %d, expected 128422", t_fine);

    double p = bme280_comp_press(&cal, 415148, t_fine) / 256.0;
    CHECK(fabs(p - 100653.27) < 0.5, "p = %.2f Pa, expected 100653.27", p);
}

/* R2: integer maths matches the float reference over the whole range */
static void test_int_vs_float(void)
{
    printf("integer vs float formulas (R2)\n");
    double worst_t = 0, worst_p = 0, worst_h = 0;

    for (int32_t adc_T = 400000; adc_T <= 600000; adc_T += 997) {
        int32_t tf_i, tf_d;
        double ti = bme280_comp_temp(&cal, adc_T, &tf_i) / 100.0;
        double td = ref_temp(adc_T, &tf_d);
        if (fabs(ti - td) > worst_t) worst_t = fabs(ti - td);

        for (int32_t adc_P = 250000; adc_P <= 500000; adc_P += 12345) {
            double pi = bme280_comp_press(&cal, adc_P, tf_i) / 256.0;
            double pd = ref_press(adc_P, tf_d);
            if (pd > 30000 && pd < 110000 && fabs(pi - pd) > worst_p) worst_p = fabs(pi - pd);
        }
        for (int32_t adc_H = 20000; adc_H <= 40000; adc_H += 503) {
            double hi = bme280_comp_hum(&cal, adc_H, tf_i) / 1024.0;
            double hd = ref_hum(adc_H, tf_d);
            if (fabs(hi - hd) > worst_h) worst_h = fabs(hi - hd);
        }
    }
    printf("  worst difference: T %.3f degC, p %.2f Pa, H %.3f %%RH\n", worst_t, worst_p, worst_h);
    CHECK(worst_t <= 0.01, "temperature differs by %.3f", worst_t);
    CHECK(worst_p <= 2.0, "pressure differs by %.2f Pa", worst_p);
    CHECK(worst_h <= 0.1, "humidity differs by %.3f", worst_h);
}

/* R3: calibration bytes from the chip are unpacked correctly (H4/H5 share 0xE5) */
static void test_parse_calib(void)
{
    printf("calibration parsing (R3)\n");
    bme280_sim_t sim;
    bme280_sim_init(&sim);
    bme280_calib_t got;
    bme280_parse_calib(&sim.regs[BME280_REG_CALIB00], &sim.regs[BME280_REG_CALIB26], &got);
#define SAME(f) CHECK(got.f == cal.f, #f " = %d, expected %d", (int)got.f, (int)cal.f)
    SAME(T1); SAME(T2); SAME(T3);
    SAME(P1); SAME(P2); SAME(P3); SAME(P4); SAME(P5); SAME(P6); SAME(P7); SAME(P8); SAME(P9);
    SAME(H1); SAME(H2); SAME(H3); SAME(H4); SAME(H5); SAME(H6);
#undef SAME

    /* negative H4/H5 too, those are signed 12 bit */
    uint8_t c2[7] = { 0x6A, 0x01, 0x00, 0xF0, 0x3E, 0xFF, 0x1E };
    bme280_parse_calib(&sim.regs[BME280_REG_CALIB00], c2, &got);
    CHECK(got.H4 == -242, "H4 = %d, expected -242", got.H4);
    CHECK(got.H5 == -13, "H5 = %d, expected -13", got.H5);
}

static void no_delay(uint32_t ms) { (void)ms; }

static bme280_dev_t make_dev(bme280_sim_t *sim)
{
    bme280_dev_t d = { .read = bme280_sim_read, .write = bme280_sim_write,
                       .delay_ms = no_delay, .ctx = sim };
    return d;
}

/* R4: init + forced read through the register interface gives back the set values */
static void test_driver_roundtrip(void)
{
    printf("driver against simulated chip (R4)\n");
    bme280_sim_t sim;
    bme280_sim_init(&sim);
    bme280_dev_t dev = make_dev(&sim);
    CHECK(bme280_init(&dev) == BME280_OK, "init failed");
    CHECK(sim.regs[BME280_REG_CTRL_HUM] == 0x01, "ctrl_hum not set");

    const double cases[][3] = {
        { -10.0, 20.0, 95000.0 }, { 0.0, 50.0, 101325.0 }, { 23.45, 41.2, 100800.0 },
        { 35.0, 80.0, 102500.0 }, { 60.0, 10.0, 90000.0 },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        bme280_sim_set_env(&sim, cases[i][0], cases[i][1], cases[i][2]);
        bme280_data_t d;
        CHECK(bme280_read_forced(&dev, &d) == BME280_OK, "read failed");
        double t = d.temp_centi_c / 100.0, h = d.hum_q22_10 / 1024.0, p = d.press_q24_8 / 256.0;
        CHECK(fabs(t - cases[i][0]) <= 0.02, "T %.2f vs %.2f", t, cases[i][0]);
        CHECK(fabs(h - cases[i][1]) <= 0.1, "H %.2f vs %.2f", h, cases[i][1]);
        CHECK(fabs(p - cases[i][2]) <= 3.0, "p %.1f vs %.1f", p, cases[i][2]);
    }
}

/* R5: errors are reported, not hidden */
static void test_errors(void)
{
    printf("error handling (R5)\n");
    bme280_sim_t sim;
    bme280_dev_t dev;

    bme280_sim_init(&sim);
    sim.absent = true;
    dev = make_dev(&sim);
    CHECK(bme280_init(&dev) == BME280_E_BUS, "missing chip not detected");

    bme280_sim_init(&sim);
    sim.regs[BME280_REG_ID] = 0x58; /* BMP280 */
    dev = make_dev(&sim);
    CHECK(bme280_init(&dev) == BME280_E_ID, "wrong chip id not detected");

    bme280_sim_init(&sim);
    dev = make_dev(&sim);
    CHECK(bme280_init(&dev) == BME280_OK, "init failed");
    bme280_data_t d;
    sim.fail_next = 1;
    CHECK(bme280_read_forced(&dev, &d) == BME280_E_BUS, "bus error not reported");
    CHECK(bme280_read_forced(&dev, &d) == BME280_OK, "did not recover after bus error");

    sim.stuck_busy = true;
    CHECK(bme280_read_forced(&dev, &d) == BME280_E_TIMEOUT, "stuck chip not detected");
}

int main(void)
{
    test_datasheet_example();
    test_int_vs_float();
    test_parse_calib();
    test_driver_roundtrip();
    test_errors();
    printf("\n%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
