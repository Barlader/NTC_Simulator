/**
 * @file parameter.h
 * @brief Parameter type definitions and management
 */

#ifndef _PARAMETER_H_
#define _PARAMETER_H_

#include <stdint.h>

/**
 * @brief Parameter type enumeration
 */
enum parameter_type {
	/* Temperature parameters (0x00-0x07) */
	PARAM_TYPE_CH0_TEMP = 0x00,
	PARAM_TYPE_CH1_TEMP = 0x01,
	PARAM_TYPE_CH2_TEMP = 0x02,
	PARAM_TYPE_CH3_TEMP = 0x03,
	PARAM_TYPE_CH4_TEMP = 0x04,
	PARAM_TYPE_CH5_TEMP = 0x05,
	PARAM_TYPE_CH6_TEMP = 0x06,
	PARAM_TYPE_CH7_TEMP = 0x07,
	/* Resistance parameters (0x08-0x0F) */
	PARAM_TYPE_CH0_RES = 0x08,
	PARAM_TYPE_CH1_RES = 0x09,
	PARAM_TYPE_CH2_RES = 0x0A,
	PARAM_TYPE_CH3_RES = 0x0B,
	PARAM_TYPE_CH4_RES = 0x0C,
	PARAM_TYPE_CH5_RES = 0x0D,
	PARAM_TYPE_CH6_RES = 0x0E,
	PARAM_TYPE_CH7_RES = 0x0F,
	/* Reference voltage parameters (0x10-0x17) */
	PARAM_TYPE_CH0_REF_VOLT = 0x10,
	PARAM_TYPE_CH1_REF_VOLT = 0x11,
	PARAM_TYPE_CH2_REF_VOLT = 0x12,
	PARAM_TYPE_CH3_REF_VOLT = 0x13,
	PARAM_TYPE_CH4_REF_VOLT = 0x14,
	PARAM_TYPE_CH5_REF_VOLT = 0x15,
	PARAM_TYPE_CH6_REF_VOLT = 0x16,
	PARAM_TYPE_CH7_REF_VOLT = 0x17,
	/* Backlight and system */
	PARAM_TYPE_BACKLIGHT = 0x18,
	PARAM_TYPE_SYS_REF_VOLT = 0x19,
	/* NTC table index parameters (0x1A-0x21) */
	PARAM_TYPE_CH0_NTC_IDX = 0x1A,
	PARAM_TYPE_CH1_NTC_IDX = 0x1B,
	PARAM_TYPE_CH2_NTC_IDX = 0x1C,
	PARAM_TYPE_CH3_NTC_IDX = 0x1D,
	PARAM_TYPE_CH4_NTC_IDX = 0x1E,
	PARAM_TYPE_CH5_NTC_IDX = 0x1F,
	PARAM_TYPE_CH6_NTC_IDX = 0x20,
	PARAM_TYPE_CH7_NTC_IDX = 0x21,
	/* Device information */
	PARAM_TYPE_SN_CODE = 0x22,
	PARAM_TYPE_MAX
};

/**
 * @brief Parameter information structure
 */
struct parameter_info {
	int32_t value;		/* Parameter value */
};

/**
 * @brief Get parameter value by type code
 *
 * @param code Parameter type code (0x00-0x22)
 * @return Parameter value, 0 if not found
 */
int32_t parameter_get_value(uint8_t code);

/**
 * @brief Set parameter value by type code
 *
 * @param code Parameter type code (0x00-0x22)
 * @param value Parameter value to set
 * @return 0 on success, -1 on error
 */
int parameter_set_value(uint8_t code, int32_t value);

/**
 * @brief Get array pointer to all parameter values
 *
 * @return Pointer to parameter value array (int32_t[PARAM_TYPE_MAX])
 */
int32_t *parameter_get_array(void);

#endif /* _PARAMETER_H_ */

