/*
 * Unit tests for the BME280 driver, using the Unity test framework.
 * Runs on the PC, no hardware.
 *
 * Each test name starts with the requirement in docs/requirements.md it covers.
 */
#include <stdio.h>
#include <math.h>
#include "unity.h"
#include "bme280.h"
#include "bme280_sim.h"

static const bme280_calib_t cal = {
    .T1 = 27504, .T2 = 26435, .T3 = -1000,
    .P1 = 36477, .P2 = -10685, .P3 = 3024, .P4 = 2855, .P5 = 140,
    .P6 = -7, .P7 = 15500, .P8 = -14600, .P9 = 6000,
    .H1 = 75, .H2 = 362, .H3 = 0, .H4 = 324, .H5 = 0, .H6 = 30,
};

static bme280_sim_t sim;
static bme280_dev_t dev;

static void no_delay(uint32_t ms) { (void)ms; }

/* fresh simulated chip and driver before every test */
void setUp(void)
{
    bme280_sim_init(&sim);
    dev = (bme280_dev_t){ .read = bme280_sim_read, .write = bme280_sim_write,
                          .delay_ms = no_delay, .ctx = &sim };
}

void tearDown(void) { }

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

/* --- R1: worked example from the BMP280 datasheet (3.12), same T/P formulas --- */

void test_R1_temperature_matches_datasheet_example(void)
{
    int32_t t_fine;
    TEST_ASSERT_EQUAL_INT32(2508, bme280_comp_temp(&cal, 519888, &t_fine));
    TEST_ASSERT_EQUAL_INT32(128422, t_fine);
}

void test_R1_pressure_matches_datasheet_example(void)
{
    double p = bme280_comp_press(&cal, 415148, 128422) / 256.0;
    TEST_ASSERT_DOUBLE_WITHIN(0.5, 100653.27, p);
}

/* --- R2: integer maths matches the float reference over the useful range --- */

void test_R2_integer_matches_float_formulas(void)
{
    double worst_t = 0, worst_p = 0, worst_h = 0;

    for (int32_t adc_T = 400000; adc_T <= 600000; adc_T += 997) {
        int32_t tf_i, tf_d;
        double ti = bme280_comp_temp(&cal, adc_T, &tf_i) / 100.0;
        worst_t = fmax(worst_t, fabs(ti - ref_temp(adc_T, &tf_d)));

        for (int32_t adc_P = 250000; adc_P <= 500000; adc_P += 12345) {
            double pd = ref_press(adc_P, tf_d);
            if (pd > 30000 && pd < 110000)
                worst_p = fmax(worst_p, fabs(bme280_comp_press(&cal, adc_P, tf_i) / 256.0 - pd));
        }
        for (int32_t adc_H = 20000; adc_H <= 40000; adc_H += 503)
            worst_h = fmax(worst_h, fabs(bme280_comp_hum(&cal, adc_H, tf_i) / 1024.0 - ref_hum(adc_H, tf_d)));
    }

    char msg[96];
    snprintf(msg, sizeof msg, "worst difference: T %.3f degC, p %.2f Pa, H %.3f %%RH", worst_t, worst_p, worst_h);
    TEST_MESSAGE(msg);
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 0.0, worst_t);
    TEST_ASSERT_DOUBLE_WITHIN(2.0, 0.0, worst_p);
    TEST_ASSERT_DOUBLE_WITHIN(0.1, 0.0, worst_h);
}

void test_R2_humidity_is_clamped_to_0_and_100(void)
{
    int32_t t_fine;
    bme280_comp_temp(&cal, 519888, &t_fine);
    TEST_ASSERT_EQUAL_UINT32(0, bme280_comp_hum(&cal, 0, t_fine));
    TEST_ASSERT_EQUAL_UINT32(100 * 1024, bme280_comp_hum(&cal, 0xFFFF, t_fine));
}

void test_R2_pressure_returns_0_instead_of_dividing_by_zero(void)
{
    bme280_calib_t c = cal;
    c.P1 = 0;
    TEST_ASSERT_EQUAL_UINT32(0, bme280_comp_press(&c, 415148, 128422));
}

/* --- R3: calibration bytes are unpacked correctly (H4/H5 share 0xE5) --- */

void test_R3_calibration_parsed_from_registers(void)
{
    bme280_calib_t got;
    bme280_parse_calib(&sim.regs[BME280_REG_CALIB00], &sim.regs[BME280_REG_CALIB26], &got);
    TEST_ASSERT_EQUAL_UINT16(cal.T1, got.T1);
    TEST_ASSERT_EQUAL_INT16(cal.T2, got.T2);
    TEST_ASSERT_EQUAL_INT16(cal.T3, got.T3);
    TEST_ASSERT_EQUAL_UINT16(cal.P1, got.P1);
    TEST_ASSERT_EQUAL_INT16(cal.P2, got.P2);
    TEST_ASSERT_EQUAL_INT16(cal.P3, got.P3);
    TEST_ASSERT_EQUAL_INT16(cal.P4, got.P4);
    TEST_ASSERT_EQUAL_INT16(cal.P5, got.P5);
    TEST_ASSERT_EQUAL_INT16(cal.P6, got.P6);
    TEST_ASSERT_EQUAL_INT16(cal.P7, got.P7);
    TEST_ASSERT_EQUAL_INT16(cal.P8, got.P8);
    TEST_ASSERT_EQUAL_INT16(cal.P9, got.P9);
    TEST_ASSERT_EQUAL_UINT8(cal.H1, got.H1);
    TEST_ASSERT_EQUAL_INT16(cal.H2, got.H2);
    TEST_ASSERT_EQUAL_UINT8(cal.H3, got.H3);
    TEST_ASSERT_EQUAL_INT16(cal.H4, got.H4);
    TEST_ASSERT_EQUAL_INT16(cal.H5, got.H5);
    TEST_ASSERT_EQUAL_INT8(cal.H6, got.H6);
}

