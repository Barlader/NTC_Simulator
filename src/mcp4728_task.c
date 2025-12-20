/**
 * @file mcp4728_task.c
 * @brief MCP4728 control task implementation using ZBus
 */

#include "mcp4728_task.h"
#include "mcp4728_zbus.h"
#include "mcp4728.h"
#include "parameter.h"
#include "ntc_table_manager.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/zbus/zbus.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/byteorder.h>

/* Task stack and thread */
#define MCP4728_TASK_STACK_SIZE 1024
#define MCP4728_TASK_PRIORITY K_PRIO_PREEMPT(5)

K_THREAD_STACK_DEFINE(mcp4728_task_stack, MCP4728_TASK_STACK_SIZE);
static struct k_thread mcp4728_task_thread;

/* ZBus message subscriber */
ZBUS_MSG_SUBSCRIBER_DEFINE(mcp4728_sub);

/**
 * @brief Get resistance value from NTC table by temperature
 *
 * @param channel Channel number (0-3)
 * @param temp Temperature value (0.1°C unit, e.g., 250 = 25.0°C)
 * @return Resistance value in ohms, or 0 if not found
 */
static uint32_t get_ntc_resistance(uint8_t channel, int32_t temp)
{
	const uint8_t *ntc_data = ntc_table_get_data(channel);
	if (ntc_data == NULL) {
		return 0;
	}
	/* Parse NTC table structure:
	 * - magic_code: 0xAA55 (2 bytes, uint16_t)
	 * - name[12]: 12 bytes
	 * - start_temp: int16_t (2 bytes, °C unit)
	 * - step_sum: int16_t (2 bytes, number of entries)
	 * - resistance[]: uint32_t array (4 bytes per value, unit: Ohm)
	 */
	uint16_t magic = sys_get_le16(&ntc_data[0]);
	if (magic != 0xAA55) {
		return 0;
	}
	/* Read start_temp and step_sum as signed int16_t (little endian) */
	int16_t start_temp = (int16_t)sys_get_le16(&ntc_data[14]);
	int16_t step_sum = (int16_t)sys_get_le16(&ntc_data[16]);
	/* Convert temperature from 0.1°C to °C */
	int16_t temp_c = (int16_t)(temp / 10);
	/* Calculate index in resistance array */
	int16_t index = temp_c - start_temp;
	if (index < 0 || index >= step_sum) {
		return 0;
	}
	/* Read resistance value (offset: 2 + 12 + 2 + 2 = 18 bytes) */
	uint32_t resistance = sys_get_le32(&ntc_data[18 + (index * 4)]);
	return resistance;
}

/**
 * @brief Calculate DAC value from channel parameters
 *
 * This function calculates the DAC output value based on:
 * - Reference voltage (channel reference voltage)
 * - Upper resistor (pull-up resistor)
 * - NTC resistance (from NTC table based on temperature)
 * - System reference voltage (DAC reference)
 *
 * Formula: Vout = Vref * R_ntc / (R_up + R_ntc)
 *          DAC_value = (Vout / Vref_dac) * 4095
 *
 * @param channel Channel number (0-3)
 * @return 12-bit DAC value (0-0x0FFF)
 */
