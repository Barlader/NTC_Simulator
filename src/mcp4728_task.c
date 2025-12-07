/**
 * @file mcp4728_task.c
 * @brief MCP4728 control task implementation using ZBus
 */

#include "mcp4728_task.h"
#include "mcp4728_zbus.h"
#include "mcp4728.h"
#include "parameter.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/zbus/zbus.h>

/* Task stack and thread */
#define MCP4728_TASK_STACK_SIZE 1024
#define MCP4728_TASK_PRIORITY K_PRIO_PREEMPT(5)

K_THREAD_STACK_DEFINE(mcp4728_task_stack, MCP4728_TASK_STACK_SIZE);
static struct k_thread mcp4728_task_thread;

/* ZBus message subscriber */
ZBUS_MSG_SUBSCRIBER_DEFINE(mcp4728_sub);

/**
 * @brief Calculate DAC value from temperature and reference voltage
 *
 * @param temp Temperature value (in fixed point format)
 * @param ref_volt Reference voltage (in fixed point format)
 * @return 12-bit DAC value (0-0x0FFF)
 */
static uint16_t calculate_dac_value(int32_t temp, int32_t ref_volt)
{
	/* TODO: Implement actual calculation based on NTC table and formula */
	/* For now, return a simple mapping */
	/* This should be replaced with actual NTC-to-voltage conversion */
	return 0;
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
			/* Get temperature and reference voltage for this channel */
			enum parameter_type temp_type = (enum parameter_type)(PARAM_TYPE_CH0_TEMP + ch);
			enum parameter_type ref_type = (enum parameter_type)(PARAM_TYPE_CH0_REF_VOLT + ch);
			int32_t temp = parameter_get_value(temp_type);
			int32_t ref_volt = parameter_get_value(ref_type);
			values[ch] = calculate_dac_value(temp, ref_volt);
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

