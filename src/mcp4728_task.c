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
		printk("MCP4728: Channel %d NTC table data is NULL\r\n", channel);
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
		printk("MCP4728: Channel %d NTC table invalid magic: 0x%04X\r\n", channel, magic);
		return 0;
	}
	/* Read start_temp and step_sum as signed int16_t (little endian) */
	int16_t start_temp = (int16_t)sys_get_le16(&ntc_data[14]);
	int16_t step_sum = (int16_t)sys_get_le16(&ntc_data[16]);
	printk("MCP4728: Channel %d NTC table info: start_temp=%d°C, step_sum=%d\r\n",
	       channel, start_temp, step_sum);
	/* Convert temperature from 0.1°C to °C */
	int16_t temp_c = (int16_t)(temp / 10);
	/* Calculate index in resistance array */
	int16_t index = temp_c - start_temp;
	if (index < 0 || index >= step_sum) {
		printk("MCP4728: Channel %d temp out of range: temp=%d (0.1°C unit, %d.%d°C), start_temp=%d°C, step_sum=%d, index=%d\r\n",
		       channel, temp, temp_c, (temp < 0 ? (10 - (temp % 10)) % 10 : (temp % 10)), 
		       start_temp, step_sum, index);
		return 0;
	}
	/* Read resistance value (offset: 2 + 12 + 2 + 2 = 18 bytes) */
	uint32_t resistance = sys_get_le32(&ntc_data[18 + (index * 4)]);
	int16_t temp_decimal = (temp < 0) ? ((10 - (temp % 10)) % 10) : (temp % 10);
	printk("MCP4728: Channel %d NTC lookup: temp=%d (0.1°C unit, %d.%d°C), index=%d, resistance=%u Ω\r\n",
	       channel, temp, temp_c, temp_decimal, index, resistance);
	return resistance;
}

/**
 * @brief Select DAC reference voltage type based on output voltage for highest precision
 *
 * This function selects the reference voltage type that provides the highest precision
 * for the given output voltage. The selection is based on:
 * - MCP4728_VREF_2048: LSB = 0.5mV, max output = 2048mV (highest precision for low voltages)
 * - MCP4728_VREF_4096: LSB = 1mV, max output = 4096mV (good precision for medium voltages)
 * - MCP4728_VREF_5000: LSB ≈ 1.22mV, max output = 5000mV (for high voltages)
 *
 * @param vout_mv Output voltage in mV
 * @return MCP4728 reference voltage type that provides highest precision
 */
static enum mcp4728_vref_type select_dac_vref_type(int64_t vout_mv)
{
	/* Select reference voltage type that can accommodate vout_mv with highest precision */
	if (vout_mv <= 2048) {
		/* Use 2.048V reference for highest precision (LSB = 0.5mV) */
		return MCP4728_VREF_2048;
	} else if (vout_mv <= 4096) {
		/* Use 4.096V reference for good precision (LSB = 1mV) */
		return MCP4728_VREF_4096;
	} else {
		/* Use 5V reference for voltages above 4.096V (LSB ≈ 1.22mV) */
		return MCP4728_VREF_5000;
	}
}

/**
 * @brief Calculate DAC value based on output voltage and DAC reference voltage type
 *
 * @param vout_mv Output voltage in mV
 * @param vref_type DAC reference voltage type
 * @return 12-bit DAC value (0-0x0FFF)
 */