static uint16_t calculate_dac_value(uint8_t channel)
{
	/* Get channel parameters */
	enum parameter_type temp_type = (enum parameter_type)(PARAM_TYPE_CH0_TEMP + channel);
	enum parameter_type ref_volt_type = (enum parameter_type)(PARAM_TYPE_CH0_REF_VOLT + channel);
	enum parameter_type res_type = (enum parameter_type)(PARAM_TYPE_CH0_RES + channel);
	enum parameter_type ntc_idx_type = (enum parameter_type)(PARAM_TYPE_CH0_NTC_IDX + channel);
	int32_t temp = parameter_get_value(temp_type);
	int32_t ref_volt = parameter_get_value(ref_volt_type);
	int32_t r_up = parameter_get_value(res_type);
	int32_t ntc_idx = parameter_get_value(ntc_idx_type);
	/* Get system reference voltage for DAC */
	int32_t sys_ref_volt = parameter_get_value(PARAM_TYPE_SYS_REF_VOLT);
	/* Validate parameters */
	if (ref_volt <= 0 || r_up <= 0 || sys_ref_volt <= 0) {
		return 0;
	}
	if (ntc_idx < 0 || ntc_idx > 9) {
		return 0;
	}
	/* Get NTC resistance from table */
	uint32_t r_ntc = get_ntc_resistance(channel, temp);
	if (r_ntc == 0) {
		return 0;
	}
	/* Calculate output voltage using voltage divider formula:
	 * Vout = Vref * R_ntc / (R_up + R_ntc)
	 * All values are in fixed point format to avoid floating point
	 * ref_volt: mV, r_up: Ω, r_ntc: Ω
	 * Vout = (ref_volt * r_ntc) / (r_up + r_ntc)  [mV]
	 */
	int64_t vout_mv = ((int64_t)ref_volt * (int64_t)r_ntc) / ((int64_t)r_up + (int64_t)r_ntc);
	/* Convert to DAC value:
	 * DAC_value = (Vout / Vref_dac) * 4095
	 * Vout and Vref_dac are in mV, so:
	 * DAC_value = (vout_mv * 4095) / sys_ref_volt
	 */
	int64_t dac_value = (vout_mv * 4095LL) / (int64_t)sys_ref_volt;
	/* Clamp to valid range */
	if (dac_value < 0) {
		dac_value = 0;
	} else if (dac_value > 4095) {
		dac_value = 4095;
	}
	return (uint16_t)dac_value;
}

/**
 * @brief Update DAC from parameter values
 *
 * @param channel_mask Bitmask indicating which channels to update
 */
static void update_dac_from_params(uint8_t channel_mask)
{
	uint16_t values[4] = {0, 0, 0, 0};
	for (uint8_t ch = 0; ch < 4; ch++) {
		if (channel_mask & (1U << ch)) {
			values[ch] = calculate_dac_value(ch);
		}
	}
	mcp4728_fast_write_all(values[0], values[1], values[2], values[3]);
}

/**
 * @brief MCP4728 control task main loop
 */
static void mcp4728_task_handler(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
	const struct zbus_channel *chan;
	struct mcp4728_update_msg msg;
	int ret;
	printk("MCP4728 task started\r\n");
	while (1) {
		ret = zbus_sub_wait_msg(&mcp4728_sub, &chan, &msg, K_FOREVER);
		if (ret != 0) {
			printk("MCP4728: zbus_sub_wait_msg failed: %d\r\n", ret);
			continue;
		}
		
		if (chan != &mcp4728_update_chan) {
			continue;
		}
		switch (msg.type) {
		case MCP4728_UPDATE_CHANNEL:
			ret = mcp4728_write_channel(msg.data.channel.channel,
						    msg.data.channel.value, 0);
			if (ret != 0) {
				printk("MCP4728: Write channel %d failed: %d\r\n",
				       msg.data.channel.channel, ret);
			}
			break;
		case MCP4728_UPDATE_ALL:
			ret = mcp4728_fast_write_all(msg.data.all.va,
						     msg.data.all.vb,
						     msg.data.all.vc,
						     msg.data.all.vd);
			if (ret != 0) {
				printk("MCP4728: Write all channels failed: %d\r\n", ret);
			} else {
				printk("MCP4728: Write all channels: va=0x%04X, vb=0x%04X, vc=0x%04X, vd=0x%04X\r\n", msg.data.all.va, msg.data.all.vb, msg.data.all.vc, msg.data.all.vd);
			}
			break;
		case MCP4728_UPDATE_FROM_PARAM:
			update_dac_from_params(msg.data.channel_mask);
			break;
		default:
			printk("MCP4728: Unknown update type: %d\r\n", msg.type);
			break;
		}
	}
}

/**
 * @brief Initialize and start MCP4728 control task
 */
int mcp4728_task_init(void)
{
	mcp4728_init();
	mcp4728_software_reset();
	k_sleep(K_MSEC(100));
	mcp4728_fast_write_all(0, 0, 0, 0);
	k_sleep(K_MSEC(100));
		
	k_thread_create(&mcp4728_task_thread,
			mcp4728_task_stack,
			K_THREAD_STACK_SIZEOF(mcp4728_task_stack),
			mcp4728_task_handler,
			NULL, NULL, NULL,
			MCP4728_TASK_PRIORITY,
			0, K_NO_WAIT);
	k_thread_name_set(&mcp4728_task_thread, "mcp4728_task");
	printk("MCP4728 task initialized\r\n");
	return 0;
}

