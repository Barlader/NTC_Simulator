#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>
#include <zephyr/drivers/clock_control.h>
#include <math.h>
#include <stdlib.h>

#include <zephyr/dt-bindings/input/input-event-codes.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>

#include <zephyr/devicetree.h>
#include "key.h"
#include "encoder.h"
#include "input.h"
#include "tmr_cnt.h"
#include "mcp4728.h"

static const struct device *clk = DEVICE_DT_GET(DT_NODELABEL(rcc));
static const struct device *i2c_dev = DEVICE_DT_GET(DT_ALIAS(my_i2c_bus));

/*
 * SPDX-License-Identifier: Apache-2.0
 */

 #include <hal_ch32fun.h>
 #include <zephyr/kernel.h>
 #include <zephyr/sys/util.h>
 
 void sys_arch_reboot(int type)
 {
	 ARG_UNUSED(type);
 
	 NVIC_SystemReset();
 
	 while (1) {
	 }
 }
 
 
 
static const char *key_event_str(enum key_event_type event)
{
	switch (event) {
	case KEY_EVENT_PRESS_DOWN:
		return "press_down";
	case KEY_EVENT_PRESS_UP:
		return "press_up";
	case KEY_EVENT_PRESS_REPEAT:
		return "press_repeat";
	case KEY_EVENT_SINGLE_CLICK:
		return "single_click";
	case KEY_EVENT_DOUBLE_CLICK:
		return "double_click";
	case KEY_EVENT_LONG_START:
		return "long_start";
	case KEY_EVENT_LONG_HOLD:
		return "long_hold";
	default:
		return "unknown";
	}
}

int main(void)
{
	if (!device_is_ready(clk)) {
		printk("Clock device not ready\r\n");
		return -1;
	}

	if (!device_is_ready(i2c_dev)) {
		printk("I2C device not ready\r\n");
		return -1;
	}

	#if TIMER_CNT_ENABLED
	if (tmr_cnt_init() != 0) {
		printk("Timer counter init failed\r\n");
		return -1;
	}
	#endif

	// key_init();
	// encoder_init();
	// encoder_start(50);  /* Start periodic encoder reading with 50ms period */

	// k_sleep(K_MSEC(5000));
	
	mcp4728_init();
	mcp4728_software_reset();
	k_sleep(K_MSEC(100));
	mcp4728_fast_write_all(0, 0, 0, 0);
	k_sleep(K_MSEC(100));
	// sys_arch_reboot(0);
	uint32_t live_count = 0;
	
	while (1) {
		/* Generate synchronous gradient (triangle) on all channels */
		// for (uint16_t v = 0; v <= MCP4728_DAC_MAX_VALUE; v += 16) {
		// 	uint16_t va = v;
		// 	uint16_t vb = v;
		// 	uint16_t vc = v;
		// 	uint16_t vd = v;

		// 	// mcp4728_write_channel(MCP4728_CHANNEL_B, va, 0);
		// 	mcp4728_fast_write_all(va, vb, vc, vd);
		// 	k_sleep(K_MSEC(100));
		// 	// mcp4728_update_output();
		// 	k_sleep(K_MSEC(10));
		// }

		// for (int v = MCP4728_DAC_MAX_VALUE; v >= 0; v -= 16) {
		// 	uint16_t va = (uint16_t)v;
		// 	uint16_t vb = (uint16_t)v;
		// 	uint16_t vc = (uint16_t)v;
		// 	uint16_t vd = (uint16_t)v;

		// 	// mcp4728_write_channel(MCP4728_CHANNEL_B, va, 0);
		// 	mcp4728_fast_write_all(va, vb, vc, vd);
		// 	k_sleep(K_MSEC(100));
		// 	// mcp4728_update_output();
		// 	k_sleep(K_MSEC(10));
		// }
		k_sleep(K_MSEC(1000));
		printk("Live %d\r\n", live_count++);
	}

	#if INPUT_ENABLED
	while (1) {
		struct input_message msg;

		if (k_msgq_get(input_msgq(), &msg, K_FOREVER) == 0) {
			switch (msg.type) {
			case INPUT_TYPE_KEY:
				printk("key=%u event=%s repeat=%u\r\n",
				       (unsigned)msg.data.key.code,
				       key_event_str(msg.data.key.event),
				       (unsigned)msg.data.key.repeat);
				break;
			case INPUT_TYPE_ENCODER:
				printk("encoder: %d.%06d degrees\r\n",
				       msg.data.encoder.angle.val1,
				       msg.data.encoder.angle.val2);
				break;
			default:
				break;
			}
		}
	}
	#endif
	return 0;
}