static uint16_t calculate_dac_value_from_vref(int64_t vout_mv, enum mcp4728_vref_type vref_type)
{
	int64_t dac_value;
	int32_t vref_mv;

	/* Get reference voltage in mV based on type */
	switch (vref_type) {
	case MCP4728_VREF_2048:
		vref_mv = 2048;  /* 2.048V */
		break;
	case MCP4728_VREF_4096:
		vref_mv = 4096;  /* 4.096V */
		break;
	case MCP4728_VREF_5000:
		vref_mv = 5000;  /* 5V */
		break;
	default:
		vref_mv = 5000;  /* Default to 5V */
		break;
	}

	/* Convert to DAC value: DAC_value = (Vout / Vref_dac) * 4096 */
	dac_value = (vout_mv * 4096LL) / (int64_t)vref_mv;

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
 * This function:
 * 1. Calculates output voltage and selects optimal VREF/Gain for each channel
 * 2. Configures all channels' VREF and Gain using write_vref_all and write_gain_all
 * 3. Calculates DAC values for all channels using the configured reference voltage
 * 4. Writes all DAC values using fast_write_all
 *
 * @param channel_mask Bitmask indicating which channels to update
 */
static void update_dac_from_params(uint8_t channel_mask)
{
	uint16_t dac_values[4] = {0, 0, 0, 0};
	uint8_t vref_bits[4] = {0, 0, 0, 0};  /* 0=VDD, 1=Internal 2.048V */
	uint8_t gain_bits[4] = {0, 0, 0, 0};  /* 0=x1, 1=x2 */
	int32_t vref_mv[4] = {5000, 5000, 5000, 5000};  /* Actual reference voltage in mV */
	bool channel_valid[4] = {false, false, false, false};

	/* Step 1: Calculate output voltage and select VREF/Gain for each channel */
	for (uint8_t ch = 0; ch < 4; ch++) {
		if (channel_mask & (1U << ch)) {
			/* Get channel parameters */			
			int32_t temp = parameter_get_value((enum parameter_type)(PARAM_TYPE_CH0_TEMP + ch));
			int32_t ref_volt = parameter_get_value((enum parameter_type)(PARAM_TYPE_CH0_REF_VOLT + ch));
			int32_t r_up = parameter_get_value((enum parameter_type)(PARAM_TYPE_CH0_RES + ch));
			int32_t ntc_idx = parameter_get_value((enum parameter_type)(PARAM_TYPE_CH0_NTC_IDX + ch));

			/* Print all parameters for debugging */
			printk("MCP4728: Channel %d params: temp=%d (0.1°C), ref_volt=%d mV, r_up=%d Ω, ntc_idx=%d\r\n",
			       ch, temp, ref_volt, r_up, ntc_idx);

			/* Validate parameters */
			if (ref_volt <= 0 || r_up <= 0) {
				printk("MCP4728: Channel %d invalid params: ref_volt=%d, r_up=%d\r\n",
				       ch, ref_volt, r_up);
				printk("MCP4728: Channel %d: Please set ref_volt and r_up parameters via UART\r\n", ch);
				continue;
			}
			if (ntc_idx < 0 || ntc_idx > 9) {
				printk("MCP4728: Channel %d invalid ntc_idx: %d (must be 0-9)\r\n", ch, ntc_idx);
				printk("MCP4728: Channel %d: Please set ntc_idx parameter via UART\r\n", ch);
				continue;
			}

			/* Check if NTC table is loaded */
			if (!ntc_table_is_loaded(ch)) {
				printk("MCP4728: Channel %d NTC table not loaded (ntc_idx=%d)\r\n", ch, ntc_idx);
				printk("MCP4728: Channel %d: Attempting to load NTC table %d...\r\n", ch, ntc_idx);
				int load_ret = ntc_table_load_for_channel(ch);
				if (load_ret != 0) {
					printk("MCP4728: Channel %d failed to load NTC table %d, ret=%d\r\n",
					       ch, ntc_idx, load_ret);
					printk("MCP4728: Channel %d: Please upload NTC table %d via UART file transfer\r\n",
					       ch, ntc_idx);
					continue;
				}
				printk("MCP4728: Channel %d NTC table %d loaded successfully\r\n", ch, ntc_idx);
			}

			/* Get NTC resistance from table */
			uint32_t r_ntc = get_ntc_resistance(ch, temp);
			if (r_ntc == 0) {
				printk("MCP4728: Channel %d NTC resistance lookup failed (temp=%d, 0.1°C unit)\r\n",
				       ch, temp);
				printk("MCP4728: Channel %d: Check if temp is within NTC table range\r\n", ch);
				continue;
			}

			/* Calculate output voltage using voltage divider formula */
			int64_t vout_mv = ((int64_t)ref_volt * (int64_t)r_ntc) / ((int64_t)r_up + (int64_t)r_ntc);

			/* Select DAC reference voltage type based on output voltage for highest precision */
			enum mcp4728_vref_type vref_type = select_dac_vref_type(vout_mv);

			/* Configure VREF and Gain bits based on vref_type */
			/* Note: According to datasheet, VREF bit: 0=VDD, 1=Internal 2.048V */
			switch (vref_type) {
			case MCP4728_VREF_2048:
				vref_bits[ch] = 1;  /* Internal 2.048V */
				gain_bits[ch] = 0;  /* x1 gain */
				vref_mv[ch] = 2048;
				break;
			case MCP4728_VREF_4096:
				vref_bits[ch] = 1;  /* Internal 2.048V */
				gain_bits[ch] = 1;  /* x2 gain */
				vref_mv[ch] = 4096;
				break;
			case MCP4728_VREF_5000:
				vref_bits[ch] = 0;  /* VDD */
				gain_bits[ch] = 0;  /* x1 gain */
				vref_mv[ch] = 5000;
				break;
			default:
				vref_bits[ch] = 0;
				gain_bits[ch] = 0;
				vref_mv[ch] = 5000;
				break;
			}

			/* Calculate DAC value based on selected reference voltage type */
			dac_values[ch] = calculate_dac_value_from_vref(vout_mv, vref_type);
			channel_valid[ch] = true;

			printk("MCP4728: Channel %d: Vout=%lld mV, VREF=%d, Gain=%d, Vref_mv=%d, DAC=%u (0x%04X)\r\n",
			       ch, vout_mv, vref_bits[ch], gain_bits[ch], vref_mv[ch], dac_values[ch], dac_values[ch]);
		}
	}

	/* Step 2: Configure all channels' VREF and Gain */
	int ret = mcp4728_write_vref_all(vref_bits[0], vref_bits[1], vref_bits[2], vref_bits[3]);
	if (ret != 0) {
		printk("MCP4728: Write VREF all failed: %d\r\n", ret);
		return;
	}
	k_sleep(K_MSEC(1));
	ret = mcp4728_write_gain_all(gain_bits[0], gain_bits[1], gain_bits[2], gain_bits[3]);
	if (ret != 0) {
		printk("MCP4728: Write Gain all failed: %d\r\n", ret);
		return;
	}
	k_sleep(K_MSEC(1));
	/* Step 3: Write all DAC values using fast_write_all */
	/* Note: fast_write_all uses the VREF and Gain settings configured above */
	ret = mcp4728_fast_write_all(dac_values[0], dac_values[1], dac_values[2], dac_values[3]);
	if (ret != 0) {
		printk("MCP4728: Fast write all failed: %d\r\n", ret);
	} else {
		printk("MCP4728: Updated all channels: va=0x%04X, vb=0x%04X, vc=0x%04X, vd=0x%04X\r\n",
		       dac_values[0], dac_values[1], dac_values[2], dac_values[3]);
	}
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
			/* Use VDD (5V) reference for channel updates */
			ret = mcp4728_write_channel(msg.data.channel.channel,
						    msg.data.channel.value,
						    MCP4728_VREF_5000);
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


