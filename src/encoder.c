#include "encoder.h"
#include "input.h"

#include <stdbool.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/sensor.h>

static const struct device *sensor_dev = DEVICE_DT_GET(DT_ALIAS(encoder0));
static struct k_work_delayable encoder_work;
static bool encoder_running = false;
static uint32_t encoder_period_ms = 50;

/* Periodic encoder read */
static void encoder_read_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	if (!sensor_dev || !device_is_ready(sensor_dev)) {
		printk("Encoder device not ready\r\n");
		return;
	}

	struct sensor_value angle;
	int ret = sensor_sample_fetch(sensor_dev);

	if (ret != 0) {
		printk("Encoder sample fetch failed, error: %d\r\n", ret);
		return;
	}

	ret = sensor_channel_get(sensor_dev, SENSOR_CHAN_ROTATION, &angle);
	if (ret != 0) {
		printk("Encoder channel get failed, error: %d\r\n", ret);
		return;
	}

	/* Send encoder message to input queue */
	struct input_message msg = {
		.type = INPUT_TYPE_ENCODER,
		.data.encoder = {
			.angle = angle,
		}
	};

	(void)k_msgq_put(input_msgq(), &msg, K_NO_WAIT);
	
	if (encoder_running) {
		k_work_schedule(&encoder_work, K_MSEC(encoder_period_ms));
	}
}

int encoder_init(void)
{
	if (!device_is_ready(sensor_dev)) {
		printk("Sensor device not ready\r\n");
		return -1;
	}

	k_work_init_delayable(&encoder_work, encoder_read_work_handler);
	
	return 0;
}

int encoder_start(uint32_t period_ms)
{
	if (!device_is_ready(sensor_dev)) {
		printk("Sensor device not ready\r\n");
		return -1;
	}

	if (encoder_running) {
		printk("Encoder already running\r\n");
		return -1;
	}

	encoder_period_ms = period_ms;
	encoder_running = true;
	k_work_schedule(&encoder_work, K_MSEC(period_ms));
	
	return 0;
}

void encoder_stop(void)
{
	encoder_running = false;
	k_work_cancel_delayable(&encoder_work);
}

int encoder_read(struct sensor_value *angle)
{
	if (!sensor_dev || !device_is_ready(sensor_dev)) {
		return -1;
	}

	if (angle == NULL) {
		return -1;
	}

	int ret = sensor_sample_fetch(sensor_dev);
	if (ret != 0) {
		return ret;
	}

	ret = sensor_channel_get(sensor_dev, SENSOR_CHAN_ROTATION, angle);
	if (ret != 0) {
		return ret;
	}

	return 0;
}

