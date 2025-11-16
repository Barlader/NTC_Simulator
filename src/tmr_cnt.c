#include "tmr_cnt.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/counter.h>

static const struct device *counter_dev = DEVICE_DT_GET(DT_ALIAS(counter0));

/* Top callback */
static void top_callback(const struct device *dev, void *user_data)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(user_data);
	printk("Top value reached!\r\n");
}

/* Alarm callback */
static void alarm_callback(const struct device *dev, uint8_t chan_id,
			   uint32_t counter, void *user_data)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(user_data);
	printk("Alarm triggered! Channel: %u, Counter: %u\r\n", chan_id, counter);
}

int tmr_cnt_init(void)
{
	if (!device_is_ready(counter_dev)) {
		printk("Counter device not ready\r\n");
		return -1;
	}

	return 0;
}

const struct device *tmr_cnt_get_device(void)
{
	return counter_dev;
}

int tmr_cnt_start(void)
{
	if (!device_is_ready(counter_dev)) {
		printk("Counter device not ready\r\n");
		return -1;
	}

	return counter_start(counter_dev);
}

int tmr_cnt_stop(void)
{
	if (!device_is_ready(counter_dev)) {
		printk("Counter device not ready\r\n");
		return -1;
	}

	return counter_stop(counter_dev);
}

int tmr_cnt_get_value(uint32_t *cnt)
{
	if (!device_is_ready(counter_dev)) {
		printk("Counter device not ready\r\n");
		return -1;
	}

	if (cnt == NULL) {
		return -1;
	}

	return counter_get_value(counter_dev, cnt);
}

int tmr_cnt_test(void)
{
	int err;
	uint32_t cnt;
	uint32_t freq;
	struct counter_top_cfg top_cfg = {
		.callback = top_callback,
		.user_data = NULL,
		.flags = 0
	};
	struct counter_alarm_cfg alarm_cfg = {
		.callback = alarm_callback,
		.user_data = NULL,
		.flags = 0  /* Relative alarm */
	};

	printk("=== WCH Counter Test ===\r\n");

	/* Check device */
	if (!device_is_ready(counter_dev)) {
		printk("Counter device not ready\r\n");
		return -1;
	}

	/* Get frequency */
	freq = counter_get_frequency(counter_dev);
	printk("Counter frequency: %u Hz\r\n", freq);

	/* Set top value to 5 seconds */
	top_cfg.ticks = counter_us_to_ticks(counter_dev, 5000000);
	err = counter_set_top_value(counter_dev, &top_cfg);
	if (err != 0) {
		printk("Failed to set top value: %d\r\n", err);
		return err;
	}

	/* Set alarm for 250ms */
	alarm_cfg.ticks = counter_us_to_ticks(counter_dev, 250000);
	err = counter_set_channel_alarm(counter_dev, 0, &alarm_cfg);
	if (err != 0) {
		printk("Failed to set alarm: %d\r\n", err);
		return err;
	}

	/* Start counter */
	err = counter_start(counter_dev);
	if (err != 0) {
		printk("Failed to start counter: %d\r\n", err);
		return err;
	}

	printk("Counter started. Reading values every second...\r\n");

	/* Main loop: read counter value every second */
	while (1) {
		k_sleep(K_SECONDS(1));
		
		err = counter_get_value(counter_dev, &cnt);
		if (err == 0) {
			printk("Counter value: %u\r\n", cnt);
		}
	}

	return 0;
}

