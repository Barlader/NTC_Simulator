/**
 * @file parameter.c
 * @brief Parameter type definitions and management implementation
 */

#include "parameter.h"
#include <zephyr/sys/util.h>

/**
 * @brief Parameter value storage table
 *
 * This table stores parameter values for all parameter types (0x00-0x22).
 * Array index directly corresponds to parameter type code (enum value).
 * Total 35 parameters: 0x00-0x22
 */
static struct parameter_info param_table[PARAM_TYPE_MAX] = {
	/* Temperature parameters (0x00-0x07) - indices 0-7 */
	[PARAM_TYPE_CH0_TEMP] = { 0 },
	[PARAM_TYPE_CH1_TEMP] = { 0 },
	[PARAM_TYPE_CH2_TEMP] = { 0 },
	[PARAM_TYPE_CH3_TEMP] = { 0 },
	[PARAM_TYPE_CH4_TEMP] = { 0 },
	[PARAM_TYPE_CH5_TEMP] = { 0 },
	[PARAM_TYPE_CH6_TEMP] = { 0 },
	[PARAM_TYPE_CH7_TEMP] = { 0 },
	/* Resistance parameters (0x08-0x0F) - indices 8-15 */
	[PARAM_TYPE_CH0_RES] = { 0 },
	[PARAM_TYPE_CH1_RES] = { 0 },
	[PARAM_TYPE_CH2_RES] = { 0 },
	[PARAM_TYPE_CH3_RES] = { 0 },
	[PARAM_TYPE_CH4_RES] = { 0 },
	[PARAM_TYPE_CH5_RES] = { 0 },
	[PARAM_TYPE_CH6_RES] = { 0 },
	[PARAM_TYPE_CH7_RES] = { 0 },
	/* Reference voltage parameters (0x10-0x17) - indices 16-23 */
	[PARAM_TYPE_CH0_REF_VOLT] = { 0 },
	[PARAM_TYPE_CH1_REF_VOLT] = { 0 },
	[PARAM_TYPE_CH2_REF_VOLT] = { 0 },
	[PARAM_TYPE_CH3_REF_VOLT] = { 0 },
	[PARAM_TYPE_CH4_REF_VOLT] = { 0 },
	[PARAM_TYPE_CH5_REF_VOLT] = { 0 },
	[PARAM_TYPE_CH6_REF_VOLT] = { 0 },
	[PARAM_TYPE_CH7_REF_VOLT] = { 0 },
	/* Backlight and system (0x18-0x19) - indices 24-25 */
	[PARAM_TYPE_BACKLIGHT] = { 0 },
	/* MCP4728 reference voltage: 2.048V = 2048mV */
	[PARAM_TYPE_SYS_REF_VOLT] = { 2048 },
	/* NTC table index parameters (0x1A-0x21) - indices 26-33 */
	[PARAM_TYPE_CH0_NTC_IDX] = { 0 },
	[PARAM_TYPE_CH1_NTC_IDX] = { 0 },
	[PARAM_TYPE_CH2_NTC_IDX] = { 0 },
	[PARAM_TYPE_CH3_NTC_IDX] = { 0 },
	[PARAM_TYPE_CH4_NTC_IDX] = { 0 },
	[PARAM_TYPE_CH5_NTC_IDX] = { 0 },
	[PARAM_TYPE_CH6_NTC_IDX] = { 0 },
	[PARAM_TYPE_CH7_NTC_IDX] = { 0 },
	/* Device information (0x22) - index 34 */
	/* SNCode default: 0x4E544304
	 * Encoding format (32-bit):
	 * - Bits 31-16 (0x4E54): "NT" in ASCII (device name prefix)
	 * - Bits 15-8 (0x43): "C" in ASCII (device name suffix)
	 * - Bits 7-0 (0x04): Channel count (4 channels)
	 * For 8-channel device, use 0x4E544308
	 * Example: 0x4E544304 = "NTC" + 4 channels
	 */
	[PARAM_TYPE_SN_CODE] = { 0x4E544304 },
};

/**
 * @brief Get parameter value by type code
 */
int32_t parameter_get_value(uint8_t code)
{
	if (code >= PARAM_TYPE_MAX) {
		return 0;
	}
	return param_table[code].value;
}

/**
 * @brief Set parameter value by type code
 */
int parameter_set_value(uint8_t code, int32_t value)
{
	if (code >= PARAM_TYPE_MAX) {
		return -1;
	}
	param_table[code].value = value;
	return 0;
}

/**
 * @brief Get array pointer to all parameter values
 *
 * This function returns a pointer to the internal parameter value array.
 * The array contains PARAM_TYPE_MAX elements, each element is int32_t.
 * Array index directly corresponds to parameter type code.
 *
 * @return Pointer to parameter value array (int32_t[PARAM_TYPE_MAX])
 */
int32_t *parameter_get_array(void)
{
	return (int32_t *)&param_table[0];
}