void test_R3_negative_H4_H5_are_sign_extended(void)
{
    uint8_t c2[7] = { 0x6A, 0x01, 0x00, 0xF0, 0x3E, 0xFF, 0x1E };
    bme280_calib_t got;
    bme280_parse_calib(&sim.regs[BME280_REG_CALIB00], c2, &got);
    TEST_ASSERT_EQUAL_INT16(-242, got.H4);
    TEST_ASSERT_EQUAL_INT16(-13, got.H5);
}

/* --- R4: init + forced read through the registers returns what the chip sees --- */

void test_R4_init_configures_the_chip(void)
{
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_init(&dev));
    TEST_ASSERT_EQUAL_HEX8(0x01, sim.regs[BME280_REG_CTRL_HUM]);
}

void test_R4_forced_read_returns_what_the_chip_sees(void)
{
    const double cases[][3] = {
        { -10.0, 20.0, 95000.0 }, { 0.0, 50.0, 101325.0 }, { 23.45, 41.2, 100800.0 },
        { 35.0, 80.0, 102500.0 }, { 60.0, 10.0, 90000.0 },
    };
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_init(&dev));

    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        bme280_sim_set_env(&sim, cases[i][0], cases[i][1], cases[i][2]);
        bme280_data_t d;
        TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_read_forced(&dev, &d));
        TEST_ASSERT_DOUBLE_WITHIN(0.02, cases[i][0], d.temp_centi_c / 100.0);
        TEST_ASSERT_DOUBLE_WITHIN(0.1,  cases[i][1], d.hum_q22_10 / 1024.0);
        TEST_ASSERT_DOUBLE_WITHIN(3.0,  cases[i][2], d.press_q24_8 / 256.0);
    }
}

void test_R4_read_only_registers_ignore_writes(void)
{
    TEST_ASSERT_EQUAL_INT(0, bme280_sim_write(&sim, BME280_REG_ID, 0x00));
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_init(&dev));
}

/* --- R5: errors are reported, not hidden --- */

void test_R5_missing_chip_is_a_bus_error(void)
{
    sim.absent = true;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_init(&dev));
}

void test_R5_wrong_chip_id_is_rejected(void)
{
    sim.regs[BME280_REG_ID] = 0x58; /* BMP280, no humidity */
    TEST_ASSERT_EQUAL_INT(BME280_E_ID, bme280_init(&dev));
}

void test_R5_failed_reset_write_fails_init(void)
{
    sim.fail_reg = BME280_REG_RESET;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_init(&dev));
}

void test_R5_failed_config_write_fails_init(void)
{
    sim.fail_reg = BME280_REG_CTRL_HUM;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_init(&dev));
    setUp();
    sim.fail_reg = BME280_REG_CONFIG;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_init(&dev));
}

void test_R5_failed_calibration_read_fails_init(void)
{
    /* the calibration is in two blocks, a failure in either one must fail init */
    sim.fail_reg = BME280_REG_CALIB00;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_init(&dev));
    setUp();
    sim.fail_reg = BME280_REG_CALIB26;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_init(&dev));
}

void test_R5_failed_status_read_fails_init(void)
{
    sim.fail_reg = BME280_REG_STATUS;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_init(&dev));
}

void test_R5_failed_data_read_is_reported(void)
{
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_init(&dev));
    sim.fail_reg = BME280_REG_DATA;
    bme280_data_t d;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_read_forced(&dev, &d));
}

void test_R5_bus_error_is_reported_and_driver_recovers(void)
{
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_init(&dev));
    bme280_data_t d;
    sim.fail_next = 1;
    TEST_ASSERT_EQUAL_INT(BME280_E_BUS, bme280_read_forced(&dev, &d));
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_read_forced(&dev, &d));
}

void test_R5_chip_stuck_in_measuring_times_out(void)
{
    TEST_ASSERT_EQUAL_INT(BME280_OK, bme280_init(&dev));
    sim.stuck_busy = true;
    bme280_data_t d;
    TEST_ASSERT_EQUAL_INT(BME280_E_TIMEOUT, bme280_read_forced(&dev, &d));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_R1_temperature_matches_datasheet_example);
    RUN_TEST(test_R1_pressure_matches_datasheet_example);
    RUN_TEST(test_R2_integer_matches_float_formulas);
    RUN_TEST(test_R2_humidity_is_clamped_to_0_and_100);
    RUN_TEST(test_R2_pressure_returns_0_instead_of_dividing_by_zero);
    RUN_TEST(test_R3_calibration_parsed_from_registers);
    RUN_TEST(test_R3_negative_H4_H5_are_sign_extended);
    RUN_TEST(test_R4_init_configures_the_chip);
    RUN_TEST(test_R4_forced_read_returns_what_the_chip_sees);
    RUN_TEST(test_R4_read_only_registers_ignore_writes);
    RUN_TEST(test_R5_missing_chip_is_a_bus_error);
    RUN_TEST(test_R5_wrong_chip_id_is_rejected);
    RUN_TEST(test_R5_failed_reset_write_fails_init);
    RUN_TEST(test_R5_failed_config_write_fails_init);
    RUN_TEST(test_R5_failed_calibration_read_fails_init);
    RUN_TEST(test_R5_failed_status_read_fails_init);
    RUN_TEST(test_R5_failed_data_read_is_reported);
    RUN_TEST(test_R5_bus_error_is_reported_and_driver_recovers);
    RUN_TEST(test_R5_chip_stuck_in_measuring_times_out);
    return UNITY_END();
}
