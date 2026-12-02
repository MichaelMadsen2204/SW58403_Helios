/*
 * test_cfg_product.c — produktparametrene i Configuration Layer (#27).
 *
 * cfg_product.h er kun data. Testen gør to ting: den oversætter headeren på host, så dens
 * _Static_assert'er faktisk evalueres i CI, og den låser værdierne fast mod Helios 1.0 og PRD'en,
 * så en utilsigtet ændring fejler her og ikke først på bænken.
 */
#include "unity.h"
#include "cfg/cfg_product.h"

#include <string.h>

void setUp(void)    {}
void tearDown(void) {}

/* FR-200 og 1.0 screen_Action.c:483: maxInp = 11 med DAC-modul. */
void test_CfgProduct_InputCountIsEleven(void)
{
    TEST_ASSERT_EQUAL_UINT8(11u, CFG_PRODUCT_INPUT_COUNT);
}

/* 1.0 IR_control.c:147 og :191: input 6 kræver phono-modul. */
void test_CfgProduct_PhonoInputIsSix(void)
{
    TEST_ASSERT_EQUAL_UINT8(6u, CFG_PRODUCT_INPUT_PHONO);
}

/* 1.0 Dac_Control.c:139 og :916: 7 = USB, 8–11 = S/PDIF. */
void test_CfgProduct_FirstDigitalInputIsUsbSeven(void)
{
    TEST_ASSERT_EQUAL_UINT8(7u, CFG_PRODUCT_FIRST_DIGITAL_INP);
}

/* 1.0 Dac_Control.c:357: DSD findes kun på USB-inputtet. */
void test_CfgProduct_DsdInputIsUsbSeven(void)
{
    TEST_ASSERT_EQUAL_UINT8(7u, CFG_PRODUCT_INPUT_DSD);
}

/* FR-1202's boot-linje bruger produktnavnet. */
void test_CfgProduct_NameIsHelios(void)
{
    TEST_ASSERT_EQUAL_STRING("Helios", CFG_PRODUCT_NAME);
}

/* 1.0 createSN: "SN: 584" + fire cifre. 584 er Helios' produktnummer. */
void test_CfgProduct_SnPrefixIs584(void)
{
    TEST_ASSERT_EQUAL_STRING("584", CFG_PRODUCT_SN_PREFIX);
    TEST_ASSERT_EQUAL_size_t(3u, strlen(CFG_PRODUCT_SN_PREFIX));
}

/* 1.0 voltageSetting.h:7-11 (VoltageLow = 0, VoltageHigh = 1), og en tom EEPROM-celle er 0xFF. */
void test_CfgProduct_VoltageValuesAreLegacy(void)
{
    TEST_ASSERT_EQUAL_UINT8(0u, CFG_PRODUCT_VOLTAGE_LOW);
    TEST_ASSERT_EQUAL_UINT8(1u, CFG_PRODUCT_VOLTAGE_HIGH);
    TEST_ASSERT_EQUAL_UINT8(0xFFu, CFG_PRODUCT_VOLTAGE_UNPROGRAMMED);
}

/* FR-204, 1.0 MB_IOexp_U26_Control.c:477: −6 dB på input 4 og 5 (D333: 3 og 4). */
void test_CfgProduct_Minus6dbInputsAreFourAndFive(void)
{
    TEST_ASSERT_EQUAL_UINT8(4u, CFG_PRODUCT_MINUS6DB_INP_A);
    TEST_ASSERT_EQUAL_UINT8(5u, CFG_PRODUCT_MINUS6DB_INP_B);
}

/* FR-355, 1.0 ScreenAV_Setup.h:7-16: AV på input 3 og/eller 4 (D333: 2 og 3). */
void test_CfgProduct_AvInputsAreThreeAndFour(void)
{
    TEST_ASSERT_EQUAL_UINT8(3u, CFG_PRODUCT_AV_INP_FIRST);
    TEST_ASSERT_EQUAL_UINT8(4u, CFG_PRODUCT_AV_INP_LAST);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_CfgProduct_VoltageValuesAreLegacy);
    RUN_TEST(test_CfgProduct_Minus6dbInputsAreFourAndFive);
    RUN_TEST(test_CfgProduct_AvInputsAreThreeAndFour);
    RUN_TEST(test_CfgProduct_InputCountIsEleven);
    RUN_TEST(test_CfgProduct_PhonoInputIsSix);
    RUN_TEST(test_CfgProduct_FirstDigitalInputIsUsbSeven);
    RUN_TEST(test_CfgProduct_DsdInputIsUsbSeven);
    RUN_TEST(test_CfgProduct_NameIsHelios);
    RUN_TEST(test_CfgProduct_SnPrefixIs584);
    return UNITY_END();
}
