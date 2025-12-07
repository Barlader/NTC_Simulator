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
#include <zephyr/drivers/spi.h>

#include <zephyr/devicetree.h>
#include "key.h"
#include "encoder.h"
#include "input.h"
#include "tmr_cnt.h"
#include "mcp4728.h"
#include "storage_test.h"
#include "mcp4728_test.h"
#include "st7735s.h"
#include "uart_protocol.h"
#include "mcp4728_task.h"
#include "statemachine_task.h"
#include "ntc_storage.h"
#include "parameter.h"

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

	key_init();
	encoder_init();
	encoder_start(50);  /* Start periodic encoder reading with 50ms period */


	/* Initialize UART protocol module */
	lcd_init();
	
	int ret = uart_protocol_init(NULL);
	if (ret != 0) {
		printk("UART protocol init failed, error code: %d\r\n", ret);
		return -1;
	}
	lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(255, 0, 0));	
	printk("UART protocol initialized successfully\r\n");

	/* Initialize state machine task */
	if (statemachine_task_init() != 0) {
		printk("StateMachine task init failed\r\n");
		return -1;
	}

	storage_init();
	/* Read parameter settings from storage */
	size_t actual_length = 0;
	int ret_storage = storage_file_read(STORAGE_FILE_ID_PARAMETER_SETTING, 
					    (uint8_t *)parameter_get_array(), 
					    PARAM_TYPE_MAX * sizeof(int32_t), 
					    &actual_length);
	if (ret_storage == 0 && actual_length > 0) {
		/* Load parameters from storage */
		printk("Parameters loaded from storage: %u bytes\r\n", (unsigned int)actual_length);
	}
	
	/* Initialize MCP4728 control task */
	if (mcp4728_task_init() != 0) {
		printk("MCP4728 task init failed\r\n");
		return -1;
	}
	
	while (1) {
		#if USE_HORIZONTAL == 0 || USE_HORIZONTAL == 1
		// 绘制一个红色矩形，从(10, 20)到(50, 60)
		lcd_fill_rectangle(10, 20, 50, 60, RGB888_TO_RGB565(255, 0, 0));
		k_sleep(K_MSEC(300));
		// 绘制一个绿色矩形，从(0, 0)到(79, 159) - 相当于清屏
		lcd_fill_rectangle(0, 0, 79, 159, RGB888_TO_RGB565(0, 255, 0));
		k_sleep(K_MSEC(300));
		// 绘制一个蓝色小方块
		lcd_fill_rectangle(30, 70, 50, 90, RGB888_TO_RGB565(0, 0, 255));
		k_sleep(K_MSEC(300));
		// 绘制多个矩形创建图案
		lcd_clear(RGB888_TO_RGB565(0, 0, 0));  // 先清屏为黑色
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(10, 10, 30, 30, RGB888_TO_RGB565(255, 0, 0));    // 红色方块
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(50, 10, 70, 30, RGB888_TO_RGB565(0, 255, 0));    // 绿色方块
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(10, 50, 30, 70, RGB888_TO_RGB565(0, 0, 255));    // 蓝色方块
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(50, 50, 70, 70, RGB888_TO_RGB565(255, 255, 0));  // 黄色方块	
		k_sleep(K_MSEC(300));

		lcd_clear(RGB888_TO_RGB565(0, 0, 0));
		k_sleep(K_MSEC(300));
		#else
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(255, 0, 0));
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(0, 255, 0));
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(0, 0, 255));
		k_sleep(K_MSEC(300));
		lcd_fill_rectangle(0, 0, 159, 79, RGB888_TO_RGB565(255, 255, 0));
		// printk("Hello, World!\r\n");
		k_sleep(K_MSEC(500));
		#endif
		#if 0
		lcd_clear(RGB888_TO_RGB565(255, 0, 0));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(0, 255, 0));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(0, 0, 255));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(255, 255, 0));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(0, 255, 255));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(255, 0, 255));
		k_sleep(K_MSEC(1000));
		lcd_clear(RGB888_TO_RGB565(255, 255, 255));
		k_sleep(K_MSEC(1000));
		#endif
	}

	/* Storage test */
	printk("Before SPI test...\r\n");
	k_sleep(K_MSEC(500));
	if (storage_init() != 0) {
		printk("Storage init failed\r\n");
		return -1;
	}


	mcp4728_test();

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
